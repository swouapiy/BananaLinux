#!/bin/sh
# wifi-busy (#535): the Wi-Fi's power saving off while File sharing, a Bshare transfer or USB network's Share Wi-Fi
# holds it, back on a moment after the last lets go; a hold of a process that died, or was killed, doesn't keep it off. Against a
# made-up iw (first on PATH) and a made-up /sys/class/net.
#   sh system/tests/wifi-busy-test.sh
cd "$(dirname "$0")/../.." || exit 1
W=$PWD/system/rootfs/usr/libexec/banana/wifi-busy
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
mkdir -p "$T/bin" "$T/run" "$T/net/wlan0"
echo on > "$T/ps"
cat > "$T/bin/iw" <<EOF
#!/bin/sh
case "\$*" in
"dev wlan0 get power_save") echo "Power save: \$(cat "$T/ps")" ;;
"dev wlan0 set power_save on") echo on > "$T/ps"; echo set >> "$T/sets" ;;
"dev wlan0 set power_save off") echo off > "$T/ps"; echo set >> "$T/sets" ;;
*) exit 1 ;;
esac
EOF
chmod +x "$T/bin/iw"
export PATH="$T/bin:$PATH" BANANA_RUN="$T/run" BANANA_NET="$T/net" BANANA_WIFI_BUSY_DELAY=0.3
ps() { cat "$T/ps"; }

sh "$W" hold share
check "$(ps)" off "File sharing on: power saving off"
sh "$W" hold bshare-1 $$
check "$(ps)" off "a Bshare file too: still off"
sh "$W" release share; sleep 0.6
check "$(ps)" off "File sharing off, the Bshare file still coming: still off"
sh "$W" release bshare-1; sleep 0.6
check "$(ps)" on "the last one done: power saving back on"
sh "$W" hold bshare-2 999999
check "$(ps)" on "a hold of a process that isn't there: nothing held"
check "$(ls "$T/run/wifi-busy")" "" "and its hold taken away"
sh "$W" hold share; sh "$W" release share; sh "$W" hold share
sleep 0.6
check "$(ps)" off "off, on and off again quickly: off (the release's pause found it held again)"
: > "$T/sets"; sh "$W" apply; sh "$W" apply
check "$(wc -l < "$T/sets" | tr -d ' ')" 0 "apply when it is already as wanted: iw not asked to set it"
rmdir "$T/net/wlan0"; sh "$W" release share; sleep 0.6
check "$(ps)" off "no Wi-Fi interface (Wi-Fi off): nothing done, no error"
# a holder killed outright (it never says release): wifi-busy's watcher gives its hold back once it has gone
mkdir -p "$T/net/wlan0"; sh "$W" apply
sleep 30 & K=$!
sh "$W" hold sync $K; sh "$W" hold sync $K
check "$(ps)" "off" "a sync running: power saving off"
check "$(ls -a "$T/run/wifi-busy" | grep -c '^.watch-sync$')" 1 "one watcher for it, however often it holds"
kill -9 $K; wait $K 2>/dev/null; sleep 3
check "$(ps)" "on" "the sync killed: its hold given back, power saving on again"
check "$(ls -a "$T/run/wifi-busy" | grep -c 'sync')" 0 "nothing of it left"
sh "$W" hold 'bad/name' 2>/dev/null
check "$?" 2 "a name with a slash refused"
echo "wifi-busy: $passed passed, $failed failed"
[ $failed = 0 ]
