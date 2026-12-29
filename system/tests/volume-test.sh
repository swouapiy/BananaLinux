#!/bin/sh
# volume: the RG DS Plus's speakers (two aw88166, "Left PCM" and "Right PCM", an attenuation in 0.125 dB steps) follow
# ALSA's volume curve from -95 dB, as the rk817's Master does through amixer -M: each percent its own step, both
# amplifiers alike, get reading back what set wrote, up and down by 5. Against a made-up amixer (first on PATH).
#   sh system/tests/volume-test.sh
cd "$(dirname "$0")/../.." || exit 1
V=$PWD/system/rootfs/usr/libexec/banana/volume
T=$(mktemp -d) || exit 1
[ -n "$T" ] && [ -d "$T" ] || exit 1
trap 'rm -rf "$T"' EXIT
passed=0 failed=0
check() {
    if [ "$1" = "$2" ]; then
        passed=$((passed + 1)); echo "ok: $3"
    else
        failed=$((failed + 1)); echo "FAIL: $3: got '$1', want '$2'"
    fi
}
mkdir -p "$T/bin" "$T/run" "$T/asound/card1"
echo aw88166 > "$T/asound/card1/id"
echo "1 PCM" > "$T/run/mixer"
echo 78 > "$T/Left"; echo 78 > "$T/Right"
# amixer [-q] -c 1 sget|sset "<Left|Right> PCM" [value]: "PCM" alone isn't there, as on the handheld
{
    echo '#!/bin/sh'
    echo "T='$T'"
    cat <<'AMIXER'
[ "$1" = -q ] && shift
[ "$1" = -c ] && shift 2
case "$2" in "Left PCM") f=$T/Left ;; "Right PCM") f=$T/Right ;; *) exit 1 ;; esac
case $1 in
sget) echo "  Mono: Playback $(cat "$f") [x%]" ;;
sset) echo "$3" > "$f" ;;
*) exit 1 ;;
esac
AMIXER
} > "$T/bin/amixer"
chmod +x "$T/bin/amixer"
export PATH="$T/bin:$PATH" BANANA_RUN="$T/run" BANANA_ASOUND="$T/asound"
vol() { sh "$V" "$@"; }

# every percent round-trips, and each is a step of its own
bad= seen=
p=0
while [ $p -le 100 ]; do
    vol set $p; g=$(vol get)
    [ "$g" = "$p" ] || bad="$bad $p->$g"
    seen="$seen $(cat "$T/Left")"
    p=$((p + 1))
done
check "$bad" "" "each percent set reads back as itself"
check "$(echo $seen | tr ' ' '\n' | sort -u | wc -l | tr -d ' ')" 101 "101 different attenuations, one per percent"
vol set 37
check "$(cat "$T/Right")" "$(cat "$T/Left")" "both amplifiers set alike"

# the levels against ALSA's curve from -95 dB (60 * log10(p * (1 - m0) + m0), loudest -1.375 dB), with the driver's 11
# steps of the profile's own volume added: (value + 11) * 0.125 dB
mdb() { vol set $1; echo $((($(cat "$T/Left") + 11) * 125)); }	# millidecibels below full
check "$(mdb 0)" 129250 "0%: mute (1023)"
check "$(mdb 100)" 1375 "100%: the loudest the amplifiers go"
check "$(mdb 50)" 18750 "50%: -18.75 dB, as amixer -M's 50% (the old table: -24.6 dB)"
check "$(mdb 10)" 55625 "10%: -55.6 dB (the old table: -74 dB)"

# up and down, as the volume keys
vol set 50
check "$(vol up 5)" 55 "up 5 from 50"
check "$(vol down 10)" 50 "down 10 from 55: the multiple of 10 below"
vol set 98
check "$(vol up 5)" 100 "up stops at 100"
vol set 3
check "$(vol down 5)" 0 "down stops at 0"
check "$(cat "$T/Left")" 1023 "0% is the amplifiers' mute"

# a level off the steps (an older curve's 70% reads 63 on this one) comes onto them at the first press
vol set 63
check "$(vol up 5)" 65 "up 5 from 63: 65"
vol set 63
check "$(vol down 5)" 60 "down 5 from 63: 60"
vol set 24
check "$(vol up 5)" 25 "up 5 from 24: 25"
check "$(vol up 5)" 30 "then 30"
check "$(vol down 5)" 25 "down 5 from 30: 25"
vol set 1
check "$(vol down 5)" 0 "down 5 from 1: 0"
vol set 100
check "$(vol up 5)" 100 "up from 100 stays 100"
# a level set by hand between two steps reads as the nearest percent
echo 150 > "$T/Left"
check "$(vol get)" 47 "an attenuation of 150 reads as 47% (151, the nearest step)"

echo "volume-test: $passed passed, $failed failed"
[ "$failed" = 0 ]
