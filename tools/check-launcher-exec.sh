#!/bin/sh
# Every program the image ships under /usr/libexec/banana (and banana-noswap) can be started.
#
# The menu runs a system's run line as it is (sh -c), so a launcher without its executable bit ends every game of
# that system at once, with status 126 and nothing on screen: 0.8.0 Beta shipped run-easy without its bit (the merge
# that brought it in), so every PSP and Dreamcast game came straight back to the menu. A merge, a packaging step or
# a copy that drops the bit is caught here, instead of on a handheld.
#
# The rule: a file that starts with #! and that no shipped script sources (". /usr/libexec/banana/x") is a program
# and must be executable. A helper that is only sourced (one-panel, kv-env, nds-unpack, save-put.sh) needs no bit.
#
#   check-launcher-exec.sh [root] [-v]     root: a tree holding usr/libexec/banana (default /)
# Exits 0 when every one of them is executable, 1 with their names on stderr otherwise.
ROOT=${1:-/}
[ "$2" = -v ] && VERBOSE=1
DIRS="usr/libexec/banana usr/libexec/banana-noswap"

# the names shipped scripts source: the last path element of every ". <path>" / "source <path>" argument. Only scripts
# are read (a binary that happens to hold such a line would let a launcher pass without its bit)
sourced=$(
    find "$ROOT/usr/libexec" "$ROOT/usr/share" "$ROOT/etc" -type f 2>/dev/null |
    while IFS= read -r f; do
        head -c 2 "$f" 2>/dev/null | grep -q '#!' || continue
        sed 's/#.*//' "$f" 2>/dev/null |
        grep -oE '(\.|source)[[:space:]]+["'"'"']?[^"'"'"';|&]*/[A-Za-z0-9._-]+' 2>/dev/null
    done | sed -E 's#.*/##' | sort -u
)

bad=''
checked=0
for d in $DIRS; do
    for f in "$ROOT/$d"/*; do
        [ -f "$f" ] || continue
        head -c 2 "$f" 2>/dev/null | grep -q '#!' || continue    # (not a script: data, or a binary)
        name=${f##*/}
        case "
$sourced
" in
        *"
$name
"*) [ -n "$VERBOSE" ] && echo "sourced: $d/$name"; continue ;;
        esac
        checked=$((checked + 1))
        if [ -x "$f" ]; then
            [ -n "$VERBOSE" ] && echo "ok:      $d/$name"
        else
            bad="$bad $d/$name"
        fi
    done
done

if [ -n "$bad" ]; then
    echo "check-launcher-exec: not executable in $ROOT:$bad" >&2
    exit 1
fi
[ -n "$VERBOSE" ] && echo "check-launcher-exec: $checked programs, all executable"
exit 0
