#!/bin/sh
# The executable bits of what a build made: tools/check-artifact-exec.sh reads a root filesystem, an update package
# and a card image, and says which programs in them cannot be started. 0.8.0 Beta shipped run-easy without its bit,
# so every PSP and Dreamcast game came straight back to the menu; the Git tree had it right in the end, and the
# image did not.
#   sh system/tests/artifact-exec-test.sh
# The artifacts here are made-up ones and 7-Zip is a stand-in (an archive is a tar), so the test needs no SquashFS
# tools; the stand-in also lists the modes the archive holds, which is what the check reads.
cd "$(dirname "$0")/../.." || exit 1
T=$(mktemp -d) || exit 1
trap 'rm -rf "$T"' EXIT
passed=0 failed=0
check() {
    if [ "$1" = "$2" ]; then
        passed=$((passed + 1)); echo "ok: $3"
    else
        failed=$((failed + 1)); echo "FAIL: $3: got '$1', want '$2'"
    fi
}
# run <artifact>...: what the check said, in $out, and how it ended, in $rc
run() { out=$(sh tools/check-artifact-exec.sh "$@" 2>&1); rc=$?; }

# a 7-Zip stand-in: "l -slt" lists a tar's members the way 7-Zip lists a SquashFS (or a card image's partitions),
# "x" unpacks them with the modes the archive holds. FAKE_7Z_DROP_MODES makes it unpack without any executable
# bit, which the check must not be fooled by: the archive's own listing says what the modes are.
mkdir -p "$T/bin"
cat > "$T/bin/7z" <<'STUB'
#!/bin/sh
cmd=$1
shift
case $cmd in
l)
    # (7-Zip takes its options anywhere: "l -slt <archive>")
    a=
    for arg in "$@"; do
        case $arg in -*) ;; *) a=$arg; break ;; esac
    done
    [ -n "$a" ] || exit 1
    list=$(mktemp) || exit 1
    tar -tf "$a" > "$list" 2>/dev/null || { rm -f "$list"; exit 1; }
    case $(head -n 1 "$list") in
    *banana-root-*.img) echo "Type = GPT" ;;
    *) echo "Type = SquashFS" ;;
    esac
    rm -f "$list"
    tar -tvf "$a" | awk '{
        mode = $1; size = $3; name = $6
        print "Path = " name
        print "Folder = " (substr(mode, 1, 1) == "d" ? "+" : "-")
        print "Size = " size
        print "Mode = " mode
        print ""
    }'
    ;;
x)
    dir=; a=; members=
    for arg in "$@"; do
        case $arg in
        -o*) dir=$(printf '%s' "$arg" | sed 's/^-o//') ;;
        -*) ;;
        *) if [ -z "$a" ]; then a=$arg; else members="$members $arg"; fi ;;
        esac
    done
    [ -n "$a" ] || exit 1
    mkdir -p "$dir"
    case $a in
    *.gz)
        gzip -dc "$a" > "$dir/$(basename "$a" .gz)" || exit 1
        ;;
    *)
        if [ -n "$members" ]; then
            # (the members themselves, then what is under those of them that are directories)
            set -- --wildcards
            for m in $members; do set -- "$@" "$m"; done
            tar -xpf "$a" -C "$dir" "$@" || exit 1
            for m in $members; do
                tar -xpf "$a" -C "$dir" --wildcards "$m/*" 2>/dev/null || true
            done
        else
            tar -xpf "$a" -C "$dir" || exit 1
        fi
        ;;
    esac
    if [ -n "$FAKE_7Z_DROP_MODES" ]; then
        find "$dir" -type f -path '*/usr/libexec/banana*' -exec chmod u-x {} +
    fi
    ;;
*) exit 1 ;;
esac
STUB
# (the check takes the first of 7zz, 7z, 7za it finds: all three are this one here)
cp "$T/bin/7z" "$T/bin/7zz"; cp "$T/bin/7z" "$T/bin/7za"
chmod +x "$T/bin/7z" "$T/bin/7zz" "$T/bin/7za"
PATH=$T/bin:$PATH; export PATH

