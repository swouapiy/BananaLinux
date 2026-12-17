# Settings > Other systems > a system's L2 ... R3 as Fast-forward, sourced by sleep-test.sh. Fast-forward button Hold
# (/run/banana/ra-buttons "r2 FAST_FORWARD_HELD"): bananad sends RetroArch's FAST_FORWARD (a toggle) on the press and
# again on the release; a release after the game changed sends nothing. Toggle ("r2 FAST_FORWARD") and a job of another
# kind: on the press only.
BTN_TR2=313 BTN_THUMBL=317 BTN_MODE=316
RC=/run/banana/retroarch.cmd
rm -f $RC; mkfifo $RC
( while :; do cat $RC; done >> /run/test/ra-cmd.log ) & RCR=$!
: > /run/test/ra-cmd.log
printf 'r2 FAST_FORWARD_HELD\nl3 SAVE_STATE\nl2 FAST_FORWARD\n' > /run/banana/ra-buttons
start
setsid sleep 600 & GAME=$!; sleep 0.1; echo $GAME > /run/banana/game.pid
ffs() { grep -c '^FAST_FORWARD$' /run/test/ra-cmd.log; }

echo "ra-ff 1. R2 as fast-forward: on while held, off when let go"
ev $EV_KEY $BTN_TR2 1; sleep 0.4
[ "$(ffs)" = 1 ] && ok "pressed: fast-forward on" || bad "pressed: $(ffs) FAST_FORWARD"
ev $EV_KEY $BTN_TR2 0; sleep 0.4
[ "$(ffs)" = 2 ] && ok "let go: off again" || bad "let go: $(ffs) FAST_FORWARD"

echo "ra-ff 2. F pressed during the hold: the release still ends it"
ev $EV_KEY $BTN_TR2 1; sleep 0.2; ev $EV_KEY $BTN_MODE 1; sleep 0.2; ev $EV_KEY $BTN_TR2 0; ev $EV_KEY $BTN_MODE 0; sleep 0.4
[ "$(ffs)" = 4 ] && ok "on and off" || bad "$(ffs) FAST_FORWARD (4 wanted)"

echo "ra-ff 3. another job: the press only"
ev $EV_KEY $BTN_THUMBL 1; sleep 0.2; ev $EV_KEY $BTN_THUMBL 0; sleep 0.4
[ "$(grep -c '^SAVE_STATE$' /run/test/ra-cmd.log)" = 1 ] && [ "$(ffs)" = 4 ] && ok "one SAVE_STATE" || bad "$(cat /run/test/ra-cmd.log | tr '\n' ' ')"

echo "ra-ff 4. the game ended while held: the release doesn't reach the next"
ev $EV_KEY $BTN_TR2 1; sleep 0.3
kill $GAME; sleep 0.2; setsid sleep 600 & GAME=$!; sleep 0.1; echo $GAME > /run/banana/game.pid
ev $EV_KEY $BTN_TR2 0; sleep 0.4
[ "$(ffs)" = 5 ] && ok "no FAST_FORWARD into the next game" || bad "$(ffs) FAST_FORWARD (5 wanted)"

echo "ra-ff 5. Toggle (L2 here): a press on, the release nothing, the next press off"
ev $EV_KEY 312 1; sleep 0.2; ev $EV_KEY 312 0; sleep 0.4
[ "$(ffs)" = 6 ] && ok "pressed and let go: one FAST_FORWARD" || bad "$(ffs) FAST_FORWARD (6 wanted)"
ev $EV_KEY 312 1; sleep 0.2; ev $EV_KEY 312 0; sleep 0.4
[ "$(ffs)" = 7 ] && ok "the next press: one more" || bad "$(ffs) FAST_FORWARD (7 wanted)"
grep -q FAST_FORWARD_HELD /run/test/ra-cmd.log && bad "FAST_FORWARD_HELD reached RetroArch" || ok "RetroArch only gets FAST_FORWARD"

stop
kill $GAME $RCR 2>/dev/null || :
rm -f $RC /run/banana/ra-buttons /run/banana/game.pid
