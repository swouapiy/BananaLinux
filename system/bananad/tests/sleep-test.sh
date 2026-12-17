#!/bin/sh
# bananad's sleep, tested without an RG DS: bananad runs in its own mount and PID namespaces against a made-up
# /sys (the battery, the LEDs, the backlights, the RTC, /sys/power) and /dev/input (FIFOs that carry real
# struct input_event records). /sys/power/state is a FIFO: bananad's write of "mem" blocks until the test reads it,
# which is the handheld being asleep; the test decides what the world looks like when it "wakes". A stand-in game
# (its process group must be stopped while asleep) and a stand-in banana-ui (it must get SIGUSR1 after a wake).
#
#   sudo system/bananad/tests/sleep-test.sh        (root: it mounts in a private namespace; nothing outside changes)
#   sleep-test.sh --build <dir>                      only the programs, into <dir> (for a runner of its own, then --inside)
set -e
HERE=$(cd "$(dirname "$0")/.." && pwd)
ROOTFS=$(cd "$HERE/../rootfs" && pwd)
if [ "$1" != --inside ]; then
    if [ "$1" = --build ]; then W=$2; mkdir -p "$W"; else W=$(mktemp -d); fi
    # (a name of its own: banana-ui's Settings send SIGHUP to every process named bananad that /proc shows, and the
    # banana-ui of a make test running beside this one sees ours too. One that came during a Power off after sleeping
    # broke the "mem" write off; bananad then shut down without the wake the test waits for, and the test hung)
    cc -O2 -o "$W/bananad-test" "$HERE/bananad.c"
    cc -O2 -o "$W/banana-ui" -x c - <<'EOF'
#include <signal.h>
#include <stdio.h>
#include <unistd.h>
static void on(int s) { FILE *f = fopen("/run/test/ui-signals", "a"); if (f) { fprintf(f, "SIGUSR1\n"); fclose(f); } }
int main(void) { signal(SIGUSR1, on); for (;;) pause(); }
EOF
    # stand-in emulators for Power off after sleeping, one program under each name bananad looks for (drastic,
    # bananads, retroarch): what reaches it (SIGUSR1, SIGTERM, the lines on its stdin) in /run/test/<name>.log, then
    # "saved" a moment later and it quits, on a signal or on RetroArch's QUIT
    cc -O2 -o "$W/drastic" -x c - <<'EOF'
#include <fcntl.h>
#include <libgen.h>
#include <stdlib.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
static volatile sig_atomic_t got;
static void on(int s) { got = s; }
static const char *name;
static void say(const char *m) { char p[128]; snprintf(p, sizeof p, "/run/test/%s.log", name); FILE *f = fopen(p, "a"); if (f) { fprintf(f, "%s\n", m); fclose(f); } }
int main(int argc, char **argv)
{
	(void)argc; name = basename(argv[0]);
	signal(SIGUSR1, on); signal(SIGTERM, on);
	fcntl(0, F_SETFL, fcntl(0, F_GETFL) | O_NONBLOCK);
	char buf[512]; size_t have = 0;
	for (;;) {
		if (got) {
			say(got == SIGUSR1 ? "USR1" : "TERM"); usleep(300000);
			const char *rf = getenv("TEST_RESUME");	/* the resume state, when the test wants one written */
			if (got == SIGUSR1 && rf && *rf) { FILE *f = fopen(rf, "w"); if (f) { fputs("state", f); fclose(f); } }
			say("saved"); return 0;
		}
		ssize_t r = read(0, buf + have, sizeof buf - 1 - have);
		if (r > 0) {
			have += r; buf[have] = 0;
			char *nl;
			while ((nl = strchr(buf, '\n'))) {
				*nl = 0; say(buf);
				int quit = !strcmp(buf, "QUIT");
				memmove(buf, nl + 1, strlen(nl + 1) + 1); have = strlen(buf);
				if (quit) { usleep(300000); say("saved"); return 0; }
			}
		}
		usleep(20000);
	}
}
EOF
    cp "$W/drastic" "$W/bananads"; cp "$W/drastic" "$W/retroarch"; cp "$W/drastic" "$W/bananafront"
    # (nds-saves, as bananad runs it for a DS game it quits itself: its arguments in /run/test/nds-saves.log)
    # (and whether the menu, back from the game by then, could already tell the shutdown: the flag and resume-boot there)
    printf '#!/bin/sh\necho "$*" >> /run/test/nds-saves.log\n[ -e /run/banana/powering-off ] && [ -e /data/banana/resume-boot ] && echo told > /run/test/nds-saves.when\n' > "$W/nds-saves"; chmod +x "$W/nds-saves"
    [ "$1" = --build ] && exit 0
    mkdir -p /data 2>/dev/null || true
    exec unshare -m -p -f --mount-proc sh "$0" --inside "$W" "$ROOTFS"
fi

# ---- inside: pid 1 is this shell, so bananad's "shut down" (SIGUSR2 to init) comes here ------------------------
W=$2 ROOTFS=$3
POWEROFF=0
trap 'POWEROFF=1' USR2
mount -t tmpfs none /sys/power
mount -t tmpfs none /sys/class
mount -t tmpfs none /dev/input 2>/dev/null || { mkdir -p /dev/input; mount -t tmpfs none /dev/input; }
mount -t tmpfs none /run
mount -t tmpfs none /data
mkdir -p /etc/banana && mount -t tmpfs none /etc/banana && cp -r "$ROOTFS/etc/banana/." /etc/banana/
mkdir -p /run/banana /run/test /data/banana/logs /sys/class/rtc/rtc0 /sys/class/power_supply/battery
echo Battery > /sys/class/power_supply/battery/type
echo Discharging > /sys/class/power_supply/battery/status
echo 50 > /sys/class/power_supply/battery/capacity
: > /sys/class/rtc/rtc0/wakealarm
echo "s2idle [deep]" > /sys/power/mem_sleep
echo 0 > /sys/power/pm_async
for l in green:power red:status amber:charging; do mkdir -p /sys/class/leds/$l; : > /sys/class/leds/$l/trigger; : > /sys/class/leds/$l/brightness; done
for b in backlight0 backlight1; do mkdir -p /sys/class/backlight/$b; echo 255 > /sys/class/backlight/$b/max_brightness; echo 200 > /sys/class/backlight/$b/brightness; echo 0 > /sys/class/backlight/$b/bl_power; done
mkfifo /sys/power/state /dev/input/event0 /run/test/wake
exec 5<>/sys/power/state        # the "kernel" takes bananad's "mem" at once (never read)...
exec 6<>/run/test/wake          # ...and bananad waits on this until wake() sends a byte (BANANAD_TEST_WAKE)
exec 3<>/dev/input/event0       # a writer that stays, so bananad's poll doesn't see a hang-up
mkfifo /run/test/touch; exec 4<>/run/test/touch     # the stand-in touchscreen bananad reads unpolled (BANANAD_TEST_TOUCH)
echo 0 > /run/test/lid

