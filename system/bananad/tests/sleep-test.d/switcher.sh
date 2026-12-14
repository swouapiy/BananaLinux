# The game switcher (F, BTN_MODE), sourced by sleep-test.sh: F pressed twice quickly, alone, in a game saves it and
# closes it (a stand-in game: game_save_quit's SIGTERM), and /run/banana/switch-request names its ROM once it has gone.
# One press, two presses too far apart, F held, F with another button, no game, or game_switcher = off: nothing.
BTN_MODE=316; BTN_SOUTH=304
SW=/run/test/switcher; mkdir -p $SW
cp "$(command -v sleep)" $SW/other
f() { ev $EV_KEY $BTN_MODE 1; sleep ${1:-0.1}; ev $EV_KEY $BTN_MODE 0; }
swgame() { BANANA_ROM=/data/roms/gba/Test.gba setsid $SW/other 600 & GAME=$!; sleep 0.1; echo $GAME > /run/banana/game.pid; rm -f /run/banana/switch-request; }
swgone() { for i in $(seq 30); do kill -0 $GAME 2>/dev/null || return 0; sleep 0.1; done; return 1; }
swreq() { for i in $(seq 20); do [ -e /run/banana/switch-request ] && return 0; sleep 0.1; done; return 1; }
swdone() { kill $GAME 2>/dev/null || true; wait $GAME 2>/dev/null || true; rm -f /run/banana/game.pid /run/banana/switch-request /run/banana/switching; }
start

echo "switcher 1. F twice quickly in a game: the game saves and closes, the menu told which"
swgame
f; sleep 0.15; f
swgone && ok "the game closed" || bad "the game still runs"
swreq && ok "switch-request written" || bad "no switch-request"
grep -q '^rom=/data/roms/gba/Test.gba$' /run/banana/switch-request 2>/dev/null && ok "it names the game's ROM" || bad "the request doesn't name the ROM"
grep -q 'F twice: the game switcher' /data/banana/logs/sleep.log && ok "logged" || bad "not logged"
swdone

echo "switcher 2. F once: the game plays on"
swgame
f; sleep 1.2
kill -0 $GAME 2>/dev/null && [ ! -e /run/banana/switch-request ] && ok "one press: plays on" || bad "one press closed the game"
swdone

echo "switcher 3. two presses too far apart (0.9 s): the game plays on"
swgame
f; sleep 0.9; f; sleep 1.2
kill -0 $GAME 2>/dev/null && ok "slow presses: plays on" || bad "two slow presses closed the game"
swdone

echo "switcher 4. F held (not a quick press), then F: the game plays on"
swgame
f 0.8; sleep 0.1; f; sleep 1.2
kill -0 $GAME 2>/dev/null && ok "a hold then a press: plays on" || bad "a hold then a press closed the game"
swdone

echo "switcher 5. F + A, then F: a combination, not a double press"
swgame
ev $EV_KEY $BTN_MODE 1; ev $EV_KEY $BTN_SOUTH 1; ev $EV_KEY $BTN_SOUTH 0; ev $EV_KEY $BTN_MODE 0
sleep 0.1; f; sleep 1.2
kill -0 $GAME 2>/dev/null && ok "F + A then F: plays on" || bad "F + A then F closed the game"
swdone

echo "switcher 6. A between the two presses of F: not a double press"
swgame
f; ev $EV_KEY $BTN_SOUTH 1; ev $EV_KEY $BTN_SOUTH 0; f; sleep 1.2
kill -0 $GAME 2>/dev/null && ok "F, A, F: plays on" || bad "F, A, F closed the game"
swdone

echo "switcher 7. no game: F twice, nothing (the menu's own F opens it there)"
f; sleep 0.15; f; sleep 0.5
[ ! -e /run/banana/switch-request ] && kill -0 $BD 2>/dev/null && ok "no request, bananad runs on" || bad "a request with no game"
stop

echo "switcher 8. game_switcher = off: F twice is the emulator's"
start "game_switcher = off"
swgame
f; sleep 0.15; f; sleep 1.2
kill -0 $GAME 2>/dev/null && ok "off: plays on" || bad "off: F twice closed the game"
swdone
stop
rm -rf $SW
