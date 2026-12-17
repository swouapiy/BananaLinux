#!/bin/sh
# Why a PSP or Dreamcast game comes straight back to the menu: EasyPSP and EasyCast, on the handheld itself.
#
# The menu starts a game with the system's run line and shows nothing of what the launcher says, so a launcher that
# ends at once looks like "the game did not start". This script prints which build this is, how PSP and Dreamcast are
# set to start, what the card holds for the two emulators, and then starts each system's first game through its own
# run line with the launcher's stdout, stderr and exit status kept.
#
# It only reads, apart from its own report and the two launches it makes (a game that starts is stopped again after
# SECS seconds; run-easy puts the GPU driver back as it does for a quit from the menu).
#   sh easy-launch-diag.sh [report file]        (default /data/banana/logs/easy-launch-diag.txt)
#   SECS=45 sh easy-launch-diag.sh             (how long a started game is left running)
SECS=${SECS:-45}
OUT=${1:-/data/banana/logs/easy-launch-diag.txt}
mkdir -p "$(dirname "$OUT")" 2>/dev/null
TMP=${TMPDIR:-/run/banana}/easy-diag.$$
mkdir -p "$TMP" 2>/dev/null || TMP=/tmp/easy-diag.$$; mkdir -p "$TMP"

section() { printf '\n==== %s\n' "$*"; }
line() { printf '%s\n' "$*"; }
have() { command -v "$1" >/dev/null 2>&1; }
# the GPU drivers loaded now: the menu draws with Panfrost, a game of these two with Mali's own
modules() {
    for m in panfrost mali_kbase; do
        [ -d "/sys/module/$m" ] && printf '%s ' "$m"
    done
}

# the effective systems list: the image's with the card's merged over it (banana-ui reads /run/banana/systems.conf)
SYS=/run/banana/systems.conf
[ -f "$SYS" ] || SYS=/etc/banana/systems.conf

