#!/bin/sh
# A new system on trial (/usr/libexec/banana/boot-guard) against a made-up card: the boot partition's extlinux.conf
# and trial, the running slot, the data partition's logs; the restart only noted.
#   sh system/tests/boot-guard-test.sh
set -e
HERE=$(cd "$(dirname "$0")/.." && pwd)
G=$HERE/rootfs/usr/libexec/banana/boot-guard
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
pass=0 fail=0
ok() { pass=$((pass + 1)); echo "  ok: $*"; }
bad() { fail=$((fail + 1)); echo "  FAIL: $*"; }
printf '#!/bin/sh\necho "$1" >> "%s/restarts"\n' "$T" > "$T/restart"; chmod +x "$T/restart"

# card <default slot> <running slot> [trial line]
card() {
    R=$T/card; rm -rf "$R" "$T/restarts"
    mkdir -p "$R/boot/extlinux" "$R/run/banana" "$R/data/banana/logs" "$R/proc"
    # (the image's own extlinux.conf and both slots' kernel and device tree: a rollback checks the slot it goes back to)
    sed -e 's/@DTB@/rk3568-anbernic-rg-ds-plus/g' -e "s/^DEFAULT .*/DEFAULT $1/" "$HERE/../buildroot/board/rgds/extlinux.conf.in" > "$R/boot/extlinux/extlinux.conf"
    for s in a b; do
        mkdir -p "$R/boot/$s"; echo "kernel-$s" > "$R/boot/$s/Image"; echo "dtb-$s" > "$R/boot/$s/rk3568-anbernic-rg-ds-plus.dtb"
    done
    echo "$2" > "$R/run/banana/slot"; : > "$R/proc/cmdline"
    [ -n "$3" ] && echo "$3" > "$R/boot/trial"
    return 0
}
run() { BOOTGUARD_ROOT=$R BOOTGUARD_REBOOT=$T/restart BOOTGUARD_WAIT=${W:-3} sh "$G" "$@"; }
default() { sed -n 's/^DEFAULT *//p' "$R/boot/extlinux/extlinux.conf"; }
restarts() { cat "$T/restarts" 2>/dev/null | tr '\n' ' ' | sed 's/ $//'; }
settle() { sleep "${1:-1}"; }
# seen <text> <file>: the text in the file within 10 s (each write of the breadcrumbs ends with a sync, slow on some disks)
seen() { n=0; while [ $n -lt 20 ]; do grep -q "$1" "$2" 2>/dev/null && return 0; sleep 0.5; n=$((n + 1)); done; return 1; }

echo "1. no trial: nothing happens"
card a a; run early; settle
[ "$(default)" = a ] && [ ! -e "$R/boot/trial" ] && [ -z "$(restarts)" ] && ok "DEFAULT a, no trial, no restart" || bad "default $(default), restarts '$(restarts)'"

echo "2. a new system's first start, the menu up: kept"
card b b "b a"; run early
[ "$(cat "$R/boot/trial")" = "b a 1" ] && ok "trial marked started (b a 1)" || bad "trial: $(cat "$R/boot/trial" 2>/dev/null)"
settle 1; : > "$R/run/banana/boot-ok"; settle 2
[ ! -e "$R/boot/trial" ] && ok "the trial over once the menu was up" || bad "trial still there: $(cat "$R/boot/trial")"
[ "$(default)" = b ] && [ -z "$(restarts)" ] && ok "DEFAULT still b, no restart" || bad "default $(default), restarts '$(restarts)'"
grep -q "slot b started: kept" "$R/run/banana/boot-times" && ok "said so in boot-times" || bad "not in boot-times"

echo "3. its first start, no menu: back to the slot before, a clean restart"
card b b "b a"; W=2 run early; settle 4
[ "$(default)" = a ] && ok "DEFAULT back to a" || bad "default $(default)"
[ ! -e "$R/boot/trial" ] && ok "the trial gone" || bad "trial: $(cat "$R/boot/trial")"
[ "$(restarts)" = clean ] && ok "restarted (clean)" || bad "restarts '$(restarts)'"
grep -q "slot b didn't start (no menu after 2 s): back to slot a" "$R/data/banana/logs/updates.log" && ok "updates.log: $(cut -c21- "$R/data/banana/logs/updates.log")" || bad "updates.log: $(cat "$R/data/banana/logs/updates.log" 2>/dev/null)"
grep -q "didn't start" "$R/boot/rolled-back" && ok "noted in /boot/rolled-back" || bad "no /boot/rolled-back"

