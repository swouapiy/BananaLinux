#!/bin/sh
# Assemble a board-specific BananaOS image and update package from a shared rgds-plus Buildroot output.
#
# banana_rgds_defconfig and banana_rgds_plus_defconfig compile the exact same toolchain, kernel, U-Boot and
# packages; they differ only in BR2_ROOTFS_POST_SCRIPT_ARGS (rgds vs rgds-plus) and one firmware file
# (rocknix-extra-firmware: /lib/firmware/aw88166_acf.bin). This script verifies that parity before assembling
# in an isolated staging directory so SRC_OUT is never mutated and board-specific files cannot leak across images.
#
#   tools/assemble-board.sh <src-rgds-plus-out> <dst-out> <board: rgds|rgds-plus>
set -eu

if [ $# -ne 3 ]; then
    echo "usage: $0 <src-rgds-plus-out> <dst-out> <rgds|rgds-plus>" >&2
    exit 2
fi

SRC_OUT=$(cd "$1" && pwd)
mkdir -p "$2"
DST_OUT=$(cd "$2" && pwd)
BOARD=$3
ROOT=$(cd "$(dirname "$0")/.." && pwd)

case $BOARD in
rgds)
    DTB=rk3568-anbernic-rg-ds
    OTHER_DTB=rk3568-anbernic-rg-ds-plus
    ;;
rgds-plus)
    DTB=rk3568-anbernic-rg-ds-plus
    OTHER_DTB=rk3568-anbernic-rg-ds
    ;;
*)
    echo "assemble-board: unsupported board '$BOARD' (expected rgds or rgds-plus)" >&2
    exit 2
    ;;
esac

if [ "$SRC_OUT" = "$DST_OUT" ]; then
    echo "assemble-board: destination output dir must differ from source output dir ($SRC_OUT)" >&2
    exit 2
fi

# 1. Fail-closed defconfig parity check: refuse shared assembly if rgds and rgds-plus ever diverge
#    beyond BR2_ROOTFS_POST_SCRIPT_ARGS and BR2_PACKAGE_ROCKNIX_EXTRA_FIRMWARE.
DEF_RGDS="$ROOT/buildroot/configs/banana_rgds_defconfig"
DEF_PLUS="$ROOT/buildroot/configs/banana_rgds_plus_defconfig"
norm_defconfig() {
    grep -v '^[[:space:]]*#' "$1" | grep -v '^[[:space:]]*$' \
        | grep -v '^BR2_ROOTFS_POST_SCRIPT_ARGS=' \
        | grep -v '^BR2_PACKAGE_ROCKNIX_EXTRA_FIRMWARE=y$' \
        | sort
}
TMP_A=$(mktemp)
TMP_B=$(mktemp)
STAGE=""
cleanup() {
    rm -f "$TMP_A" "$TMP_B"
    [ -n "$STAGE" ] && rm -rf "$STAGE"
}
trap cleanup EXIT INT TERM

norm_defconfig "$DEF_RGDS" > "$TMP_A"
norm_defconfig "$DEF_PLUS" > "$TMP_B"
if ! diff -u "$TMP_A" "$TMP_B" >&2; then
    echo "assemble-board: banana_rgds_defconfig and banana_rgds_plus_defconfig diverged; run a full 'make $BOARD' instead" >&2
    exit 1
fi

# 2. Validate that SRC_OUT is a complete rgds-plus superset build.
for req in \
    "$SRC_OUT/target/lib/firmware/aw88166_acf.bin" \
    "$SRC_OUT/images/Image" \
    "$SRC_OUT/images/u-boot-rockchip.bin" \
    "$SRC_OUT/images/$DTB.dtb" \
    "$SRC_OUT/host/bin/fakeroot" \
    "$SRC_OUT/host/bin/mksquashfs" \
    "$SRC_OUT/build/buildroot-fs/squashfs/fakeroot"
do
    if [ ! -e "$req" ]; then
        echo "assemble-board: missing required artifact from source build: $req" >&2
        exit 1
    fi
done

# 3. Stage an isolated copy of target/ and assemble rootfs.squashfs + SD image + update tar.
STAGE=$(mktemp -d "$DST_OUT/.assemble-tmp.XXXXXX")
mkdir -p "$STAGE/build" "$DST_OUT/images"

cp -a --reflink=auto "$SRC_OUT/target" "$STAGE/target"
rm -f "$STAGE/target/THIS_IS_NOT_YOUR_ROOT_FILESYSTEM"

if [ "$BOARD" = rgds ]; then
    rm -f "$STAGE/target/lib/firmware/aw88166_acf.bin"
fi

sh "$ROOT/buildroot/board/rgds/post-build.sh" "$STAGE/target" "$BOARD"