# key <system> <key> [file]: that key's value for that system, as the menu reads it
key() {
    awk -v id="$1" -v k="$2" '
        /^[[:space:]]*\[/ { cur = tolower($0); gsub(/[[:space:]\[\]]/, "", cur); next }
        cur == id {
            eq = index($0, "=")
            if (eq == 0) next
            name = tolower(substr($0, 1, eq - 1)); gsub(/[[:space:]]/, "", name)
            if (name == k) { v = substr($0, eq + 1); gsub(/^[[:space:]]+|[[:space:]]+$/, "", v); print v; exit }
        }' "${3:-$SYS}" 2>/dev/null
}

# first_rom <folder> <ext>...: the first game of one of those extensions
first_rom() {
    d=$1; shift
    [ -d "$d" ] || return 1
    for f in "$d"/*; do
        [ -f "$f" ] || continue
        e=${f##*.}; e=$(printf '%s' "$e" | tr 'A-Z' 'a-z')
        for want in "$@"; do
            [ "$e" = "$want" ] && { printf '%s' "$f"; return 0; }
        done
    done
    return 1
}

main() {
    section "this build"
    line "date:        $(date 2>/dev/null)"
    line "build id:    $(cat /etc/banana/build 2>/dev/null || echo '(none: the image was built without BANANA_BUILD_ID)')"
    line "version:     $(cat /etc/banana/version 2>/dev/null)"
    line "board file:  $(cat /etc/banana/board 2>/dev/null)"
    line "board(1):    $(/usr/libexec/banana/board 2>/dev/null || echo '(the helper said nothing)')"
    line "model:       $(cat /proc/device-tree/model 2>/dev/null | tr -d '\0')"
    line "uname:       $(uname -a 2>/dev/null)"
    line "cmdline:     $(cat /proc/cmdline 2>/dev/null)"

    section "the launchers in this image"
    for l in run-easy run-psp run-store-app run-port board; do
        p=/usr/libexec/banana/$l
        if [ -e "$p" ]; then
            line "$(ls -l "$p" 2>/dev/null)  md5=$(md5sum "$p" 2>/dev/null | cut -d' ' -f1)"
        else
            line "$p: NOT IN THIS IMAGE"
        fi
    done
    if [ -f /usr/libexec/banana/run-easy ]; then
        sh -n /usr/libexec/banana/run-easy 2>&1 && line "run-easy: sh -n is happy" || line "run-easy: sh -n FAILED (above)"
    fi

    section "how PSP and Dreamcast start ($SYS)"
    for s in psp dreamcast; do
        line "[$s] name=$(key $s name)  folder=$(key $s folder)  ext=$(key $s ext)"
        line "[$s] run=$(key $s run)"
        line "[$s] pick=$(key $s pick)"
    done
    if [ -f /data/banana/systems.conf ]; then
        section "the card's own systems.conf (merged over the image's)"
        sed -n '/^[[:space:]]*\[\(psp\|dreamcast\)\]/,/^[[:space:]]*\[/p' /data/banana/systems.conf 2>/dev/null | head -40
    fi
    section "settings that could choose an emulator"
    grep -n -i -E '^[[:space:]]*(core\.(psp|dreamcast)|.*emulator.*)[[:space:]]*=' /data/banana/settings.conf 2>/dev/null || line "(none in /data/banana/settings.conf)"
    line "hidden-systems: $(cat /data/store/hidden-systems 2>/dev/null | tr '\n' ' ')"

    section "what the card holds for the two emulators"
    for id in easypsp easycast; do
        R=/data/banana/$id
        line "--- $id ($R)"
        if [ -d "$R" ]; then
            ls -la "$R" 2>/dev/null | head -20
            for f in current previous; do
                [ -f "$R/$f" ] && line "$f: $(head -n 1 "$R/$f" 2>/dev/null)"
            done
            for v in $(cat "$R/current" "$R/previous" 2>/dev/null | tr -d ' \r'); do
                case $v in */*|.*|"") continue ;; esac
                if [ -f "$R/runtime/$v/run.py" ]; then
                    line "runtime/$v/run.py: there, $(ls -l "$R/runtime/$v/run.py" | awk '{print $1, $5}')"
                else
                    line "runtime/$v/run.py: MISSING (run-easy looks for exactly this file)"
                fi
            done
            line "mali_kbase.ko: $(find "$R" -name 'mali_kbase*.ko' 2>/dev/null | head -3 | tr '\n' ' ')"
        else
            line "not on the card"
        fi
    done
    section "the Store's own copies"
    found=
    for d in /data/store/apps /data/store/tiles; do
        for p in "$d"/*[Ee]asy*; do
            [ -e "$p" ] || continue
            found=1
            ls -ld "$p"
        done
    done
    [ -n "$found" ] || line "(nothing named *easy* under /data/store/apps or /data/store/tiles)"
    for e in /data/store/tiles/EasyPSP.sh /data/store/tiles/EasyCast.sh; do
        [ -f "$e" ] && { line "--- $e"; head -20 "$e"; }
    done

    section "what a game needs to start"
    line "python3: $(command -v python3 || echo MISSING)  $(python3 --version 2>&1 | head -1)"
    line "curl:    $(command -v curl || echo MISSING)"
    line "modules: $(modules)"
    line "roms:    psp=$(first_rom /data/roms/psp iso cso chd pbp || echo '(none found)')"
    line "         dreamcast=$(first_rom /data/roms/dreamcast chd cdi gdi cue m3u || echo '(none found)')"

    section "what the menu logged about PSP and Dreamcast (banana/logs/banana-ui.log)"
    if [ -f /data/banana/logs/banana-ui.log ]; then
        grep -n -i -E 'starting (psp|dreamcast)|pick \(|launch refused|run-easy|easypsp|easycast' /data/banana/logs/banana-ui.log 2>/dev/null | tail -40 \
            || line "(nothing about psp, dreamcast or the two emulators)"
    else
        line "(no /data/banana/logs/banana-ui.log)"
    fi

    section "starting a game through its own run line (the menu shows none of this)"
    for s in psp dreamcast; do
        run=$(key $s run)
        [ -n "$run" ] || { line "$s: no run line"; continue; }
        case $s in
        psp) rom=$(first_rom /data/roms/psp iso cso chd pbp) ;;
        *) rom=$(first_rom /data/roms/dreamcast chd cdi gdi cue m3u) ;;
        esac
        if [ -z "$rom" ]; then
            line "$s: no game of its extensions under /data/roms/$s: not started"
            continue
        fi
        # the run line with the game in it, as the menu fills %ROM% and %SYSTEM% (the game quoted for its spaces)
        pre=${run%%%ROM%*}; post=${run#*%ROM%}
        cmd="$pre\"$rom\"$post"
        case $cmd in *%SYSTEM%*) cmd=$(printf '%s' "$cmd" | sed "s/%SYSTEM%/$s/g") ;; esac
        line "--- $s: $cmd"
        # in a session of its own, so a game that starts is stopped whole (as a quit from the menu stops it)
        setsid sh -c "$cmd" >"$TMP/$s.out" 2>"$TMP/$s.err" &
        pid=$!
        n=0
        while kill -0 $pid 2>/dev/null; do
            n=$((n + 1))
            if [ $n -ge "$SECS" ]; then
                line "    still running after ${SECS} s: stopping it (a game that started is a game that works)"
                kill -TERM -$pid 2>/dev/null || kill -TERM $pid 2>/dev/null
                sleep 3
                kill -KILL -$pid 2>/dev/null || kill -KILL $pid 2>/dev/null
                break
            fi
            sleep 1
        done
        wait $pid 2>/dev/null; st=$?
        line "    exit status: $st$( [ $n -ge "$SECS" ] && echo '  (stopped by this script after it had started)')"
        line "    stdout:"; sed 's/^/      /' "$TMP/$s.out" 2>/dev/null | head -40
        line "    stderr:"; sed 's/^/      /' "$TMP/$s.err" 2>/dev/null | head -60
        line "    modules afterwards: $(modules)"
    done

    section "done"
    line "report: $OUT"
}

main 2>&1 | tee "$OUT"
rm -rf "$TMP" 2>/dev/null
