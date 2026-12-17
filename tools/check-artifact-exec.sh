#!/bin/sh
# The check of tools/check-launcher-exec.sh, on what a build made rather than on the Git tree: the menu runs a
# system's run line as it is (sh -c), so a launcher that reaches an image without its executable bit ends every
# game of that system at once, with status 126 and nothing on screen (0.8.0 Beta: run-easy, so every PSP and
# Dreamcast game came straight back to the menu). The build itself stops on it (buildroot/board/rgds/post-build.sh);
# this reads the finished artifacts, which is all that reaches a handheld:
#
#   rootfs.squashfs   the root filesystem, as an images directory holds it
#   *.update.tar      an update package: the rootfs.squashfs in it, against the package's own sha256sums
#   *.img, *.img.gz   a card image: the squashfs in each root slot (A and B)
#   a directory       every rootfs.squashfs, *.update.tar, *.img and *.img.gz in it
#
#   check-artifact-exec.sh <artifact or images dir>... [-v]
#
# It needs a 7-Zip that reads SquashFS (7zz or 7z; the image builds one for banana-fetch). Exits 0 when every
# program in every artifact can be started, 1 when one cannot or an artifact cannot be read, 2 without a 7-Zip.
HERE=$(cd "$(dirname "$0")" && pwd)
CHECK=$HERE/check-launcher-exec.sh
[ -f "$CHECK" ] || { echo "check-artifact-exec: $CHECK is missing" >&2; exit 2; }
SEVEN=
for c in 7zz 7z 7za; do
    command -v "$c" >/dev/null 2>&1 && { SEVEN=$c; break; }
done
[ -n "$SEVEN" ] || { echo "check-artifact-exec: no 7-Zip (7zz, 7z, 7za) in PATH: it is what reads a SquashFS" >&2; exit 2; }

WORK=$(mktemp -d) || exit 2
trap 'rm -rf "$WORK"' EXIT
VERBOSE=
failed=0
checked=0
n=0

# squashfs <file> <label>: the shared check on one root filesystem. The archive's own listing says which files it
# holds and which mode each has, and the unpacked tree is brought to it (an unpacker that does not keep modes must
# not decide this); only what the check reads is unpacked, the launchers and the scripts that may source one.
# 7-Zip refuses the CA certificates' links in /etc/ssl/certs, which point outside the archive, and says so: they
# are not files the check reads.
squashfs() {
    n=$((n + 1))
    t=$WORK/$n
    mkdir -p "$t"
    "$SEVEN" l -slt "$1" 2>/dev/null > "$t/all"
    kind=$(sed -n 's/^Type = //p' "$t/all" | head -n 1)
    if [ "$kind" != SquashFS ]; then
        echo "check-artifact-exec: $2: not a root filesystem (${kind:-it cannot be read as an archive})" >&2
        failed=1
        return 0
    fi
    awk '
        /^Path = /{p=$3; f=""}
        /^Folder = /{f=$3}
        /^Mode = /{if (p ~ /^usr\/libexec\/banana/ && f == "-") print $3, p}
    ' < "$t/all" > "$t/list"
    if [ ! -s "$t/list" ]; then
        echo "check-artifact-exec: $2: no usr/libexec/banana in it" >&2
        failed=1
        return 0
    fi
    "$SEVEN" x -y -o"$t/root" "$1" usr/libexec usr/share etc -r >/dev/null 2>&1
    missing=
    while read -r mode p; do
        if [ ! -f "$t/root/$p" ]; then
            missing="$missing $p"
            continue
        fi
        case $mode in
        -??x*) chmod u+x "$t/root/$p" ;;
        *) chmod u-x "$t/root/$p" ;;
        esac
    done < "$t/list"
    if [ -n "$missing" ]; then
        echo "check-artifact-exec: $2: cannot read:$missing" >&2
        failed=1
        return 0
    fi
    out=$(sh "$CHECK" "$t/root" -v 2>&1); rc=$?
    # (the check names the tree it read; here it is the artifact that matters)
    summary=$(printf '%s\n' "$out" | sed -n 's/^check-launcher-exec: //p' | sed 's/^not executable in [^:]*:/not executable:/')
    if [ $rc = 0 ]; then
        echo "check-artifact-exec: $2: $summary"
    else
        echo "check-artifact-exec: $2: $summary" >&2
        failed=1
    fi
    if [ -n "$VERBOSE" ]; then printf '%s\n' "$out" | sed 's/^/    /'; fi
    return 0
}