# Apply Buildroot's user table (e.g. dbus) to the staged target before makedevs/fakeroot.
BR2_DIR=$(sed -n 's/^MAKEARGS := -C //p' "$SRC_OUT/Makefile" 2>/dev/null | head -n 1)
if [ -s "$SRC_OUT/build/buildroot-fs/full_users_table.txt" ] && [ -x "$BR2_DIR/support/scripts/mkusers" ]; then
    BR2_CONFIG="$SRC_OUT/.config" PATH="$SRC_OUT/host/bin:$SRC_OUT/host/sbin:$PATH" \
        "$BR2_DIR/support/scripts/mkusers" "$SRC_OUT/build/buildroot-fs/full_users_table.txt" "$STAGE/target" >/dev/null
fi

# Copy only the kernel, U-Boot, and this board's DTB into DST_OUT/images (never leave the other board's DTB behind).
rm -f "$DST_OUT/images/$OTHER_DTB.dtb" "$DST_OUT/images/rootfs.squashfs" \
      "$DST_OUT/images/banana-$BOARD.img" "$DST_OUT/images/banana-$BOARD.img.gz" \
      "$DST_OUT/images/extlinux.conf" "$DST_OUT/images/genimage.cfg"
cp -f "$SRC_OUT/images/Image" "$SRC_OUT/images/u-boot-rockchip.bin" \
      "$SRC_OUT/images/$DTB.dtb" "$DST_OUT/images/"

# Rewrite Buildroot's generated fakeroot script to target our isolated staging directory and output squashfs.
SRC_FS_TARGET="$SRC_OUT/build/buildroot-fs/squashfs/target"
SRC_FS_IMG="$SRC_OUT/images/rootfs.squashfs"
sed -e "s|$SRC_FS_TARGET|$STAGE/target|g" \
    -e "s|$SRC_FS_IMG|$DST_OUT/images/rootfs.squashfs|g" \
    "$SRC_OUT/build/buildroot-fs/squashfs/fakeroot" > "$STAGE/fakeroot"
chmod +x "$STAGE/fakeroot"

"$SRC_OUT/host/bin/fakeroot" -- "$STAGE/fakeroot"

BINARIES_DIR="$DST_OUT/images" \
HOST_DIR="$SRC_OUT/host" \
BUILD_DIR="$STAGE/build" \
PATH="$SRC_OUT/host/bin:$SRC_OUT/host/sbin:$PATH" \
    sh "$ROOT/buildroot/board/rgds/post-image.sh" "$DST_OUT/images" "$BOARD"

# 4. Verify assembled outputs (board identity, firmware isolation, DTB, update hashes).
UNSQUASHFS=""
if [ -x "$SRC_OUT/host/bin/unsquashfs" ]; then
    UNSQUASHFS="$SRC_OUT/host/bin/unsquashfs"
elif command -v unsquashfs >/dev/null 2>&1; then
    UNSQUASHFS=$(command -v unsquashfs)
fi

if [ -n "$UNSQUASHFS" ]; then
    GOT_BOARD=$("$UNSQUASHFS" -cat "$DST_OUT/images/rootfs.squashfs" /etc/banana/board 2>/dev/null | tr -d '\r\n')
    if [ "$GOT_BOARD" != "$BOARD" ]; then
        echo "assemble-board: FAIL rootfs /etc/banana/board='$GOT_BOARD' (expected '$BOARD')" >&2
        exit 1
    fi
    HAS_AW=$("$UNSQUASHFS" -ll "$DST_OUT/images/rootfs.squashfs" /lib/firmware/aw88166_acf.bin 2>/dev/null | grep -c aw88166_acf.bin || true)
    if [ "$BOARD" = rgds ] && [ "$HAS_AW" != 0 ]; then
        echo "assemble-board: FAIL rgds rootfs unexpectedly contains aw88166_acf.bin" >&2
        exit 1
    fi
    if [ "$BOARD" = rgds-plus ] && [ "$HAS_AW" = 0 ]; then
        echo "assemble-board: FAIL rgds-plus rootfs is missing aw88166_acf.bin" >&2
        exit 1
    fi
fi

if ! grep -q "FDT /a/$DTB.dtb" "$DST_OUT/images/extlinux.conf" || grep -q "$OTHER_DTB" "$DST_OUT/images/extlinux.conf"; then
    echo "assemble-board: FAIL extlinux.conf DTB mismatch" >&2
    exit 1
fi

VERSION=$(cat "$ROOT/VERSION")
UTAR="$DST_OUT/images/banana-$BOARD-$VERSION.update.tar"
mkdir -p "$STAGE/verify-upd"
tar -xf "$UTAR" -C "$STAGE/verify-upd"
UDIR="$STAGE/verify-upd/banana-$BOARD-$VERSION.update"
if [ "$(cat "$UDIR/board")" != "$BOARD" ] || [ ! -f "$UDIR/$DTB.dtb" ] || [ -f "$UDIR/$OTHER_DTB.dtb" ]; then
    echo "assemble-board: FAIL update package board/DTB mismatch" >&2
    exit 1
fi
(cd "$UDIR" && sha256sum -c sha256sums >/dev/null)

echo "assemble-board: verified $BOARD -> $DST_OUT/images/banana-$BOARD.img.gz ($UTAR)"
