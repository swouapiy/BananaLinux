# sleep-test.sh scenario: sleep requests that must not outlive the sleep, or the failed one
# (sourced by sleep-test.sh, after its own: its helpers start, stop, ev, wake, asleep, ok and bad)
# (asleep: bananad has written "mem" and waits for the wake, wake.asleep says so)
sr_asleep_in() { for i in $(seq $(($1 * 10))); do [ -e /run/test/wake.asleep ] && return 0; sleep 0.1; done; return 1; }

echo "sleep-requests 1. the menu's Sleep, then the lid shut at once: one sleep, and awake when the lid opens"
# (the menu's request is half a second on; the lid's sleep came first and the request stayed: the handheld went back
# to sleep the moment it was opened, and that sleep the lid doesn't end)
rm -f /run/banana/game.pid /run/banana/transfer.pid
start
: > /run/banana/sleep-now; kill -HUP $BD; sleep 0.15
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1
if asleep; then ok "asleep (the lid)"; echo 0 > /run/test/lid; wake; else bad "no sleep"; echo 0 > /run/test/lid; fi
if sr_asleep_in 2; then bad "asleep again right after the lid opened (the menu's Sleep from before)"; wake; else ok "awake after the lid opened"; fi
[ "$(grep -c "sleep (the menu's Sleep)" /data/banana/logs/sleep.log)" = 0 ] && ok "no second sleep logged" || bad "logged: $(grep 'sleep (' /data/banana/logs/sleep.log | tail -n 2 | tr '\n' '|')"
# ...and the menu's Sleep on its own still sleeps
: > /run/banana/sleep-now; kill -HUP $BD
if sr_asleep_in 3; then ok "the menu's Sleep alone: asleep"; wake; else bad "the menu's Sleep alone: no sleep"; fi
stop

echo "sleep-requests 2. a sleep that failed with the lid open doesn't stop a later \"lid still closed\" sleep"
# (the power button's sleep fails three times; from then on a lid shut during a download stayed dark and awake after
# the download was done, until the battery guard)
: > /data/banana/logs/sleep.log
rm -f /sys/power/state; mkdir /sys/power/state      # (a directory can't be written: the suspend fails)
start
ev $EV_KEY $KEY_POWER 1; ev $EV_KEY $KEY_POWER 0; sleep 2
grep -q 'suspend failed' /data/banana/logs/sleep.log && ok "the power button's sleep failed" || bad "(the test itself: no failed suspend)"
rmdir /sys/power/state; mkfifo /sys/power/state; exec 5<>/sys/power/state     # suspends work again
echo "[s2idle] deep" > /sys/power/mem_sleep
setsid sleep 600 & SRD=$!; sleep 0.1; echo $SRD > /run/banana/transfer.pid
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1; sleep 1
grep -q 'lid closed during a download' /data/banana/logs/sleep.log && ok "the lid shut during a download: dark and awake" || bad "not held for the download"
kill $SRD; wait $SRD 2>/dev/null || true
# (woken only when it sleeps: nothing would answer the wake otherwise, and the test would wait for good)
if sr_asleep_in 9; then ok "asleep once the download is done"; echo 0 > /run/test/lid; wake; else bad "still awake after the download (lid shut)"; echo 0 > /run/test/lid; fi
rm -f /run/banana/transfer.pid
stop

echo "sleep-requests 3. the menu's Sleep asked for while bananad is busy (a pad just plugged in) sleeps all the same"
# (bananad waits 0.2 s for a new input device's node, outside its poll. A SIGHUP then set the flag and the poll that
# followed slept on for up to a minute, until the next battery look or a button: Power > Sleep did nothing, and the
# handheld went to sleep at the next press instead)
rm -f /run/banana/game.pid
start
: > /dev/input/js0; sleep 0.05
: > /run/banana/sleep-now; kill -HUP $BD
if sr_asleep_in 3; then ok "asleep within 3 s"; wake; else bad "no sleep: the SIGHUP that came outside the poll waits for the next event"; fi
rm -f /dev/input/js0 /run/banana/sleep-now
stop

echo "sleep-requests 4. a Bshare transfer (awake.d): the lid shut goes dark but awake until it's over; a stale one doesn't hold"
# (Bshare's send or receive keeps its pid in /run/banana/awake.d and writes it again while files move; one not written
# for 2 minutes is a transfer that hung, and must not keep the handheld awake all night)
: > /data/banana/logs/sleep.log
rm -f /run/banana/game.pid /run/banana/transfer.pid
mkdir -p /run/banana/awake.d
start
setsid sleep 600 & AWJ=$!; sleep 0.1; echo $AWJ > /run/banana/awake.d/bshare-send
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1; sleep 1
grep -q 'lid closed during a download' /data/banana/logs/sleep.log && ok "the lid shut during a Bshare transfer: dark and awake" || bad "not held for the transfer"
rm -f /run/banana/awake.d/bshare-send     # (the transfer over: Bshare takes its file away)
if sr_asleep_in 9; then ok "asleep once it's over"; echo 0 > /run/test/lid; wake; else bad "still awake after the transfer (lid shut)"; echo 0 > /run/test/lid; fi
stop
: > /data/banana/logs/sleep.log
start
echo $AWJ > /run/banana/awake.d/bshare-send; command touch -d "@$(( $(date +%s) - 180 ))" /run/banana/awake.d/bshare-send    # (command: the test's own touch() is the touchscreen)
echo 1 > /run/test/lid; ev $EV_SW $SW_LID 1
if sr_asleep_in 6; then ok "a file 3 minutes old (a hung transfer): asleep all the same"; echo 0 > /run/test/lid; wake; else bad "a stale awake.d file kept it awake"; echo 0 > /run/test/lid; fi
kill $AWJ; wait $AWJ 2>/dev/null || true
rm -rf /run/banana/awake.d
stop
