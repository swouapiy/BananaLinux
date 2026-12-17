#!/bin/sh
# Buildroot post-build: what the root filesystem doesn't need on a handheld that boots to one program.
#   post-build.sh <target dir> <board: rgds | rgds-plus>
set -e
T=$1
# init's own scripts replace Buildroot's (rcS here starts everything)
rm -f "$T"/etc/init.d/S[0-9]*
# the data partition's mount point, and the boot partition's
mkdir -p "$T/data" "$T/run" "$T/boot"
# the version the settings screen's About shows, and the board (an update package must be for the same one)
cp "$(dirname "$0")/../../../VERSION" "$T/etc/banana/version"
echo "${2:-rgds}" > "$T/etc/banana/board"
# when it was built: the clock never starts earlier (rcS: a clock chip that lost its time)
date -u +%s > "$T/etc/banana/built"
# which build this is, for a build that names itself (tools/fullsend/build-fw.sh refuses to build a worktree that
# cannot record it, rather than shipping an image whose origin nobody can tell)
if [ -n "${BANANA_BUILD_ID:-}" ]; then
    printf '%s\n' "$BANANA_BUILD_ID" > "$T/etc/banana/build"
else
    rm -f "$T/etc/banana/build"
fi
# who we are, for programs that ask (PortMaster names the firmware from it)
V=$(cat "$(dirname "$0")/../../../VERSION")
printf 'NAME=BananaOS\nID=bananaos\nID_LIKE=buildroot\nVERSION="%s"\nVERSION_ID=%s\nPRETTY_NAME="BananaOS %s"\nHOME_URL="https://github.com/Bananalinux/BananaLinux"\n' \
    "$V" "$V" "$V" > "$T/usr/lib/os-release"
ln -sf ../usr/lib/os-release "$T/etc/os-release"
# /roms: the card's games where ports and PortMaster look for them (/roms/ports/PortMaster), as on other firmware
ln -sfn data/roms "$T/roms"
rm -rf "$T/usr/share/man" "$T/usr/share/doc" "$T/usr/share/info"
# BlueZ keeps its pairings in /var/lib/bluetooth, on the read-only root: in /run instead, where the bluetooth script
# unpacks them from the card (banana/bluetooth.tar) when Bluetooth comes on
if [ -x "$T/usr/libexec/bluetooth/bluetoothd" ]; then
    rm -rf "$T/var/lib/bluetooth" "$T/var/lib/bluealsa"
    ln -sfn /run/banana/bluetooth "$T/var/lib/bluetooth"
    # (and bluez-alsa's volume per device, kept with them)
    ln -sfn /run/banana/bluealsa "$T/var/lib/bluealsa"
fi
# Every program the image ships under /usr/libexec/banana can be started: the menu runs a system's run line as it
# is (sh -c), so a launcher without its executable bit ends every game of that system at once, with status 126 and
# nothing on screen (0.8.0 Beta: run-easy, so every PSP and Dreamcast game). A merge, a copy or a packaging step
# that drops the bit is caught here, before the image and the update package are made from this tree.
sh "$(dirname "$0")/../../../tools/check-launcher-exec.sh" "$T"
