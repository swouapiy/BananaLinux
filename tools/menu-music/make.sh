#!/bin/sh
# The menu music (Settings > Look & sound > Sound > Menu music): the songs as the image keeps them, from their
# downloads (OpenGameArt, all CC0: see system/rootfs/usr/share/banana/music/README.txt for each one's page).
#   tools/menu-music/make.sh <folder with the downloads>
# Each one: silence cut from both ends, the same loudness (EBU R128, -16 LUFS; the menu plays it at half that),
# 48 kHz stereo (the menu's sound stream), Ogg Vorbis quality 0 (~64 kbps: ~0.5 MB a minute, the system's slot is
# nearly full). Needs ffmpeg and oggenc (vorbis-tools).
set -eu
SRC=${1:?the folder with the downloads}
OUT=$(dirname "$0")/../../system/rootfs/usr/share/banana/music
mkdir -p "$OUT"
song() {	# <download> <file in the image>
	ffmpeg -nostdin -loglevel error -y -i "$SRC/$1" \
		-af "silenceremove=start_periods=1:start_threshold=-55dB,areverse,silenceremove=start_periods=1:start_threshold=-55dB,areverse,loudnorm=I=-16:TP=-1.5:LRA=11" \
		-ar 48000 -ac 2 -f wav - | oggenc -Q -q 0 -o "$OUT/$2" -
	echo "$2: $(wc -c < "$OUT/$2") bytes"
}
song "A cup of tea_0.mp3" a-cup-of-tea.ogg
song "ChillLofi.ogg" chill-lofi.ogg
song "two_left_socks.ogg" two-left-socks.ogg
song "8bit Bossa.mp3" 8bit-bossa.ogg
song "8bit/insect_factory.mp3" insect-factory.ogg
song "8bit/simple_loop.ogg" simple-menu-loop.ogg
