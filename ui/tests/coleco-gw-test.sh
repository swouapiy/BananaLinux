#!/bin/sh
# Focused regression checks for the 0.8.0 Beta ColecoVision & Game & Watch triage:
# - Game & Watch .mgw, .zip, and .7z fixtures appear in the library and launch via the normal menu entry
# - ColecoVision .col fixture appears in the library and launches via the normal menu entry
# - systems-merge upgrades an older card systems.conf carrying gameandwatch ext = zip to zip mgw 7z
HERE=$(cd "$(dirname "$0")/.." && pwd)
if [ -z "${OUT:-}" ]; then
    OUT=$(mktemp -d); trap 'rm -rf "$OUT"' EXIT
fi
T=$OUT/coleco-gw; rm -rf "$T"; mkdir -p "$T"
fail=0
check() {
    if [ "$1" = "$2" ]; then echo "  PASS $3"
    else echo "  FAIL $3 (got '$1', want '$2')"; fail=1; fi
}

# 1. Game & Watch: .mgw-only fixture is visible on the shelf and launches via normal menu entry
MGW=$T/mgw; mkdir -p "$MGW/roms/gameandwatch" "$MGW/data"
: > "$MGW/roms/gameandwatch/Ball.mgw"
"$HERE/banana-ui" --headless "$MGW/ui-" --size 640x480 --assets "$HERE/assets/rnds" \
    --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
    --roms "$MGW/roms" --data "$MGW/data" \
    --script "homeid gameandwatch; wait 2400; press a; wait 2400; press a; wait 3000; press a; wait 500" \
    2> "$MGW/ui.log" || { echo "FAIL gw-mgw: banana-ui exited $?"; fail=1; }
check "$(grep -c 'homeid gameandwatch: tile ' "$MGW/ui.log")" "1" "Game & Watch shelf visible with .mgw-only fixture"
check "$(grep -c "launch [0-9]*: $MGW/roms/gameandwatch/Ball.mgw (system gameandwatch)" "$MGW/ui.log")" "1" "Game & Watch normal menu entry launches Ball.mgw"

# 2. Game & Watch: MAME .zip and .7z fixtures also appear and launch
GWZ=$T/gwz; mkdir -p "$GWZ/roms/gameandwatch" "$GWZ/data"
: > "$GWZ/roms/gameandwatch/gnw_ball.zip"
: > "$GWZ/roms/gameandwatch/Donkey.7z"
"$HERE/banana-ui" --headless "$GWZ/ui-" --size 640x480 --assets "$HERE/assets/rnds" \
    --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
    --roms "$GWZ/roms" --data "$GWZ/data" \
    --script "homeid gameandwatch; wait 2400; press a; wait 2400; press a; wait 3000; press a; wait 500" \
    2> "$GWZ/ui.log" || { echo "FAIL gw-zip7z: banana-ui exited $?"; fail=1; }
check "$(grep -c 'homeid gameandwatch: tile ' "$GWZ/ui.log")" "1" "Game & Watch shelf visible with .zip and .7z fixtures"
check "$(grep -c "launch [0-9]*: $GWZ/roms/gameandwatch/.* (system gameandwatch)" "$GWZ/ui.log")" "1" "Game & Watch normal menu entry launches fixture"

# 3. ColecoVision: .col fixture in roms/coleco appears and launches via normal menu entry
CV=$T/cv; mkdir -p "$CV/roms/coleco" "$CV/data"
: > "$CV/roms/coleco/TestGame.col"
"$HERE/banana-ui" --headless "$CV/ui-" --size 640x480 --assets "$HERE/assets/rnds" \
    --systems "$HERE/../system/rootfs/etc/banana/systems.conf" \
    --roms "$CV/roms" --data "$CV/data" \
    --script "homeid colecovision; wait 2400; press a; wait 2400; press a; wait 3000; press a; wait 500" \
    2> "$CV/ui.log" || { echo "FAIL coleco: banana-ui exited $?"; fail=1; }
check "$(grep -c 'homeid colecovision: tile ' "$CV/ui.log")" "1" "ColecoVision shelf visible with .col fixture in roms/coleco"
check "$(grep -c "launch [0-9]*: $CV/roms/coleco/TestGame.col (system colecovision)" "$CV/ui.log")" "1" "ColecoVision normal menu entry launches TestGame.col"

# 4. systems-merge upgrades an older card systems.conf with gameandwatch ext = zip
printf '[gameandwatch]\next = zip\n' > "$T/card.conf"
sh "$HERE/../system/rootfs/usr/libexec/banana/systems-merge" \
    "$HERE/../system/rootfs/etc/banana/systems.conf" \
    "$T/card.conf" "$T/merged.conf" \
    "$HERE/../system/rootfs/etc/banana/systems.history" 2>/dev/null
check "$(sed -n '/^\[gameandwatch\]/,/^\[/{s/^ext = //p}' "$T/merged.conf")" "zip mgw 7z" "systems-merge upgrades old card gameandwatch ext = zip"

exit $fail
