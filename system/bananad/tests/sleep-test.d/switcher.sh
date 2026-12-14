# The game switcher, sourced by sleep-test.sh: the home button (BTN_Z) held for a second in a game saves it and closes
# it (a stand-in game: game_save_quit's SIGTERM), and /run/banana/switch-request names its ROM once it has gone. A
# short press, a hold let go before the second, no game, or game_switcher = off: nothing.
BTN_Z=309
SW=/run/test/switcher; mkdir -p $SW
cp "$(command -v sleep)" $SW/other
home() { ev $EV_KEY $BTN_Z 1; sleep ${1:-0.1}; ev $EV_KEY $BTN_Z 0; }
swgame() { BANANA_ROM=/data/roms/gba/Test.gba setsid $SW/other 600 & GAME=$!; sleep 0.1; echo $GAME > /run/banana/game.pid; rm -f /run/banana/switch-request; }
swgone() { for i in $(seq 30); do kill -0 $GAME 2>/dev/null || return 0; sleep 0.1; done; return 1; }
swreq() { for i in $(seq 20); do [ -e /run/banana/switch-request ] && return 0; sleep 0.1; done; return 1; }
swdone() { kill $GAME 2>/dev/null || true; wait $GAME 2>/dev/null || true; rm -f /run/banana/game.pid /run/banana/switch-request /run/banana/switching; }
start

echo "switcher 1. home held in a game: the game saves and closes, the menu told which"
swgame
home 1.4
swgone && ok "the game closed" || bad "the game still runs"
swreq && ok "switch-request written" || bad "no switch-request"
grep -q '^rom=/data/roms/gba/Test.gba$' /run/banana/switch-request 2>/dev/null && ok "it names the game's ROM" || bad "the request doesn't name the ROM"
grep -q 'home held: the game switcher' /data/banana/logs/sleep.log && ok "logged" || bad "not logged"
swdone

echo "switcher 2. a short press of home: the game plays on"
swgame
home; sleep 1.2
kill -0 $GAME 2>/dev/null && [ ! -e /run/banana/switch-request ] && ok "a short press: plays on" || bad "a short press closed the game"
swdone

echo "switcher 3. home let go before the second: the game plays on"
swgame
home 0.5; sleep 1
kill -0 $GAME 2>/dev/null && ok "half a second: plays on" || bad "half a second closed the game"
swdone

echo "switcher 4. no game: home held, nothing (the menu's own F opens it there)"
home 1.4; sleep 0.3
[ ! -e /run/banana/switch-request ] && kill -0 $BD 2>/dev/null && ok "no request, bananad runs on" || bad "a request with no game"
stop

echo "switcher 5. game_switcher = off: home held is the game's"
start "game_switcher = off"
swgame
home 1.4; sleep 0.5
kill -0 $GAME 2>/dev/null && ok "off: plays on" || bad "off: home held closed the game"
swdone
stop
rm -rf $SW