echo "4. a third start of the trial (the two before never reached the menu: turned off and on): back at once"
card b b "b a 2"; run early || true
[ "$(default)" = a ] && [ "$(restarts)" = now ] && ok "DEFAULT a, restarted at once (now)" || bad "default $(default), restarts '$(restarts)'"
grep -q "its last start didn't reach the menu" "$R/boot/rolled-back" && ok "the reason noted" || bad "rolled-back: $(cat "$R/boot/rolled-back" 2>/dev/null)"
# the next start (slot a, the one before): the mark handed to the menu's notice, once
echo a > "$R/run/banana/slot"; rm -f "$T/restarts"; run early
[ -f "$R/run/banana/rolled-back" ] && [ ! -e "$R/boot/rolled-back" ] && ok "the next start: the mark moved to /run for the menu's notice" ||
    bad "rolled-back: /boot $(ls "$R/boot/rolled-back" 2>&1), /run $(ls "$R/run/banana/rolled-back" 2>&1)"

echo "5. a trial for the other slot (DEFAULT changed by hand): cleared, nothing else"
card a a "b a"; run early; settle
[ ! -e "$R/boot/trial" ] && [ "$(default)" = a ] && [ -z "$(restarts)" ] && ok "trial cleared, DEFAULT a, no restart" || bad "trial $(cat "$R/boot/trial" 2>/dev/null), default $(default), restarts '$(restarts)'"

echo "6. charging while off on a trial's first start: the clock waits; pulled out (off), that start doesn't count"
card b b "b a"; : > "$R/run/banana/charging"; W=2 run early; settle 4
[ "$(default)" = b ] && [ -z "$(restarts)" ] && ok "4 s charging past a 2 s wait: no rollback" || bad "default $(default), restarts '$(restarts)'"
run charged
[ "$(cat "$R/boot/trial")" = "b a 0" ] && ok "the charger out: the start not counted (b a 0)" || bad "trial: $(cat "$R/boot/trial" 2>/dev/null)"
rm -f "$R/run/banana/charging"; : > "$R/run/banana/boot-ok"; settle 2
[ ! -e "$R/boot/trial" ] && [ "$(default)" = b ] && ok "the menu up after the charging: kept" || bad "trial $(cat "$R/boot/trial" 2>/dev/null), default $(default)"

echo "6b. the card's check (card-check) on a trial's first start: the clock waits, then runs again"
card b b "b a"; : > "$R/run/banana/checking"; W=2 run early; settle 4
[ "$(default)" = b ] && [ -z "$(restarts)" ] && ok "4 s checking past a 2 s wait: no rollback" || bad "default $(default), restarts '$(restarts)'"
rm -f "$R/run/banana/checking"; settle 6
[ "$(default)" = a ] && [ "$(restarts)" = clean ] && ok "checked, then no menu in 2 s: back to slot a" || bad "default $(default), restarts '$(restarts)'"

echo "7. the breadcrumbs: the milestones on the card until the menu is up, the boot before kept"
card a a; echo "the boot before" > "$R/data/banana/logs/boot-progress.txt"
printf 'rcS: started                   1.90 s\nrcS: data partition ready      2.90 s\n' > "$R/run/banana/boot-times"
# (rcS runs it in the background, as here: it loops until the menu is up)
run progress & PG=$!; settle 1
P=$R/data/banana/logs/boot-progress.txt
seen "rcS: data partition ready" "$P" && ok "milestones copied" || bad "$(cat "$P" 2>&1)"
grep -q "the boot before" "$R/data/banana/logs/boot-progress.1.txt" && ok "the boot before in boot-progress.1.txt" || bad "no boot-progress.1.txt"
echo "bananad: buttons live           3.40 s" >> "$R/run/banana/boot-times"; settle 3
seen "buttons live" "$P" && ok "a later milestone copied too" || bad "the later milestone missing"
: > "$R/run/banana/boot-ok"; settle 3; wait "$PG" 2>/dev/null
grep -q "boot complete: the menu is up" "$P" && ok "ends with: boot complete" || bad "no end line: $(tail -n1 "$P")"

echo "boot-guard test: $pass passed, $fail failed"
[ $fail = 0 ]
