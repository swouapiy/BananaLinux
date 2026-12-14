# F (BTN_MODE) and the home button (BTN_Z), sourced by sleep-test.sh. F held alone for a second in any game the menu
# started saves it and quits (stand-ins here: game_save_quit's SIGTERM); a short press is the game's own, and another
# button pressed with it (F + A, F + volume) makes it a combination, not a hold. The home button's short press is the
# game's own, but in PICO-8's Splore, where its release ends PICO-8 with /run/banana/pico8-back left (run-pico8 starts
# Splore again); held, it is the game switcher (switcher.sh). Stand-in games: sleep under the names bananad looks for
# (run-port, pico8_64), each in its own process group as the menu starts them.
BTN_Z=309; BTN_MODE=316; BTN_SOUTH=304
BK=/run/test/back; mkdir -p $BK
cp "$(command -v sleep)" $BK/run-port; cp "$(command -v sleep)" $BK/pico8_64; cp "$(command -v sleep)" $BK/other
back() { ev $EV_KEY $BTN_Z 1; ev $EV_KEY $BTN_Z 0; }
f() { ev $EV_KEY $BTN_MODE 1; ev $EV_KEY $BTN_MODE 0; }
fhold() { ev $EV_KEY $BTN_MODE 1; sleep ${1:-1.4}; ev $EV_KEY $BTN_MODE 0; }
game() { setsid $BK/$1 600 & GAME=$!; sleep 0.1; echo $GAME > /run/banana/game.pid; }
gone() { for i in $(seq 30); do kill -0 $GAME 2>/dev/null || return 0; sleep 0.1; done; return 1; }
done_game() { kill $GAME 2>/dev/null || true; wait $GAME 2>/dev/null || true; rm -f /run/banana/game.pid /run/banana/pico8-splore /run/banana/pico8-back /run/banana/switch-request /run/banana/switching; }
start "game_switcher = off"

echo "back 1. a port: short presses of F and home are the port's, F held it quits"
game run-port
f; back; f; sleep 1
kill -0 $GAME 2>/dev/null && ok "short presses: the port plays on" || bad "a short press ended the port"
fhold
gone && ok "F held: the port quit" || bad "F held: the port still runs"
grep -q 'F held: the game saves and quits' /data/banana/logs/sleep.log && ok "logged" || bad "not logged"
done_game

echo "back 2. any other game: the same"
game other
f; sleep 1
kill -0 $GAME 2>/dev/null && ok "a short press: plays on" || bad "a short press ended the game"
fhold
gone && ok "F held: the game quit" || bad "F held: the game still runs"
done_game

echo "back 3. F let go before the second: not a hold"
game other
fhold 0.5; sleep 1
kill -0 $GAME 2>/dev/null && ok "half a second: plays on" || bad "half a second ended the game"
done_game

echo "back 4. F with another button (F + A held together): a combination, not a hold"
game other
ev $EV_KEY $BTN_MODE 1; sleep 0.2; ev $EV_KEY $BTN_SOUTH 1; ev $EV_KEY $BTN_SOUTH 0; sleep 1.3; ev $EV_KEY $BTN_MODE 0; sleep 0.5
kill -0 $GAME 2>/dev/null && ok "F + A: plays on" || bad "F + A held ended the game"
done_game

echo "back 5. PICO-8 on Splore: a short press of home, ended with pico8-back left (Splore again); F held, ended with none"
game pico8_64; : > /run/banana/pico8-splore
back
gone && ok "short: PICO-8 ended" || bad "short: PICO-8 still runs"
[ -e /run/banana/pico8-back ] && ok "pico8-back left for run-pico8" || bad "no pico8-back"
done_game
game pico8_64; : > /run/banana/pico8-splore
fhold
gone && ok "F held: PICO-8 ended" || bad "F held: PICO-8 still runs"
sleep 0.3
[ ! -e /run/banana/pico8-back ] && ok "no pico8-back: not started again" || bad "pico8-back left after F held"
done_game

echo "back 6. PICO-8 on a cart of its own (no Splore): a short press of home does nothing"
game pico8_64
back; sleep 1
kill -0 $GAME 2>/dev/null && [ ! -e /run/banana/pico8-back ] && ok "plays on" || bad "a short press ended a cart not from Splore"
done_game

echo "back 7. the switcher off: home held does nothing"
game other
ev $EV_KEY $BTN_Z 1; sleep 1.4; ev $EV_KEY $BTN_Z 0; sleep 0.5
kill -0 $GAME 2>/dev/null && ok "home held, switcher off: plays on" || bad "home held ended the game with the switcher off"
done_game

echo "back 8. no game: F held, nothing happens"
fhold
kill -0 $BD 2>/dev/null && ok "bananad runs on" || bad "bananad gone"

stop
rm -rf $BK