# a root filesystem with the launchers a build ships: five programs, a helper that is only sourced (one-panel, no
# bit needed) and a file that is not a script at all
#   tree <dir> <run-easy and board: yes | no>
tree() {
    mkdir -p "$1/usr/libexec/banana" "$1/usr/libexec/banana-noswap" "$1/etc/banana" "$1/usr/share"
    for p in run-easy board run-retroarch run-nds; do
        printf '#!/bin/sh\necho %s\n' "$p" > "$1/usr/libexec/banana/$p"
        chmod +x "$1/usr/libexec/banana/$p"
    done
    printf '#!/bin/sh\n. /usr/libexec/banana/one-panel\n' > "$1/usr/libexec/banana/run-nds"
    printf '#!/bin/sh\necho panel\n' > "$1/usr/libexec/banana/one-panel"
    printf 'not a program\n' > "$1/usr/libexec/banana/systems.conf"
    printf '#!/bin/sh\necho dd\n' > "$1/usr/libexec/banana-noswap/dd"
    chmod +x "$1/usr/libexec/banana-noswap/dd"
    [ "$2" = no ] && chmod -x "$1/usr/libexec/banana/run-easy" "$1/usr/libexec/banana/board"
    return 0
}
# squashfs <tree> <file>: a root filesystem as an images directory holds it
squashfs() { tar -cf "$2" -C "$1" usr etc; }
# package <squashfs> <file>: an update package, with the checksums the handheld's update reads
package() {
    d=$T/pkg/banana-rgds-plus-0.8.0-beta-test.update
    rm -rf "$T/pkg"; mkdir -p "$d"
    cp "$1" "$d/rootfs.squashfs"
    printf 'kernel\n' > "$d/Image"; printf 'rgds-plus\n' > "$d/board"; printf '1\n' > "$d/boot-confirm"
    (cd "$d" && sha256sum Image rootfs.squashfs boot-confirm > sha256sums)
    tar -cf "$2" -C "$T/pkg" "$(basename "$d")"
}
# card <slot a> <slot b, or - for the empty one> <file>
card() {
    d=$T/card
    rm -rf "$d"; mkdir -p "$d"
    cp "$1" "$d/1.banana-root-a.img"
    if [ "$2" = - ]; then : > "$d/2.banana-root-b.img"; else cp "$2" "$d/2.banana-root-b.img"; fi
    tar -cf "$3" -C "$d" 1.banana-root-a.img 2.banana-root-b.img
}

tree "$T/good" yes
tree "$T/bad" no
squashfs "$T/good" "$T/rootfs.squashfs"
squashfs "$T/bad" "$T/bad.squashfs"

echo "artifact-exec: a root filesystem"
run "$T/rootfs.squashfs"
check "$rc" 0 "every program in a root filesystem can be started"
check "$out" "check-artifact-exec: $T/rootfs.squashfs: 5 programs, all executable" "...and it says how many it read"
run "$T/bad.squashfs"
check "$rc" 1 "a launcher without its bit fails the check"
check "$out" "check-artifact-exec: $T/bad.squashfs: not executable: usr/libexec/banana/board usr/libexec/banana/run-easy" \
    "...and it names the launchers, and only those"
# the archive's own listing says what the modes are: an unpacker that drops them must not decide
FAKE_7Z_DROP_MODES=1; export FAKE_7Z_DROP_MODES
run "$T/rootfs.squashfs"
check "$rc" 0 "an unpacker that drops the modes does not make a good image fail"
run "$T/bad.squashfs"
check "$rc" 1 "...nor a bad one pass"
unset FAKE_7Z_DROP_MODES
run "$T/rootfs.squashfs" -v
check "$(printf '%s\n' "$out" | grep -c '^    ok:')" 5 "-v lists the five programs"
check "$(printf '%s\n' "$out" | grep -c '^    sourced: usr/libexec/banana/one-panel')" 1 "...and the helper that is only sourced"
printf 'nothing here\n' > "$T/empty.squashfs"
run "$T/empty.squashfs"
check "$rc" 1 "a file that is no root filesystem fails the check"
check "$(printf '%s\n' "$out" | grep -c 'not a root filesystem')" 1 "...and says so"