pass=0 fail=0
ok() { pass=$((pass + 1)); echo "  ok: $*"; }
bad() { fail=$((fail + 1)); echo "  FAIL: $*"; tail -n 4 /data/banana/logs/sleep.log 2>/dev/null | sed 's/^/    sleep.log: /'; }   # (what bananad did)
# an input event: type code value (then a SYN_REPORT)
ev() { python3 -c "
import struct, sys
t, c, v = (int(x) for x in sys.argv[1:4])
sys.stdout.buffer.write(struct.pack('llHHi', 0, 0, t, c, v) + struct.pack('llHHi', 0, 0, 0, 0, 0))" "$@" >&3; }
EV_SW=5 SW_LID=0 EV_KEY=1 KEY_POWER=116
# a touch on the stand-in touchscreen, stamped with the monotonic clock (as bananad asks the real one for)
touch() { python3 -c "
import struct, sys, time
t = time.clock_gettime(time.CLOCK_MONOTONIC); s = int(t); u = int((t - s) * 1e6)
sys.stdout.buffer.write(struct.pack('llHHi', s, u, 3, 0x35, 100) + struct.pack('llHHi', s, u, 0, 0, 0))" >&4; }
# is bananad asleep (its "mem" written, waiting for the wake: it says so in wake.asleep)? wait up to 3 s
asleep() { for i in $(seq 30); do [ -e /run/test/wake.asleep ] && return 0; sleep 0.1; done; return 1; }
# the wake: one byte, and only to a bananad that is asleep (a byte left over would end its next sleep at once)
wake() { if asleep; then printf x >&6; else bad "wake: bananad wasn't asleep"; fi; sleep 0.3; }
# bananad as it is now, for a message: its state and wait channel, the last line of sleep.log
bd_state() {
    s=$(awk '{print $3}' /proc/$BD/stat 2>/dev/null) || s=
    case $s in ''|Z) printf 'bananad (%s) gone' "$BD" ;; *) printf 'bananad (%s) %s in %s' "$BD" "$s" "$(cat /proc/$BD/wchan 2>/dev/null)" ;; esac
    printf '; sleep.log: %s' "$(tail -n 1 /data/banana/logs/sleep.log 2>/dev/null | cut -c21-)"
}
gstate() { awk '{print $3}' /proc/$GAME/stat; }
# the game stopped (T), or going on again: looked at until it shows, up to 5 s. kill() returns once a signal is sent,
# and a game shows T only once it has run to take its SIGSTOP: on a busy CI runner that came after the one look, and
# "game not stopped (R)" failed a sleep that was right (the state is never S: a sleeping game the signal reached is R)
soon() { for i in $(seq 50); do "$@" && return 0; sleep 0.1; done; return 1; }
game_is() { [ "$(gstate)" = "$1" ]; }
game_runs() { [ "$(gstate)" != T ]; }
start() {   # start [bananad.conf lines]
    echo "s2idle [deep]" > /sys/power/mem_sleep     # the kernel's file always lists both
    rm -f /run/banana/powering-off                  # (a shutdown of the run before: /run is new at every boot)
    printf '%s\n' "autosleep_minutes = 0" "sleep_check_hours = 0" "$@" > /data/banana/bananad.conf
    # (the lid's sleep at once here, as before its 3 s: LID_DELAY=3 for the scenario that times it)
    BANANAD_TEST_LID_DELAY=${LID_DELAY:-0} BANANAD_TEST_LID=/run/test/lid BANANAD_TEST_TOUCH=/run/test/touch BANANAD_TEST_WAKE=/run/test/wake BANANAD_TEST_KEYS=/run/test/keys BANANAD_TEST_PANEL_DRAWN=/run/test/drawn BANANAD_TEST_NDS_SAVES=$W/nds-saves "$W/bananad-test" & BD=$!
    sleep 0.5
}
# SIGTERM, and up to 10 s for it to end (a stopped bananad would have held the wait for good); killed asleep: no wake
stop() {
    kill $BD 2>/dev/null || true
    for i in $(seq 100); do case $(awk '{print $3}' /proc/$BD/stat 2>/dev/null) in ''|Z) break ;; esac; sleep 0.1; done
    case $(awk '{print $3}' /proc/$BD/stat 2>/dev/null) in ''|Z) ;; *) bad "stop: bananad still there 10 s after SIGTERM ($(bd_state))"; kill -9 $BD 2>/dev/null || true ;; esac
    wait $BD 2>/dev/null || true
    rm -f /run/test/wake.asleep
}

"$W/banana-ui" & UI=$!
setsid sleep 600 & GAME=$!
sleep 0.2
echo $GAME > /run/banana/game.pid

echo "1. lid closed, then opened"
start
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1
if asleep; then ok "suspended on the lid"; else bad "no suspend on the lid"; fi
soon game_is T && ok "game stopped while asleep" || bad "game not stopped ($(gstate))"
[ "$(cat /sys/power/pm_async)" = 1 ] && ok "devices resume in parallel (pm_async 1)" || bad "pm_async $(cat /sys/power/pm_async)"
grep -q "\[deep\]" /sys/power/mem_sleep && ok "deep sleep chosen" || bad "mem_sleep $(cat /sys/power/mem_sleep)"
echo 0 > /run/test/lid; wake
soon game_runs && ok "game running again after the wake" || bad "game still stopped"
rm -f /run/banana/game.pid; sleep 0.1
grep -q 'awake (lid opened)' /data/banana/logs/sleep.log && ok "sleep.log: $(tail -n1 /data/banana/logs/sleep.log | cut -c21-)" || bad "no wake in sleep.log"
stop

echo "1b. a game.pid whose start time doesn't match is stale: the process is not stopped"
setsid sleep 600 & STALE=$!; sleep 0.1
echo "$STALE 1" > /run/banana/game.pid
start
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1
asleep && ok "suspended with only a stale pid" || bad "no suspend"
[ "$(awk '{print $3}' /proc/$STALE/stat 2>/dev/null)" != T ] && ok "the stale process wasn't stopped" || bad "the stale process was stopped"
echo 0 > /run/test/lid; wake
kill $STALE 2>/dev/null || true
echo $GAME > /run/banana/game.pid
stop

echo "1c. a port: run-port in game.pid starts it in a session of its own, stopped while asleep too (#455)"
# (bananad stopped run-port's group alone: the port played on with the lid shut, its music heard on the charger)
rm -f /run/test/port.pid
setsid sh -c 'setsid sleep 600 & echo $! > /run/test/port.pid; wait' & RP=$!
soon test -s /run/test/port.pid || bad "the stand-in port didn't start"
PORT=$(cat /run/test/port.pid)
echo $RP > /run/banana/game.pid
pstate() { awk '{print $3}' /proc/$PORT/stat 2>/dev/null; }
port_is() { [ "$(pstate)" = "$1" ]; }     # (for soon: read again at each look)
port_runs() { [ "$(pstate)" != T ]; }
start
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1
asleep && ok "suspended with a port running" || bad "no suspend"
soon port_is T && ok "the port stopped while asleep" || bad "the port not stopped ($(pstate))"
echo 0 > /run/test/lid; wake
soon port_runs && ok "the port running again after the wake" || bad "the port still stopped"
kill $PORT $RP 2>/dev/null || true
echo $GAME > /run/banana/game.pid
stop

echo "1d. a port that draws on the panel run-port left dark: lit while it draws there, and after a wake"
# (one_panel_dark top follow: panel-off names the bottom panel's connector; /run/test/drawn stands in for DRM)
bl0() { cat /sys/class/backlight/backlight0/bl_power; }
bl0_is() { [ "$(bl0)" = "$1" ]; }     # (for soon: read again at each look)
echo $GAME > /run/banana/game.pid
printf '%s\n%s\n' /sys/class/backlight/backlight0 DSI-1 > /run/banana/panel-off
echo 4 > /sys/class/backlight/backlight0/bl_power
echo 0 > /run/test/drawn
start
sleep 1.5
[ "$(bl0)" = 4 ] && ok "dark while the port draws on one panel" || bad "lit with nothing drawn there ($(bl0))"
echo 1 > /run/test/drawn
soon bl0_is 0 && ok "lit once the port draws there" || bad "still dark with the port drawing there"
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1
asleep && ok "suspended" || bad "no suspend"
echo 0 > /run/test/lid; wake
sleep 0.5
[ "$(bl0)" = 0 ] && ok "still lit after the wake" || bad "dark again after the wake ($(bl0))"
echo 0 > /run/test/drawn
soon bl0_is 4 && ok "dark again once the port stops drawing there" || bad "still lit ($(bl0))"
echo /sys/class/backlight/backlight0 > /run/banana/panel-off     # one line, as RetroArch's: not followed
echo 1 > /run/test/drawn; sleep 1.5
[ "$(bl0)" = 4 ] && ok "a launcher that didn't ask to follow: the panel stays dark" || bad "lit for a launcher that didn't ask ($(bl0))"
rm -f /run/banana/panel-off /run/test/drawn; echo 0 > /sys/class/backlight/backlight0/bl_power
stop

echo "2. menu asleep, woken with the lid still shut, then opened"
# (the menu alone: 1b put the game back in game.pid, and its wake with no game the menu knew of left a SIGUSR1 here)
rm -f /run/banana/game.pid; : > /run/test/ui-signals
start
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1
asleep && ok "suspended" || bad "no suspend"
wake      # the power button bumped in a bag: the lid is still shut
if asleep; then ok "straight back to sleep with the lid shut"; else bad "stayed awake with the lid shut"; fi
[ ! -s /run/test/ui-signals ] && ok "the menu wasn't woken for it" || bad "the menu was woken with the lid shut"
echo 0 > /run/test/lid; wake
soon grep -q SIGUSR1 /run/test/ui-signals && ok "menu told to redraw after the real wake" || bad "menu not told to redraw"
grep -q 'slept again with the lid shut' /data/banana/logs/sleep.log && ok "logged the second sleep" || bad "second sleep not logged"
stop

echo "3. the battery guard: an RTC wake with the battery nearly empty shuts down cleanly"
echo $GAME > /run/banana/game.pid
echo 3 > /sys/class/power_supply/battery/capacity
start "sleep_check_hours = 0.002" "sleep_poweroff_percent = 5"
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1
asleep && ok "suspended with the RTC alarm set ($(cat /sys/class/rtc/rtc0/wakealarm))" || bad "no suspend"
: > /sys/class/rtc/rtc0/wakealarm; wake      # the alarm fired (the RTC clears it): the RTC woke it
for i in $(seq 30); do [ $POWEROFF = 1 ] && break; sleep 0.1; done
[ $POWEROFF = 1 ] && ok "shut down cleanly (init asked to power off)" || bad "no shutdown at 3%"
kill -0 $GAME 2>/dev/null && bad "the game wasn't told to quit and save" || ok "the game was told to quit and save first"
grep -q 'battery check: 3%' /data/banana/logs/sleep.log && ok "logged the battery check" || bad "battery check not logged"
stop
POWEROFF=0
setsid sleep 600 & GAME=$!; sleep 0.1; echo $GAME > /run/banana/game.pid