# package <file> <label>: an update package holds the root filesystem, and the checksums the handheld's update
# reads before it writes anything
package() {
    n=$((n + 1))
    t=$WORK/$n
    mkdir -p "$t"
    tar -tf "$1" 2>/dev/null > "$t/names"
    sq=$(grep -E '(^|/)rootfs\.squashfs$' "$t/names" | head -n 1)
    if [ -z "$sq" ]; then
        echo "check-artifact-exec: $2: no rootfs.squashfs in the package" >&2
        failed=1
        return 0
    fi
    # (the whole package: its checksums name every file in it)
    if ! tar -xf "$1" -C "$t" 2>/dev/null; then
        echo "check-artifact-exec: $2: cannot read it" >&2
        failed=1
        return 0
    fi
    sums=$(grep -E '(^|/)sha256sums$' "$t/names" | head -n 1)
    if [ -n "$sums" ] && ! (cd "$t/$(dirname "$sums")" && sha256sum -c sha256sums >/dev/null 2>&1); then
        echo "check-artifact-exec: $2: its sha256sums do not match what the package holds" >&2
        failed=1
    fi
    squashfs "$t/$sq" "$2"
    return 0
}

# card <file> <label>: the root slots of a card image; slot a holds the system, and slot b is empty until the first
# update writes it (genimage.cfg.in)
card() {
    n=$((n + 1))
    t=$WORK/$n
    mkdir -p "$t"
    "$SEVEN" l -slt "$1" 2>/dev/null | awk '
        /^Path = /{p=$3}
        /^Size = /{if (p ~ /banana-root-[^\/]*\.img$/) print p}
    ' > "$t/parts"
    if [ ! -s "$t/parts" ]; then
        echo "check-artifact-exec: $2: no root slot in this image" >&2
        failed=1
        return 0
    fi
    while read -r p; do
        if ! "$SEVEN" x -y -o"$t" "$1" "$p" >/dev/null 2>&1; then
            echo "check-artifact-exec: $2: cannot read $p" >&2
            failed=1
            continue
        fi
        kind=$("$SEVEN" l -slt "$t/$p" 2>/dev/null | sed -n 's/^Type = //p' | head -n 1)
        if [ -z "$kind" ]; then
            echo "check-artifact-exec: $2 ($p): empty (no root filesystem in this slot yet)"
            continue
        fi
        squashfs "$t/$p" "$2 ($p)"
    done < "$t/parts"
    return 0
}

# gz <file> <label>: a card image as it is shipped: the compressed file holds the image this reads
gz() {
    n=$((n + 1))
    t=$WORK/$n
    mkdir -p "$t"
    if ! "$SEVEN" x -y -o"$t" "$1" >/dev/null 2>&1; then
        echo "check-artifact-exec: $2: cannot read it" >&2
        failed=1
        return 0
    fi
    for f in "$t"/*; do
        [ -f "$f" ] || continue
        artifact "$f" "$2"
    done
    return 0
}

artifact() {
    checked=$((checked + 1))
    case $1 in
    *.squashfs) squashfs "$1" "$2" ;;
    *.tar) package "$1" "$2" ;;
    *.img) card "$1" "$2" ;;
    *.img.gz) gz "$1" "$2" ;;
    *) echo "check-artifact-exec: $2: not a root filesystem, an update package, a card image or a directory" >&2; failed=1 ;;
    esac
}

# (the options first: an artifact is checked as it is reached, and -v may be given after it)
for a in "$@"; do
    case $a in
    -v) VERBOSE=1 ;;
    esac
done
for a in "$@"; do
    case $a in
    -v) continue ;;
    esac
    if [ -d "$a" ]; then
        for f in "$a"/rootfs.squashfs "$a"/*.update.tar "$a"/*.img "$a"/*.img.gz; do
            [ -f "$f" ] || continue
            artifact "$f" "$f"
        done
    elif [ -f "$a" ]; then
        artifact "$a" "$a"
    else
        echo "check-artifact-exec: $a: no such file or directory" >&2
        failed=1
    fi
done

if [ $checked = 0 ]; then
    echo "check-artifact-exec: nothing to check" >&2
    exit 1
fi
[ $failed = 0 ] || exit 1
exit 0
