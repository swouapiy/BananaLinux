# Back (BTN_Z), sourced by sleep-test.sh: held for a second in any game the menu started, it saves and quits (stand-ins
# here: game_save_quit's SIGTERM); a short press is the game's own, but in PICO-8's Splore, where its release ends
# PICO-8 with /run/banana/pico8-back left (run-pico8 starts Splore again). One that doesn't quit is ended, with all
# it started (the game's cgroup). Stand-in games: sleep under the names
# bananad looks for (run-port, pico8_64), each in its own process group as the menu starts them.
BTN_Z=309
BK=/run/test/back; mkdir -p $BK
cp "$(command -v sleep)" $BK/run-port; cp "$(command -v sleep)" $BK/pico8_64; cp "$(command -v sleep)" $BK/other
back() { ev $EV_KEY $BTN_Z 1; ev $EV_KEY $BTN_Z 0; }
hold() { ev $EV_KEY $BTN_Z 1; sleep ${1:-1.4}; ev $EV_KEY $BTN_Z 0; }
game() { setsid $BK/$1 600 & GAME=$!; sleep 0.1; echo $GAME > /run/banana/game.pid; }
gone() { for i in $(seq 30); do kill -0 $GAME 2>/dev/null || return 0; sleep 0.1; done; return 1; }
done_game() { kill $GAME 2>/dev/null || true; wait $GAME 2>/dev/null || true; rm -f /run/banana/game.pid /run/banana/pico8-splore /run/banana/pico8-back; }
start

echo "back 1. a port: a short press is the port's, held it quits"
game run-port
back; back; sleep 1
kill -0 $GAME 2>/dev/null && ok "short presses: the port plays on" || bad "a short press ended the port"
hold
gone && ok "held: the port quit" || bad "held: the port still runs"
grep -q 'back held: the game saves and quits' /data/banana/logs/sleep.log && ok "logged" || bad "not logged"
done_game

echo "back 2. any other game: the same"
game other
back; sleep 1
kill -0 $GAME 2>/dev/null && ok "a short press: plays on" || bad "a short press ended the game"
hold
gone && ok "held: the game quit" || bad "held: the game still runs"
done_game

echo "back 3. let go before the second: not a hold"
game other
hold 0.5; sleep 1
kill -0 $GAME 2>/dev/null && ok "half a second: plays on" || bad "half a second ended the game"
done_game

echo "back 4. PICO-8 on Splore: a short press, ended with pico8-back left (Splore again); held, ended with none"
game pico8_64; : > /run/banana/pico8-splore
back
gone && ok "short: PICO-8 ended" || bad "short: PICO-8 still runs"
[ -e /run/banana/pico8-back ] && ok "pico8-back left for run-pico8" || bad "no pico8-back"
done_game
game pico8_64; : > /run/banana/pico8-splore
hold
gone && ok "held: PICO-8 ended" || bad "held: PICO-8 still runs"
sleep 0.3
[ ! -e /run/banana/pico8-back ] && ok "no pico8-back: not started again" || bad "pico8-back left after a hold"
done_game

echo "back 5. PICO-8 on a cart of its own (no Splore): a short press does nothing"
game pico8_64
back; sleep 1
kill -0 $GAME 2>/dev/null && [ ! -e /run/banana/pico8-back ] && ok "plays on" || bad "a short press ended a cart not from Splore"
done_game

echo "back 6. an app that ignores SIGTERM: held, it is ended all the same once BACK_GRACE (5 s) is up, and a helper it"
echo "   started in a session of its own (out of its process group) with it: the game's cgroup, as rcS and banana-ui make it"
CGP=
if { grep -q ' /sys/fs/cgroup cgroup2 ' /proc/mounts || mount -t cgroup2 none /sys/fs/cgroup 2>/dev/null; } && mkdir -p /sys/fs/cgroup/game 2>/dev/null; then
    CGP=/sys/fs/cgroup/game/cgroup.procs
fi
cat > $BK/stubborn <<EOS
#!/bin/sh
[ -n "$CGP" ] && echo \$\$ > "$CGP"    # (banana-ui's child does this before its exec)
trap '' TERM
setsid sleep 600 & echo \$! > $BK/helper.pid
while :; do sleep 1; done
EOS
chmod +x $BK/stubborn
game stubborn; sleep 0.3
hold
sleep 2
kill -0 $GAME 2>/dev/null && ok "SIGTERM ignored: still there 2 s on" || bad "the app was gone before its time (it ignores SIGTERM)"
for i in $(seq 80); do kill -0 $GAME 2>/dev/null || break; sleep 0.1; done
kill -0 $GAME 2>/dev/null && bad "held: an app ignoring SIGTERM still runs after BACK_GRACE" || ok "held: ended after BACK_GRACE"
grep -q "back held: the game didn't quit in time: ended" /data/banana/logs/sleep.log && ok "logged" || bad "the ending not logged"
H=$(cat $BK/helper.pid 2>/dev/null)
if [ -n "$CGP" ]; then
    sleep 0.3
    kill -0 "$H" 2>/dev/null && bad "the helper in a session of its own still runs" || ok "the helper out of its process group ended with it (the cgroup)"
else
    echo "  SKIP: no cgroup2 here: the helper out of the process group (needs the game's cgroup)"
fi
kill -9 "$H" 2>/dev/null || true
done_game
[ -n "$CGP" ] && rmdir /sys/fs/cgroup/game 2>/dev/null || true

echo "back 7. no game: held, nothing happens"
hold
kill -0 $BD 2>/dev/null && ok "bananad runs on" || bad "bananad gone"

stop
rm -rf $BK