echo "4. an RTC wake with enough battery goes back to sleep"
echo 60 > /sys/class/power_supply/battery/capacity
start "sleep_check_hours = 0.002"
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1
asleep && ok "suspended" || bad "no suspend"
: > /sys/class/rtc/rtc0/wakealarm; wake
if asleep; then ok "back to sleep after the battery check"; else bad "awake after the battery check"; fi
soon game_is T && ok "the game stayed stopped" || bad "the game ran during the check"
echo 0 > /run/test/lid; wake; sleep 0.2
grep -q 'battery checked' /data/banana/logs/sleep.log && ok "logged" || bad "not logged"
stop

echo "5. a suspend that fails: the safer ways, then the panels dark until the lid opens"
rm -f /sys/power/state; : > /sys/power/state; chmod 000 /sys/power/state
# root can write a mode-000 file; a directory can't be written at all
rm -f /sys/power/state; mkdir /sys/power/state
start
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1
sleep 1.5
grep -q 'trying the safer way' /data/banana/logs/sleep.log && ok "fell back after the failure" || bad "no fallback"
[ "$(cat /sys/power/mem_sleep)" = s2idle ] && ok "s2idle tried" || bad "mem_sleep $(cat /sys/power/mem_sleep)"
[ "$(cat /sys/class/backlight/backlight0/bl_power)" = 4 ] && ok "panels dark with the lid shut" || bad "backlight bl_power $(cat /sys/class/backlight/backlight0/bl_power)"
echo 0 > /run/test/lid; ev $EV_SW $SW_LID 0; sleep 0.3
[ "$(cat /sys/class/backlight/backlight0/bl_power)" = 0 ] && ok "panels back when the lid opens" || bad "panels still dark"
stop
rmdir /sys/power/state; mkfifo /sys/power/state; exec 5<>/sys/power/state

echo "6. lid sleep off: closing the lid only turns the backlights off"
start "lid_sleep = no"
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1; sleep 0.3
[ "$(cat /sys/class/backlight/backlight1/bl_power)" = 4 ] && ok "backlights off" || bad "backlights on"
asleep 2>/dev/null && bad "it suspended" || ok "no suspend"
echo 0 > /run/test/lid; ev $EV_SW $SW_LID 0; sleep 0.3
[ "$(cat /sys/class/backlight/backlight1/bl_power)" = 0 ] && ok "backlights on again" || bad "still off"
stop

echo "7. idle, in the menu and in a game: the panels dim, and come back at the first press"
rm -f /run/banana/game.pid
echo 200 > /sys/class/backlight/backlight0/brightness; echo 200 > /sys/class/backlight/backlight1/brightness
start "dim_minutes = 0.02" "dim_percent = 30"      # 1.2 s
sleep 2.5
[ "$(cat /sys/class/backlight/backlight1/brightness)" = 60 ] && ok "dimmed to 30% after the idle time" || bad "not dimmed: brightness $(cat /sys/class/backlight/backlight1/brightness)"
ev $EV_KEY 304 1; ev $EV_KEY 304 0; sleep 0.3         # BTN_SOUTH: any button
[ "$(cat /sys/class/backlight/backlight1/brightness)" = 200 ] && ok "back to 200 at the press" || bad "still dim: $(cat /sys/class/backlight/backlight1/brightness)"
echo $GAME > /run/banana/game.pid; sleep 2
[ "$(cat /sys/class/backlight/backlight1/brightness)" = 60 ] && ok "dimmed in an idle game too" || bad "not dimmed during an idle game: $(cat /sys/class/backlight/backlight1/brightness)"
ev $EV_KEY 304 1; ev $EV_KEY 304 0; sleep 0.3
rm -f /run/banana/game.pid
stop

echo "8. charging: it sleeps as a phone does, the charging light lit at full, a look every 10 min; no turning off"
mkdir -p /sys/class/power_supply/charger
echo USB > /sys/class/power_supply/charger/type; echo 1 > /sys/class/power_supply/charger/online
echo $GAME > /run/banana/game.pid
start "poweroff_minutes = 0.02"     # (1.2 s: would turn off at the first look, but for the charger)
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1
asleep && ok "asleep on the charger (the lid)" || bad "no sleep on the charger"
[ "$(gstate)" = T ] && ok "game paused" || bad "game not paused ($(gstate))"
[ "$(cat /sys/class/leds/amber:charging/brightness)" = 255 ] && ok "charging light lit at full while asleep" || bad "charging light '$(cat /sys/class/leds/amber:charging/brightness)'"
[ "$(cat /sys/class/rtc/rtc0/wakealarm)" = +600 ] && ok "a look in 10 min (+600)" || bad "wakealarm $(cat /sys/class/rtc/rtc0/wakealarm)"
echo 100 > /sys/class/power_supply/battery/capacity
sleep 1.5; : > /sys/class/rtc/rtc0/wakealarm; wake      # the look: the battery full meanwhile
asleep && ok "back to sleep after the look" || bad "awake after the look"
[ $POWEROFF = 0 ] && ok "not turned off on the charger" || bad "turned off on the charger"
[ "$(cat /sys/class/leds/amber:charging/brightness)" = 0 ] && ok "charging light out once full" || bad "charging light '$(cat /sys/class/leds/amber:charging/brightness)'"
echo 50 > /sys/class/power_supply/battery/capacity
echo 0 > /run/test/lid; wake
[ "$(gstate)" != T ] && ok "game running again" || bad "game still paused"
grep -q 'awake (lid opened)' /data/banana/logs/sleep.log && ok "woke: the lid" || bad "woke: $(grep -o 'awake ([^)]*)' /data/banana/logs/sleep.log | tail -n1)"
rm -rf /sys/class/power_supply/charger
rm -f /run/banana/game.pid
stop
POWEROFF=0

echo "8b. charging and idle in the menu: it sleeps (it used to stay up, dimmed)"
mkdir -p /sys/class/power_supply/charger
echo USB > /sys/class/power_supply/charger/type; echo 1 > /sys/class/power_supply/charger/online
start "autosleep_minutes = 0.02"
asleep && ok "asleep when idle on the charger" || bad "stayed awake on the charger"
wake
rm -rf /sys/class/power_supply/charger
stop

echo "8c. asleep on a charger that can't keep up: once the level has fallen to sleep_poweroff_percent, a clean shutdown"
echo "    (the RK817 says Discharging while it still charges, so not by its status); a good charger at 4% sleeps on"
mkdir -p /sys/class/power_supply/charger
echo USB > /sys/class/power_supply/charger/type; echo 1 > /sys/class/power_supply/charger/online
echo 6 > /sys/class/power_supply/battery/capacity
echo $GAME > /run/banana/game.pid
start "sleep_poweroff_percent = 5"
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1
asleep && ok "asleep on the charger at 6%" || bad "no sleep on the charger"
: > /sys/class/rtc/rtc0/wakealarm; wake      # the 10-minute look, the level as it was
asleep && [ $POWEROFF = 0 ] && ok "a look, the level not fallen: asleep again" || bad "no sleep after the look"
echo 4 > /sys/class/power_supply/battery/capacity
: > /sys/class/rtc/rtc0/wakealarm; printf x >&6     # the next look: down to 4% on the charger
for i in $(seq 30); do [ $POWEROFF = 1 ] && break; sleep 0.1; done
[ $POWEROFF = 1 ] && ok "down from 6% to 4% on the charger: shut down cleanly" || bad "no shutdown at 4% on a weak charger"
kill -0 $GAME 2>/dev/null && bad "the game wasn't told to quit and save" || ok "the game was told to quit and save first"
grep -q 'asleep on the charger, but the battery is down to 4% (from 6%)' /data/banana/logs/sleep.log && ok "logged" || bad "not logged: $(tail -n1 /data/banana/logs/sleep.log)"
stop; POWEROFF=0
setsid sleep 600 & GAME=$!; sleep 0.1; echo $GAME > /run/banana/game.pid
start "sleep_poweroff_percent = 5"      # plugged in at 4% on a good charger: it charges, no shutdown
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1
asleep && ok "asleep on the charger at 4%" || bad "no sleep on the charger at 4%"
: > /sys/class/rtc/rtc0/wakealarm; wake
asleep && [ $POWEROFF = 0 ] && kill -0 $GAME 2>/dev/null && ok "4% and not falling on the charger: asleep again, the game kept" || bad "shut down on a good charger at 4%"
echo 0 > /run/test/lid; wake
echo 50 > /sys/class/power_supply/battery/capacity
rm -rf /sys/class/power_supply/charger
rm -f /run/banana/game.pid
stop; POWEROFF=0

echo "9. the power button: a press sleeps, and the press that woke it doesn't send it back to sleep"
echo $GAME > /run/banana/game.pid
start
ev $EV_KEY $KEY_POWER 1; ev $EV_KEY $KEY_POWER 0
asleep && ok "asleep after a press" || bad "no sleep on a press"
wake
ev $EV_KEY $KEY_POWER 1; ev $EV_KEY $KEY_POWER 0     # inside the second after the wake: the same press, bouncing
asleep && bad "back to sleep straight after the wake" || ok "a press just after the wake is ignored"
[ "$(gstate)" != T ] && ok "game running" || bad "game still stopped"
ev $EV_KEY $KEY_POWER 1; ev $EV_KEY $KEY_POWER 0     # later: a real press again
asleep && ok "a later press sleeps again" || bad "no sleep on a later press"
wake
grep -q 'sleep (power button)' /data/banana/logs/sleep.log && ok "logged" || bad "not logged"
stop

