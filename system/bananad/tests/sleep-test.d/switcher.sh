# The game switcher, sourced by sleep-test.sh: F (BTN_MODE) held alone in a game (half a second; game_switcher = long:
# a second) saves it and closes it (a stand-in game: game_save_quit's SIGTERM), and /run/banana/switch-request names
# its ROM once it has gone. A short press, a hold let go too soon, F with another button (F + A: a combination), no
# game, or game_switcher = off: nothing. Back held stays the quit (back.sh).
BTN_MODE=316; BTN_SOUTH=304
SW=/run/test/switcher; mkdir -p $SW
cp "$(command -v sleep)" $SW/other
fhold() { ev $EV_KEY $BTN_MODE 1; sleep ${1:-0.1}; ev $EV_KEY $BTN_MODE 0; }
swgame() { BANANA_ROM=/data/roms/gba/Test.gba setsid $SW/other 600 & GAME=$!; sleep 0.1; echo $GAME > /run/banana/game.pid; rm -f /run/banana/switch-request; }
swgone() { for i in $(seq 30); do kill -0 $GAME 2>/dev/null || return 0; sleep 0.1; done; return 1; }
swreq() { for i in $(seq 20); do [ -e /run/banana/switch-request ] && return 0; sleep 0.1; done; return 1; }
swdone() { kill $GAME 2>/dev/null || true; wait $GAME 2>/dev/null || true; rm -f /run/banana/game.pid /run/banana/switch-request /run/banana/switching; }
start

echo "switcher 1. F held alone in a game: the game saves and closes, the menu told which"
swgame
fhold 1.4
swgone && ok "the game closed" || bad "the game still runs"
swreq && ok "switch-request written" || bad "no switch-request"
grep -q '^rom=/data/roms/gba/Test.gba$' /run/banana/switch-request 2>/dev/null && ok "it names the game's ROM" || bad "the request doesn't name the ROM"
grep -q 'F held: the game switcher' /data/banana/logs/sleep.log && ok "logged" || bad "not logged"
swdone

echo "switcher 2. a short press of F: the game plays on"
swgame
fhold; sleep 1.2
kill -0 $GAME 2>/dev/null && [ ! -e /run/banana/switch-request ] && ok "a short press: plays on" || bad "a short press closed the game"
swdone

echo "switcher 3. F let go before half a second: the game plays on; held 0.7 s: it closes"
swgame
fhold 0.25; sleep 1
kill -0 $GAME 2>/dev/null && ok "a quarter second: plays on" || bad "a quarter second closed the game"
fhold 0.7
swgone && ok "0.7 s: the game closed" || bad "0.7 s: the game still runs"
swdone

echo "switcher 4. F with another button (F + A, held on): a combination, not the switcher"
swgame
ev $EV_KEY $BTN_MODE 1; sleep 0.2; ev $EV_KEY $BTN_SOUTH 1; ev $EV_KEY $BTN_SOUTH 0; sleep 1.3; ev $EV_KEY $BTN_MODE 0; sleep 0.5
kill -0 $GAME 2>/dev/null && ok "F + A: plays on" || bad "F + A held closed the game"
swdone

echo "switcher 5. no game: F held, nothing (the menu's own F opens it there)"
fhold 1.4; sleep 0.3
[ ! -e /run/banana/switch-request ] && kill -0 $BD 2>/dev/null && ok "no request, bananad runs on" || bad "a request with no game"
stop

echo "switcher 6. game_switcher = long: 0.7 s is the emulator's, 1.4 s the switcher"
start "game_switcher = long"
swgame
fhold 0.7; sleep 0.8
kill -0 $GAME 2>/dev/null && ok "long, 0.7 s: plays on" || bad "long: 0.7 s closed the game"
fhold 1.4
swgone && ok "long, 1.4 s: the game closed" || bad "long, 1.4 s: the game still runs"
swdone
stop

echo "switcher 7. game_switcher = off: F held is the emulator's"
start "game_switcher = off"
swgame
fhold 1.4; sleep 0.5
kill -0 $GAME 2>/dev/null && ok "off: plays on" || bad "off: F held closed the game"
swdone
stop
rm -rf $SW