echo "artifact-exec: an update package"
package "$T/rootfs.squashfs" "$T/good.update.tar"
package "$T/bad.squashfs" "$T/bad.update.tar"
run "$T/good.update.tar"
check "$rc" 0 "an update package's root filesystem is checked"
check "$out" "check-artifact-exec: $T/good.update.tar: 5 programs, all executable" "...and it passes"
run "$T/bad.update.tar"
check "$rc" 1 "an update package with a launcher without its bit fails the check"
check "$(printf '%s\n' "$out" | grep -c 'usr/libexec/banana/run-easy')" 1 "...and names it"
# a package whose checksums do not match what it holds would be refused by the handheld's update
(cd "$T/pkg/banana-rgds-plus-0.8.0-beta-test.update" && sed -i 's/^\([0-9a-f]\{8\}\)[0-9a-f]*/\1deadbeef/' sha256sums)
tar -cf "$T/wrongsums.update.tar" -C "$T/pkg" banana-rgds-plus-0.8.0-beta-test.update
run "$T/wrongsums.update.tar"
check "$rc" 1 "a package whose sha256sums do not match fails the check"
check "$(printf '%s\n' "$out" | grep -c 'sha256sums do not match')" 1 "...and says why"
# a package without a root filesystem in it
rm -rf "$T/pkg2"; mkdir -p "$T/pkg2/banana-x.update"; printf 'x\n' > "$T/pkg2/banana-x.update/Image"
tar -cf "$T/norootfs.update.tar" -C "$T/pkg2" banana-x.update
run "$T/norootfs.update.tar"
check "$rc" 1 "a package without a root filesystem fails the check"

echo "artifact-exec: a card image"
card "$T/bad.squashfs" - "$T/card-bad.img"
run "$T/card-bad.img"
check "$rc" 1 "a card image whose slot a holds a launcher without its bit fails the check"
check "$(printf '%s\n' "$out" | grep -c '1.banana-root-a.img): not executable: usr/libexec/banana/board usr/libexec/banana/run-easy')" 1 \
    "...and names the slot and the launchers"
check "$(printf '%s\n' "$out" | grep -c '2.banana-root-b.img): empty')" 1 "...and says that slot b is empty, as a new card's is"
card "$T/rootfs.squashfs" "$T/rootfs.squashfs" "$T/card-good.img"
run "$T/card-good.img"
check "$rc" 0 "a card image with a good system in both slots passes"
check "$(printf '%s\n' "$out" | grep -c 'all executable')" 2 "...both slots are read"
gzip -kf9 "$T/card-good.img"
run "$T/card-good.img.gz"
check "$rc" 0 "the card image as it is shipped (.img.gz) passes"
# an image with no root slot in it at all
rm -rf "$T/card"; mkdir -p "$T/card"; printf 'x\n' > "$T/card/0.boot.fat"
tar -cf "$T/noslot.img" -C "$T/card" 0.boot.fat
run "$T/noslot.img"
check "$rc" 1 "an image with no root slot fails the check"

echo "artifact-exec: an images directory"
mkdir -p "$T/images"
cp "$T/rootfs.squashfs" "$T/images/rootfs.squashfs"
cp "$T/good.update.tar" "$T/images/banana-rgds-plus-0.8.0-beta-test.update.tar"
cp "$T/card-good.img" "$T/images/banana-rgds-plus.img"
run "$T/images"
check "$rc" 0 "every artifact in an images directory is checked"
check "$(printf '%s\n' "$out" | grep -c 'all executable')" 4 "the root filesystem, the package and both slots"
cp "$T/bad.update.tar" "$T/images/banana-rgds-plus-0.8.0-beta-old.update.tar"
run "$T/images"
check "$rc" 1 "one bad artifact in the directory fails the check"
check "$(printf '%s\n' "$out" | grep -c 'banana-rgds-plus-0.8.0-beta-old.update.tar: not executable')" 1 "...and it is the one named"

echo "artifact-exec: what it cannot read"
run "$T/nothing.squashfs"
check "$rc" 1 "a file that is not there fails the check"
run
check "$rc" 1 "and so does being given nothing"
run VERSION
check "$rc" 1 "a file that is no artifact at all fails the check"
# no 7-Zip to read a SquashFS with: every other program the check needs is in this PATH
mkdir -p "$T/noseven"
for d in /usr/bin /bin; do
    for f in "$d"/*; do
        case $(basename "$f") in 7z | 7zz | 7za | 7zr) continue ;; esac
        ln -sf "$f" "$T/noseven/$(basename "$f")" 2>/dev/null
    done
done
out=$(PATH=$T/noseven sh tools/check-artifact-exec.sh "$T/rootfs.squashfs" 2>&1); rc=$?
check "$rc" 2 "without a 7-Zip the check says so and ends with 2"
check "$(printf '%s\n' "$out" | grep -c 'no 7-Zip')" 1 "...and says why"

echo "artifact-exec-test: $passed passed, $failed failed"
[ $failed = 0 ]