echo "10. the power button held: a clean shutdown, the game told to quit, no sleep on the release"
start "power_long_ms = 400"
ev $EV_KEY $KEY_POWER 1
for i in $(seq 30); do [ $POWEROFF = 1 ] && break; sleep 0.1; done
[ $POWEROFF = 1 ] && ok "shut down (init asked to power off)" || bad "no shutdown on a held press"
ev $EV_KEY $KEY_POWER 0
asleep 2>/dev/null && bad "it slept on the release" || ok "no sleep on the release"
kill -0 $GAME 2>/dev/null && bad "the game wasn't told to quit" || ok "the game was told to quit"
stop
POWEROFF=0

echo "11. a shutdown waits for a game that takes a moment to write its saves"
rm -f /run/test/saved
setsid sh -c 'trap "sleep 1; touch /run/test/saved; exit 0" TERM; while :; do sleep 0.1; done' 2>/dev/null & GAME=$!
sleep 0.2; echo $GAME > /run/banana/game.pid
trap 'POWEROFF=1; [ -f /run/test/saved ] && SAVED=1' USR2
SAVED=0
start "power_long_ms = 300"
ev $EV_KEY $KEY_POWER 1
for i in $(seq 70); do [ $POWEROFF = 1 ] && break; sleep 0.1; done
ev $EV_KEY $KEY_POWER 0
[ $POWEROFF = 1 ] && ok "shut down" || bad "no shutdown"
[ $SAVED = 1 ] && ok "the game's saves were written before the power-off" || bad "powered off before the game had saved"
stop
trap 'POWEROFF=1' USR2
POWEROFF=0

echo "12. a game that ignores SIGTERM doesn't hold the shutdown up"
setsid sh -c 'trap "" TERM; while :; do sleep 0.1; done' 2>/dev/null & GAME=$!
sleep 0.2; echo $GAME > /run/banana/game.pid
start "power_long_ms = 300"
t0=$(date +%s)
ev $EV_KEY $KEY_POWER 1
for i in $(seq 90); do [ $POWEROFF = 1 ] && break; sleep 0.1; done
ev $EV_KEY $KEY_POWER 0
[ $POWEROFF = 1 ] && ok "shut down anyway, after $(( $(date +%s) - t0 )) s" || bad "no shutdown with a game that won't quit"
stop
kill -9 -$GAME 2>/dev/null || true
POWEROFF=0
setsid sleep 600 & GAME=$!; sleep 0.1; echo $GAME > /run/banana/game.pid

echo "13. the lid shut and opened in a flick: no sleep at all (the open comes before the lid's sleep is due), then awake for good"
start
ev $EV_SW $SW_LID 1; ev $EV_SW $SW_LID 0       # (the lid's file says open: it was only a moment)
asleep 2>/dev/null && { bad "slept on a flick"; wake; } || ok "no sleep on a flick"
grep -q 'lid closed: ' /data/banana/logs/sleep.log && ok "the close noted in sleep.log" || bad "the close not noted"
asleep && bad "back to sleep after the flick" || ok "awake after the wake, the open event not taken again"
[ "$(gstate)" != T ] && ok "game running" || bad "game still stopped"
stop

echo "14. a charger plugged in while asleep with the lid shut: back to sleep, the charging light lit (as a phone)"
start
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1
asleep && ok "asleep" || bad "no sleep"
mkdir -p /sys/class/power_supply/charger
echo USB > /sys/class/power_supply/charger/type; echo 1 > /sys/class/power_supply/charger/online
wake      # the plug woke it; the lid is still shut
asleep && ok "back to sleep on the charger" || bad "awake on the charger with the lid shut"
[ "$(cat /sys/class/backlight/backlight0/bl_power)" = 4 ] && ok "panels dark" || bad "backlight bl_power $(cat /sys/class/backlight/backlight0/bl_power)"
[ "$(cat /sys/class/leds/amber:charging/brightness)" = 255 ] && ok "charging light lit at full" || bad "charging light '$(cat /sys/class/leds/amber:charging/brightness)'"
[ "$(gstate)" = T ] && ok "game still paused" || bad "game running with the lid shut ($(gstate))"
echo 0 > /run/test/lid; wake
[ "$(cat /sys/class/backlight/backlight0/bl_power)" = 0 ] && ok "panels back when the lid opens" || bad "panels still dark"
[ "$(gstate)" != T ] && ok "game running again" || bad "game still paused"
rm -rf /sys/class/power_supply/charger
stop

echo "15. one low battery reading while awake isn't a shutdown (a load spike); it takes two in a row"
echo 2 > /sys/class/power_supply/battery/capacity
start "battery_shutdown_percent = 3"
sleep 2
[ $POWEROFF = 0 ] && ok "no shutdown on the first low reading" || bad "shut down on one reading"
stop
echo 50 > /sys/class/power_supply/battery/capacity
POWEROFF=0

echo "16. bananad.conf read again on SIGHUP (Settings changed lid sleep): the lid then only darkens the panels"
start "lid_sleep = yes"
printf '%s\n' "autosleep_minutes = 0" "sleep_check_hours = 0" "lid_sleep = no" > /data/banana/bananad.conf
kill -HUP $BD; sleep 0.3
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1; sleep 0.3
asleep 2>/dev/null && bad "it slept: the new setting wasn't read" || ok "no sleep after the reload"
[ "$(cat /sys/class/backlight/backlight0/bl_power)" = 4 ] && ok "panels dark" || bad "panels on"
echo 0 > /run/test/lid; ev $EV_SW $SW_LID 0; sleep 0.3
stop
rm -f /run/banana/game.pid

echo "17. asleep long enough (poweroff_minutes): off cleanly, the game saving first"
echo $GAME > /run/banana/game.pid
start "poweroff_minutes = 0.02"     # 1.2 s asleep
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1
asleep && ok "asleep" || bad "no sleep"
[ "$(cat /sys/class/rtc/rtc0/wakealarm)" = +2 ] && ok "the RTC set for turning off (+2 s), not the battery check" || bad "wakealarm $(cat /sys/class/rtc/rtc0/wakealarm)"
sleep 1.5; : > /sys/class/rtc/rtc0/wakealarm; wake
for i in $(seq 30); do [ $POWEROFF = 1 ] && break; sleep 0.1; done
[ $POWEROFF = 1 ] && ok "turned off (init asked to power off)" || bad "not turned off"
kill -0 $GAME 2>/dev/null && bad "the game wasn't told to quit and save" || ok "the game was told to quit and save first"
grep -q 'turning off' /data/banana/logs/sleep.log && ok "logged: $(grep 'turning off' /data/banana/logs/sleep.log | tail -n1 | cut -c21-)" || bad "not logged"
grep -q "woke after .*: the RTC's alarm" /data/banana/logs/sleep.log && ok "logged the alarm's wake" || bad "the alarm's wake not logged"
# the lid still shut: it mustn't sleep again while rcK shuts down (it did, and froze the shutdown until the next wake)
for i in $(seq 70); do [ -e /run/test/wake.asleep ] && break; sleep 0.1; done
[ ! -e /run/test/wake.asleep ] && ok "no sleep again during the shutdown (7 s, the lid still shut)" || bad "slept again in the middle of the shutdown"
stop
POWEROFF=0; echo 0 > /run/test/lid
setsid sleep 600 & GAME=$!; sleep 0.1; echo $GAME > /run/banana/game.pid

echo "18. on the charger at the turn-off time: it sleeps on (the RG DS Plus doesn't charge switched off)"
start "poweroff_minutes = 0.02"
ev $EV_KEY $KEY_POWER 1; ev $EV_KEY $KEY_POWER 0
asleep && ok "asleep (the power button)" || bad "no sleep"
mkdir -p /sys/class/power_supply/charger
echo USB > /sys/class/power_supply/charger/type; echo 1 > /sys/class/power_supply/charger/online
sleep 1.5; : > /sys/class/rtc/rtc0/wakealarm; wake
[ $POWEROFF = 0 ] && ok "not turned off on the charger" || bad "turned off on the charger"
asleep && ok "asleep again" || bad "awake after the alarm"
wake      # a press: awake
rm -rf /sys/class/power_supply/charger
stop
POWEROFF=0

echo "19. sleep at never: off after the idle time awake, in the menu and in a game"
rm -f /run/banana/game.pid
start "poweroff_minutes = 0.02"     # (start's autosleep_minutes = 0)
sleep 2.5
[ $POWEROFF = 1 ] && ok "off after the idle time in the menu" || bad "not turned off when idle"
grep -q 'idle .* min: turning off' /data/banana/logs/sleep.log && ok "logged" || bad "not logged"
stop; POWEROFF=0
echo $GAME > /run/banana/game.pid
start "poweroff_minutes = 0.02" "idle_in_games = no"     # (an older card's line: ignored, the timers are everywhere)
for i in $(seq 30); do [ $POWEROFF = 1 ] && break; sleep 0.1; done
[ $POWEROFF = 1 ] && ok "off during an idle game" || bad "not turned off during a game"
kill -0 $GAME 2>/dev/null && bad "the game wasn't told to quit and save" || ok "the game was told to quit and save first"
stop; POWEROFF=0
setsid sleep 600 & GAME=$!; sleep 0.1; echo $GAME > /run/banana/game.pid

echo "20. a touch is input in a game (the stylus alone isn't idle)"
echo 200 > /sys/class/backlight/backlight0/brightness; echo 200 > /sys/class/backlight/backlight1/brightness
start "dim_minutes = 0.03"     # 1.8 s
for i in 1 2 3 4 5 6 7; do touch; sleep 0.5; done
[ "$(cat /sys/class/backlight/backlight1/brightness)" = 200 ] && ok "touching kept the panels bright (3.5 s)" || bad "dimmed while touching: $(cat /sys/class/backlight/backlight1/brightness)"
sleep 2.5
[ "$(cat /sys/class/backlight/backlight1/brightness)" = 60 ] && ok "dimmed once the touching stopped" || bad "not dimmed: $(cat /sys/class/backlight/backlight1/brightness)"
touch; sleep 1.5
[ "$(cat /sys/class/backlight/backlight1/brightness)" = 200 ] && ok "a touch brought them back" || bad "still dim after a touch: $(cat /sys/class/backlight/backlight1/brightness)"
stop

echo "21. an idle game sleeps, paused, and carries on after the wake"
start "autosleep_minutes = 0.02"
asleep && ok "asleep in a game" || bad "no sleep in a game"
[ "$(gstate)" = T ] && ok "the game paused" || bad "the game ran on ($(gstate))"
wake
[ "$(gstate)" != T ] && ok "the game carries on after the wake" || bad "the game still paused"
stop
kill -CONT -$GAME 2>/dev/null || true

rm -f /run/banana/game.pid

echo "22. the upper LED lit while asleep (led_sleep on: full, the kernel keeps it), back at its level after; off: dark"
G=/sys/class/leds/green:power/brightness
start
[ "$(cat $G)" = 128 ] && ok "awake: 128" || bad "awake: $(cat $G)"
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1
asleep && ok "asleep" || bad "no sleep"
[ "$(cat $G)" = 255 ] && ok "asleep: lit (255)" || bad "asleep: $(cat $G)"
echo 0 > /run/test/lid; wake
[ "$(cat $G)" = 128 ] && ok "back to 128 after the wake" || bad "after the wake: $(cat $G)"
stop
start "led_sleep = off"
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1
asleep && ok "asleep" || bad "no sleep"
[ "$(cat $G)" = 0 ] && ok "asleep with led_sleep off: dark" || bad "asleep: $(cat $G)"
echo 0 > /run/test/lid; wake
stop

echo "23. the panels dark as soon as it goes to sleep (not when the kernel gets round to it), lit again after"
echo 0 > /sys/class/backlight/backlight0/bl_power
start
ev $EV_KEY $KEY_POWER 1; ev $EV_KEY $KEY_POWER 0
asleep && ok "asleep" || bad "no sleep"
[ "$(cat /sys/class/backlight/backlight0/bl_power)" = 4 ] && ok "panels dark while asleep" || bad "panels lit while asleep ($(cat /sys/class/backlight/backlight0/bl_power))"
wake
[ "$(cat /sys/class/backlight/backlight0/bl_power)" = 0 ] && ok "panels lit after the wake" || bad "panels dark after the wake"
stop

echo "24. a power press after the turn-off time, the alarm not having woken it: a wake, not a shutdown"
start "poweroff_minutes = 0.02" "autosleep_minutes = 30"     # 1.2 s, the alarm +2 s (sleep set: not the awake turn-off)
ev $EV_KEY $KEY_POWER 1; ev $EV_KEY $KEY_POWER 0
asleep && ok "asleep (the power button)" || bad "no sleep"
sleep 3                             # past the alarm's time; wakealarm left set: it didn't fire
wake                                # the power button
[ $POWEROFF = 0 ] && ok "not turned off: someone woke it" || bad "turned off on a power press"
grep -q "not the RTC's alarm" /data/banana/logs/sleep.log && ok "logged: $(grep 'woke after' /data/banana/logs/sleep.log | tail -n1 | cut -c21-)" || bad "the wake's cause not logged"
stop
POWEROFF=0

echo "25. the buttons heard at once at start, while the sound is still being set up (a slow alsactl restore)"
mkdir -p "$W/bin"; printf '#!/bin/sh\nsleep 3\n' > "$W/bin/alsactl"; chmod +x "$W/bin/alsactl"
: > /data/banana/asound.state; : > /run/banana/boot-times
rm -f /run/banana/game.pid
P0=$PATH; PATH="$W/bin:$PATH"; start; PATH=$P0
# (bananad-ready as upstream's rcS waits for it: written once the buttons are live, before the sound)
for i in $(seq 10); do [ -e /run/banana/bananad-ready ] && break; sleep 0.1; done
[ -e /run/banana/bananad-ready ] && ok "ready with the buttons live, the sound still being set up" || bad "not ready with the buttons live"
grep -q 'bananad: buttons live' /run/banana/boot-times && ok "boot-times: buttons live" || bad "no 'buttons live' in boot-times"
ev $EV_KEY $KEY_POWER 1; ev $EV_KEY $KEY_POWER 0
# within a second (a bananad still in its setup would take the press only after alsactl's 3 s)
s=1; for i in $(seq 10); do [ -e /run/test/wake.asleep ] && { s=0; break; }; sleep 0.1; done
[ $s = 0 ] && ok "the power button heard within a second, during the sound's setup (a sleep)" || bad "the power button not heard during the sound's setup"
wake
for i in $(seq 40); do grep -q 'bananad: sound ready' /run/banana/boot-times && break; sleep 0.1; done
grep -q 'bananad: sound ready' /run/banana/boot-times && ok "boot-times: $(grep 'bananad' /run/banana/boot-times | tr -s ' ' | tr '\n' ';')" || bad "no 'sound ready' in boot-times"
stop
rm -f /data/banana/asound.state

echo "26. a LED that turns up after bananad started (its driver probing late) is used once it's there"
A=/sys/class/leds/amber:charging
rm -rf $A
start
mkdir -p $A; : > $A/trigger; : > $A/brightness
mkdir -p /sys/class/power_supply/charger
echo USB > /sys/class/power_supply/charger/type; echo 1 > /sys/class/power_supply/charger/online
kill -HUP $BD; sleep 0.5      # (settings read again: the LEDs set again)
a=$(cat $A/brightness)
[ -n "$a" ] && [ "$a" != 0 ] && ok "the late charging LED lit on the charger ($a)" || bad "the late charging LED not used ('$a')"
rm -rf /sys/class/power_supply/charger
stop

echo "27. the flight recorder: buttons, the lid, a sleep, touches (no position while typing), a marker (Select held) and the stop, on the card"
# tev <type> <code> <value>...: events on the stand-in touchscreen, with the monotonic time (as the real one stamps them)
tev() { python3 -c "
import struct, sys, time
t = time.clock_gettime(time.CLOCK_MONOTONIC); s = int(t); u = int((t - s) * 1e6)
a = [int(x) for x in sys.argv[1:]]
sys.stdout.buffer.write(b''.join(struct.pack('llHHi', s, u, a[i], a[i + 1], a[i + 2]) for i in range(0, len(a), 3)))" "$@" >&4; }
rm -rf /data/banana/logs/sessions; rm -f /run/banana/keyboard
# (the battery's line: a gauge with the voltage now and its average, half a degree under zero, in tenths)
BAT=/sys/class/power_supply/battery; echo 4000000 > $BAT/voltage_now; echo 3900000 > $BAT/voltage_avg; echo -5 > $BAT/temp
start "recorder = on"
[ -e /run/banana/recording ] && ok "recording (/run/banana/recording, for the menu's dot)" || bad "no /run/banana/recording"
F=$(cat /run/banana/recording 2>/dev/null)
ev $EV_KEY 304 1; ev $EV_KEY 304 0                          # B (BTN_SOUTH: the RG DS's B)
tev 3 57 1  3 53 100  3 54 200  0 0 0                      # a touch: tracking id 1 at 100,200, then the report
tev 3 57 -1  0 0 0                                          # its lift
sleep 0.5
: > /run/banana/keyboard
tev 3 57 2  3 53 300  3 54 50  0 0 0;  tev 3 57 -1  0 0 0  # a touch while typing
ev $EV_KEY 308 1; ev $EV_KEY 308 0; ev $EV_KEY 544 1; ev $EV_KEY 544 0   # buttons while typing (the d-pad's up: a letter chosen)
ev $EV_KEY 115 1; ev $EV_KEY 115 0                             # ...and volume up, which types nothing
sleep 0.5; rm -f /run/banana/keyboard
ev $EV_KEY 314 1; ev $EV_KEY 314 0; sleep 0.3                  # a quick Select: no marker
grep -q "MARK" "$F" 2>/dev/null && bad "a marker from a quick press" || ok "a quick Select: no marker"
ev $EV_KEY 314 1; sleep 2.4; ev $EV_KEY 314 0                  # Select held 2 s: a marker (written at once)
sleep 0.5
grep -q "MARK .*marker 1" "$F" 2>/dev/null && ok "Select held 2 s: the marker on the card at once" || bad "no marker in $F"
sleep 0.5; ls "${F%.txt}"-marker-1-dmesg.txt >/dev/null 2>&1 && ok "the kernel's log saved beside it" || bad "no ${F%.txt}-marker-1-dmesg.txt"
[ "$(cat /sys/class/leds/green:power/brightness)" = 128 ] && ok "the power LED back after its blinks" || bad "LED $(cat /sys/class/leds/green:power/brightness)"
# banana-ui's events: a datagram on the recorder's socket, copied in (control characters made spaces)
python3 -c "
import socket; s = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM)
s.sendto(b'setting\tPower-off after sleep: 1 hour -> 5 minutes', '/run/banana/recorder.sock')
s.sendto(b'game\tstart: Peel Quest\n(nds, run-nds)', '/run/banana/recorder.sock')"
sleep 0.3
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1
asleep && ok "asleep" || bad "no sleep"
grep -q "button .*b down" "$F" && grep -q "lid .*closed" "$F" && ok "flushed before the sleep: the button, the lid" || bad "not flushed before the sleep: $(tail -n 3 "$F" 2>/dev/null | tr '\n' '|')"
grep -q "setting  Power-off after sleep: 1 hour -> 5 minutes" "$F" && ok "banana-ui's event copied in (setting)" || bad "no setting line: $(grep -c setting "$F")"
grep -q "battery  [0-9]*% Discharging, 4000 mV, 0 mA, -0.5 C$" "$F" && ok "the battery's line: the voltage now, -0.5 C with its sign" || bad "battery line: $(grep 'battery ' "$F")"
rm -f $BAT/voltage_now $BAT/voltage_avg $BAT/temp
grep -q "game     start: Peel Quest (nds, run-nds)" "$F" && ok "its newline made a space: one line each" || bad "game line: $(grep game "$F")"
grep -q "touch .*down 100,200" "$F" && grep -q "touch .*up 100,200" "$F" && ok "the touch, where (100,200)" || bad "touch lines: $(grep touch "$F" | tr '\n' '|')"
grep -q "keyboard open: where not recorded" "$F" && ! grep -q "300,50" "$F" && ok "the touch while typing, without where" || bad "while typing: $(grep touch "$F" | tr '\n' '|')"
# (the keyboard is typed on with the buttons too: their names would read back as the password)
[ "$(grep -c "button .*keyboard open: which not recorded" "$F")" = 4 ] && ! grep -q "button .* up down" "$F" && ok "the buttons while typing, without which" || bad "buttons while typing: $(grep button "$F" | tr '\n' '|')"
grep -q "button .*volume-up down" "$F" && ok "...the volume key by its name all the same" || bad "volume key while typing: $(grep button "$F" | tr '\n' '|')"
echo 0 > /run/test/lid; wake; sleep 0.3
python3 -c "
import socket; socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM).sendto(b'menu\trestart (Settings)', '/run/banana/recorder.sock')"
stop    # (SIGTERM, as rcK's: before the unmount, the last lines written out at once, not at the next half-minute)
grep -q "menu     restart (Settings)" "$F" && grep -q "bananad  stopped" "$F" && ok "stopped: banana-ui's last event and the stop, on the card" || bad "at the stop: $(tail -n 2 "$F" | tr '\n' '|')"
sed -n '1,2p' "$F" | grep -q "flight recorder" && ok "the session's header" || bad "header: $(head -n1 "$F")"
start
[ ! -e /run/banana/recording ] && ok "recorder off: not recording" || bad "recording with recorder off"
n=$(ls /data/banana/logs/sessions | wc -l)
ev $EV_KEY 304 1; ev $EV_KEY 304 0; sleep 0.3
[ "$(ls /data/banana/logs/sessions | wc -l)" = "$n" ] && ok "recorder off: no new session" || bad "a session with recorder off"
stop

# more scenarios, a file per topic (tests/sleep-test.d), run here in turn with the helpers above
for t in "$HERE"/tests/sleep-test.d/*.sh; do [ -f "$t" ] && . "$t"; done

# Turning off after sleeping (poweroff_minutes): a game as banana-ui starts one (sh -c in a session of its own, BANANA_ROM set), the
# emulator a child of the launcher
game() {    # game <emulator> <rom> [stdin]
    rm -f /run/test/$1.log
    BANANA_ROM=$2 setsid sh -c '"$0" < "$1"; :' "$W/$1" "${3:-/dev/null}" & GAME=$!
    sleep 0.2; echo $GAME > /run/banana/game.pid
}
poweroff() { for i in $(seq 50); do [ $POWEROFF = 1 ] && return 0; sleep 0.1; done; return 1; }
echo 60 > /sys/class/power_supply/battery/capacity

echo "9. turning off after sleeping: the deadline's alarm, the lid still shut: SuperDrastic saves and quits, a shutdown"
mkdir -p /data/drastic/savestates /data/states/nds
export TEST_RESUME="/data/drastic/savestates/Peel Quest.resume.dss"
game drastic "/data/roms/nds/Peel Quest.nds"
: > /run/test/ui-signals; rm -f /data/banana/resume-boot /run/test/nds-saves.log /run/test/nds-saves.when
start "sleep_check_hours = 4" "poweroff_minutes = 0.02"    # 1.2 s
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1
asleep && ok "suspended" || bad "no suspend"
[ "$(cat /sys/class/rtc/rtc0/wakealarm)" = +2 ] && ok "the RTC alarm at the deadline (1.2 s, rounded up), not the 4 h battery check" || bad "wakealarm $(cat /sys/class/rtc/rtc0/wakealarm)"
[ "$(gstate)" = T ] && ok "game stopped while asleep" || bad "game not stopped ($(gstate))"
sleep 1.3; : > /sys/class/rtc/rtc0/wakealarm; wake
poweroff && ok "shut down cleanly (init asked to power off)" || bad "no shutdown at the deadline"
grep -qx USR1 /run/test/drastic.log 2>/dev/null && ok "drastic got SIGUSR1 (save a resume state and quit)" || bad "drastic: $(cat /run/test/drastic.log 2>/dev/null)"
grep -qx saved /run/test/drastic.log 2>/dev/null && ! kill -0 $GAME 2>/dev/null && ok "the shutdown waited for the save" || bad "shut down before the save"
[ "$(cat /data/banana/resume-boot 2>/dev/null)" = "$(printf 'rom=/data/roms/nds/Peel Quest.nds\nemulator=superdrastic')" ] && ok "resume-boot names the game" || bad "resume-boot: $(cat /data/banana/resume-boot 2>/dev/null)"
[ "$(cat /run/test/nds-saves.log 2>/dev/null)" = "/data/roms/nds/Peel Quest.nds --played" ] && ok "nds-saves told what the saves hold, as at a game's end in the menu" || bad "nds-saves: $(cat /run/test/nds-saves.log 2>/dev/null)"
[ "$(cat /run/test/nds-saves.when 2>/dev/null)" = told ] && ok "the shutdown's flag and resume-boot written before nds-saves ran (the menu, back from the game, starts no sync)" || bad "nds-saves ran before the menu could tell the shutdown"
[ "$(cat /sys/class/backlight/backlight0/bl_power)" = 4 ] && ok "the panels stayed dark" || bad "bl_power $(cat /sys/class/backlight/backlight0/bl_power)"
[ ! -s /run/test/ui-signals ] && ok "the menu wasn't woken" || bad "the menu was told to redraw"
grep -q 'the game saved, then turning off' /data/banana/logs/sleep.log && ok "logged" || bad "not logged"
stop; POWEROFF=0; echo 0 > /run/test/lid; echo 0 > /sys/class/backlight/backlight0/bl_power

echo "9b. SuperDrastic quits without writing a resume state (an older one on the card): no resume-boot"
export TEST_RESUME=; rm -f /data/banana/resume-boot
touch -d '2026-01-01 12:00' "/data/drastic/savestates/Peel Quest.resume.dss"
game drastic "/data/roms/nds/Peel Quest.nds"
start "poweroff_minutes = 0.02"
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1
asleep && ok "suspended" || bad "no suspend"
sleep 1.3; : > /sys/class/rtc/rtc0/wakealarm; wake
poweroff && ok "shut down" || bad "no shutdown"
grep -qx USR1 /run/test/drastic.log 2>/dev/null && ok "drastic got SIGUSR1" || bad "drastic: $(cat /run/test/drastic.log 2>/dev/null)"
[ ! -e /data/banana/resume-boot ] && ok "no resume-boot (the old state isn't this save)" || bad "resume-boot written: $(cat /data/banana/resume-boot)"
grep -q 'quit without a new resume state' /data/banana/logs/sleep.log && ok "logged" || bad "not logged"
stop; POWEROFF=0; echo 0 > /run/test/lid; echo 0 > /sys/class/backlight/backlight0/bl_power

echo "10. a power-button sleep with the lid open: BananaDS saves at the deadline"
export TEST_RESUME="/data/states/nds/Banana Kart DS.resume.mst"
game bananads "/data/roms/nds/Banana Kart DS.nds"
start "sleep_check_hours = 0" "poweroff_minutes = 0.02"     # (the deadline is the only alarm)
ev $EV_KEY $KEY_POWER 1; ev $EV_KEY $KEY_POWER 0
asleep && ok "suspended on the power button" || bad "no suspend"
[ "$(cat /sys/class/rtc/rtc0/wakealarm)" = +2 ] && ok "the alarm set with no battery check" || bad "wakealarm $(cat /sys/class/rtc/rtc0/wakealarm)"
sleep 1.3; : > /sys/class/rtc/rtc0/wakealarm; wake
poweroff && ok "shut down" || bad "no shutdown"
grep -qx USR1 /run/test/bananads.log 2>/dev/null && grep -qx saved /run/test/bananads.log && ok "bananads got SIGUSR1 and saved" || bad "bananads: $(cat /run/test/bananads.log 2>/dev/null)"
grep -qx emulator=bananads /data/banana/resume-boot 2>/dev/null && ok "resume-boot: bananads" || bad "resume-boot: $(cat /data/banana/resume-boot 2>/dev/null)"
tail -1 /run/test/nds-saves.log 2>/dev/null | grep -qx "/data/roms/nds/Banana Kart DS.nds --played" && ok "nds-saves told (BananaDS)" || bad "nds-saves: $(cat /run/test/nds-saves.log 2>/dev/null)"
stop; POWEROFF=0

export TEST_RESUME=
rm -f /run/test/nds-saves.log
echo "11. RetroArch: the slot down to its automatic one, SAVE_STATE, QUIT (through its command pipe)"
mkdir -p /data/retroarch; printf 'state_slot = "2"\n' > /data/retroarch/retroarch.cfg
rm -f /run/banana/retroarch.cmd; mkfifo /run/banana/retroarch.cmd; exec 8<>/run/banana/retroarch.cmd     # (5 is the "kernel"'s state FIFO)
game retroarch "/data/roms/gba/Orchard Tactics.gba" /run/banana/retroarch.cmd
start "poweroff_minutes = 0.02"
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1
asleep && ok "suspended" || bad "no suspend"
sleep 1.3; : > /sys/class/rtc/rtc0/wakealarm; wake
poweroff && ok "shut down" || bad "no shutdown"
ra=$(grep -v AUDIO_REINIT /run/test/retroarch.log 2>/dev/null | tr '\n' ' ')     # (bananad's at its start: the pipe is there)
[ "$ra" = "STATE_SLOT_MINUS STATE_SLOT_MINUS STATE_SLOT_MINUS STATE_SLOT_MINUS SAVE_STATE QUIT saved " ] &&
    ok "RetroArch: slot 2 down past 0, saved, quit" || bad "retroarch: $ra"
grep -qx emulator=retroarch /data/banana/resume-boot 2>/dev/null && ok "resume-boot: retroarch" || bad "resume-boot: $(cat /data/banana/resume-boot 2>/dev/null)"
[ ! -e /run/test/nds-saves.log ] && ok "nds-saves not run for a game that isn't a DS one" || bad "nds-saves run for RetroArch: $(cat /run/test/nds-saves.log)"
stop; POWEROFF=0; exec 8>&-; rm -f /run/banana/retroarch.cmd /data/banana/resume-boot; echo 0 > /run/test/lid

echo "11b. SIGPIPE (a RetroArch pipe whose reader closed) must not kill bananad"
start
kill -PIPE $BD 2>/dev/null
sleep 0.2
if kill -0 $BD 2>/dev/null; then ok "bananad survived SIGPIPE"; else bad "bananad died on SIGPIPE"; start; fi
stop

echo "12. another program (a port): SIGTERM, no resume-boot"
setsid sleep 600 & GAME=$!; sleep 0.1; echo $GAME > /run/banana/game.pid
start "poweroff_minutes = 0.02"
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1
asleep && ok "suspended" || bad "no suspend"
sleep 1.3; : > /sys/class/rtc/rtc0/wakealarm; wake
poweroff && ok "shut down" || bad "no shutdown"
kill -0 $GAME 2>/dev/null && bad "the game wasn't stopped" || ok "the game got SIGTERM"
[ ! -e /data/banana/resume-boot ] && ok "no resume-boot (nothing to resume)" || bad "resume-boot written"
stop; POWEROFF=0; echo 0 > /run/test/lid

echo "12b. a shutdown under a DS game (power held): nds-saves told what its saves hold once the game has quit"
rm -f /run/test/nds-saves.log
game bananads "/data/roms/nds/Banana Kart DS.nds"
start "power_long_ms = 300"
ev $EV_KEY $KEY_POWER 1; sleep 0.6; ev $EV_KEY $KEY_POWER 0
poweroff && ok "power held: shut down" || bad "no shutdown on power held"
grep -qx TERM /run/test/bananads.log 2>/dev/null && ok "bananads got SIGTERM" || bad "bananads: $(cat /run/test/bananads.log 2>/dev/null)"
[ "$(cat /run/test/nds-saves.log 2>/dev/null)" = "/data/roms/nds/Banana Kart DS.nds --played" ] && ok "nds-saves told after the shutdown's SIGTERM" || bad "nds-saves: $(cat /run/test/nds-saves.log 2>/dev/null)"
stop; POWEROFF=0; rm -f /run/banana/game.pid

echo "13. asleep on the charger the deadline doesn't count; unplugged, it starts from there; opening the lid first wins"
mkdir -p /sys/class/power_supply/charger
echo USB > /sys/class/power_supply/charger/type; echo 1 > /sys/class/power_supply/charger/online
setsid sleep 600 & GAME=$!; sleep 0.1; echo $GAME > /run/banana/game.pid
start "poweroff_minutes = 0.05"     # 3 s
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1
asleep && ok "asleep on the charger (a real sleep, as a phone's)" || bad "no sleep on the charger"
[ "$(cat /sys/class/rtc/rtc0/wakealarm)" = +600 ] && ok "a look every 10 min on the charger, no turn-off alarm" || bad "wakealarm $(cat /sys/class/rtc/rtc0/wakealarm)"
sleep 4; : > /sys/class/rtc/rtc0/wakealarm; wake      # the 10-minute look, past the deadline
asleep && [ $POWEROFF = 0 ] && kill -0 $GAME 2>/dev/null && ok "past the deadline on the charger: asleep again, no shutdown" || bad "shut down on the charger"
echo 0 > /sys/class/power_supply/charger/online
sleep 0.5; : > /sys/class/rtc/rtc0/wakealarm; wake    # (the cable out wakes it; the lid still shut)
asleep && ok "asleep again once unplugged" || bad "no sleep after unplugging"
[ "$(cat /sys/class/rtc/rtc0/wakealarm)" = +3 ] && ok "the deadline counted from the unplugging (+3)" || bad "wakealarm $(cat /sys/class/rtc/rtc0/wakealarm)"
echo 0 > /run/test/lid; wake       # the lid opened before the alarm
[ $POWEROFF = 0 ] && [ "$(gstate)" != T ] && ok "awake and playing, no shutdown" || bad "shut down or still paused after the lid opened"
grep -q 'awake (lid opened)' /data/banana/logs/sleep.log && ok "a normal wake" || bad "no wake logged"
rm -rf /sys/class/power_supply/charger
rm -f /run/banana/game.pid
stop

echo "15. a download (the Downloads tile's runner in transfer.pid): the lid shut makes it dark, the sleep waits for it"
asleep_in() { for i in $(seq $(($1 * 10))); do [ -e /run/test/wake.asleep ] && return 0; sleep 0.1; done; return 1; }
setsid sleep 600 & DL=$!; sleep 0.1; echo $DL > /run/banana/transfer.pid
start
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1; sleep 1
asleep 2>/dev/null && bad "it suspended during the download" || ok "no suspend during the download"
[ "$(cat /sys/class/backlight/backlight0/bl_power)" = 4 ] && ok "panels dark" || bad "backlight bl_power $(cat /sys/class/backlight/backlight0/bl_power)"
grep -q 'lid closed during a download' /data/banana/logs/sleep.log && ok "logged" || bad "not logged"
kill $DL; wait $DL 2>/dev/null || true      # the download done: asleep within the 5 s look
asleep_in 9 && ok "asleep once the download is done" || bad "awake after the download"
grep -q 'sleep (lid closed, the download done)' /data/banana/logs/sleep.log && ok "logged why" || bad "the sleep's reason not logged"
echo 0 > /run/test/lid; wake
stop
# (the idle sleep waits for it the same way, as for awake.pid; its whole minutes are too long for this test)
echo "   ...and the idle sleep waits for it too"
setsid sleep 600 & DL=$!; sleep 0.1; echo $DL > /run/banana/transfer.pid
start "autosleep_minutes = 0.03" "dim_minutes = 0"     # 1.8 s
sleep 2.5
asleep 2>/dev/null && { bad "it slept for idleness during a download"; wake; } || ok "no idle sleep during a download"
kill $DL; wait $DL 2>/dev/null || true
asleep_in 9 && ok "asleep for idleness once it is done" || bad "no idle sleep after the download"
wake
stop
echo "   ...and with a game running, the lid sleeps as ever"
setsid sleep 600 & DL=$!; sleep 0.1; echo $DL > /run/banana/transfer.pid
echo $GAME > /run/banana/game.pid
start
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1
asleep && ok "suspended on the lid with a game running (the download is paused)" || bad "no suspend with a game running"
echo 0 > /run/test/lid; wake
kill $DL; wait $DL 2>/dev/null || true
rm -f /run/banana/game.pid /run/banana/transfer.pid
stop
echo "   ...and a runner left stopped (banana-ui went away during a game) holds nothing: the lid sleeps"
setsid sleep 600 & DL=$!; sleep 0.1; kill -STOP $DL; echo $DL > /run/banana/transfer.pid
start
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1
asleep && ok "suspended on the lid with the runner stopped" || bad "a stopped runner held the sleep"
echo 0 > /run/test/lid; wake
kill -CONT $DL; kill $DL; wait $DL 2>/dev/null || true
rm -f /run/banana/transfer.pid
stop

echo "27b. rcK's TERM while the loop is at its own work (alsactl storing the volume): the loop's stop, the recording written out"
# (only a TERM in the loop's poll was the loop's: one while it read banana-ui's datagram, the touchscreen or stored the
# volume ended bananad at once, its last lines lost. The stand-in alsactl holds the store until the test lets it go)
mkdir -p "$W/bin"; mkfifo /run/test/alsactl-go
printf '#!/bin/sh\n[ "$3" = store ] || exit 0\n: > /run/test/alsactl-storing\nread x < /run/test/alsactl-go\n' > "$W/bin/alsactl"
chmod +x "$W/bin/alsactl"; rm -f /run/test/alsactl-storing
P0=$PATH; PATH="$W/bin:$PATH"; start "recorder = on"; PATH=$P0
F=$(cat /run/banana/recording 2>/dev/null)
kill -HUP $BD     # (the settings read again: the volume stored 2 s later, as after the settings screen)
soon test -e /run/test/alsactl-storing || bad "alsactl store not started in 5 s ($(bd_state))"
kill $BD; sleep 0.3
case $(awk '{print $3}' /proc/$BD/stat 2>/dev/null) in ''|Z) bad "bananad gone at the TERM, in the middle of the store" ;; *) ok "the TERM waits for the loop" ;; esac
timeout 5 sh -c 'echo > /run/test/alsactl-go' || bad "the stand-in alsactl not waiting"
stop
grep -q "bananad  settings read again" "$F" && grep -q "bananad  stopped" "$F" && ok "stopped: the lines before it and the stop, on the card" || bad "at a TERM during the store: $(tail -n 2 "$F" | tr '\n' '|')"
rm -f /run/test/alsactl-go /run/test/alsactl-storing

echo "28. the game switcher: F tapped twice in a game (or held, game_switcher = hold) closes it and writes the menu's switch-request"
# (a game with no emulator bananad knows: SIGTERM; no picture here, BANANAD_TEST_PANEL_DRAWN says there's no display)
BTN_Z=309 BTN_MODE=316 BTN_EAST=305
ftap() { ev $EV_KEY $BTN_MODE 1; sleep 0.05; ev $EV_KEY $BTN_MODE 0; }
ftwice() { ftap; sleep 0.1; ftap; }
swgame() { rm -f /run/banana/switch-request /run/banana/switching; BANANA_ROM=/roms/gba/Orchard.gba setsid sleep 600 & SG=$!; sleep 0.2; echo $SG > /run/banana/game.pid; }
swgone() { [ "$(awk '{print $3}' /proc/$SG/stat 2>/dev/null)" = Z ] || ! kill -0 $SG 2>/dev/null; }
start
swgame
still() { kill -0 $SG 2>/dev/null && [ ! -e /run/banana/switch-request ]; }
ftap; sleep 0.8
still && ok "F tapped once: the game goes on" || bad "one tap closed the game ($(bd_state))"
ftap; sleep 0.8; ftap; sleep 0.8
still && ok "two taps 0.8 s apart: two single ones" || bad "slow taps switched ($(bd_state))"
ftap; sleep 0.1; ev $EV_KEY $BTN_MODE 1; sleep 0.1; ev $EV_KEY $BTN_EAST 1; ev $EV_KEY $BTN_EAST 0; ev $EV_KEY $BTN_MODE 0; sleep 0.5
still && ok "the second with another button: a combo's, the game goes on" || bad "F, F + A switched ($(bd_state))"
ftap; sleep 0.05; ev $EV_KEY $BTN_EAST 1; ev $EV_KEY $BTN_EAST 0; ftap; sleep 0.5
still && ok "another button between the two: the game goes on" || bad "F, A, F switched ($(bd_state))"
ev $EV_KEY $BTN_MODE 1; sleep 1.2; ev $EV_KEY $BTN_MODE 0; sleep 0.3
still && ok "F held: nothing of the switcher's" || bad "F held switched ($(bd_state))"
ev $EV_KEY $BTN_Z 1; sleep 0.2; ev $EV_KEY $BTN_Z 0; sleep 0.6
still && ok "the back button: nothing of the switcher's" || bad "Back switched ($(bd_state))"
ftwice
soon test -e /run/banana/switch-request && ok "F twice: the switch-request" || bad "no switch-request 5 s after F twice ($(bd_state))"
grep -qx 'rom=/roms/gba/Orchard.gba' /run/banana/switch-request && grep -qx 'saved=0' /run/banana/switch-request && ! grep -q '^shot=' /run/banana/switch-request &&
    ok "it names the game, no resume state, no picture" || bad "switch-request: $(tr '\n' '|' < /run/banana/switch-request 2>/dev/null)"
soon swgone && [ ! -e /run/banana/switching ] && ok "the game closed, switching gone" || bad "the game still there after the switch"
# the picture's panels: the game's only. Both lit: both (a DS game); the bottom dark (one_panel_dark): the top; the
# game panel's (banana-ui's game-screen, the game on the bottom): the bottom, lit as the other one is
swshot() {     # swshot <top bl_power> <bottom bl_power> <game-screen|-> <what the log says>
    echo $1 > /sys/class/backlight/backlight1/bl_power; echo $2 > /sys/class/backlight/backlight0/bl_power
    if [ "$3" = - ]; then rm -f /run/banana/game-screen; else echo $3 > /run/banana/game-screen; fi
    swgame; ftwice
    soon test -e /run/banana/switch-request || true
    tail -n 30 /data/banana/logs/sleep.log | grep -q "the picture of $4\$" && ok "picture: $4 (bl_power $1 $2, game-screen $3)" ||
        bad "picture with $1 $2 $3: want $4, got: $(grep 'the picture of' /data/banana/logs/sleep.log | tail -n 1)"
    soon swgone || true
}
swshot 0 0 - "both panels"
swshot 0 4 - "the top panel"
swshot 0 0 bottom "the bottom panel"
echo 0 > /sys/class/backlight/backlight0/bl_power; rm -f /run/banana/game-screen
stop
start "game_switcher = off"
swgame
ftwice; sleep 0.8
kill -0 $SG 2>/dev/null && [ ! -e /run/banana/switch-request ] && ok "game_switcher = off: F twice is the emulator's" || bad "the switcher off still switched"
stop
start "game_switcher = long"	# (a longer hold, in the versions before: on)
swgame; ftwice
soon test -e /run/banana/switch-request && ok "game_switcher = long, an older card's: on" || bad "long: no switch-request"
stop
soon swgone || true
start "game_switcher = hold"	# (Settings' Hold Home: F held alone half a second)
swgame
ftwice; sleep 0.8
still && ok "hold: F twice is the emulator's" || bad "hold: F twice switched ($(bd_state))"
ev $EV_KEY $BTN_MODE 1; sleep 0.3; ev $EV_KEY $BTN_MODE 0; sleep 0.5
still && ok "hold: F let go after 0.3 s: the game goes on" || bad "hold: a short press switched ($(bd_state))"
ev $EV_KEY $BTN_MODE 1; sleep 0.2; ev $EV_KEY $BTN_EAST 1; ev $EV_KEY $BTN_EAST 0; sleep 0.6; ev $EV_KEY $BTN_MODE 0; sleep 0.3
still && ok "hold: F held with another button: a combo's" || bad "hold: F + A switched ($(bd_state))"
ev $EV_KEY $BTN_MODE 1; sleep 0.8
soon test -e /run/banana/switch-request && ok "hold: F held half a second: the switch-request" || bad "hold: no switch-request after F held ($(bd_state))"
ev $EV_KEY $BTN_MODE 0
soon swgone && ok "hold: the game closed" || bad "hold: the game still there"
stop
kill $SG 2>/dev/null || true; rm -f /run/banana/game.pid /run/banana/switch-request	# (gone already: the switch closed it)

kill $UI $GAME 2>/dev/null || true
echo "sleep test: $pass passed, $fail failed"
[ $fail = 0 ]
