# offline RetroAchievements end to end (sourced by run.sh: $HERE, $OUT, $fail): banana-raproxy between a client that
# asks what RetroArch asks and fake-ra.py, the site going away and coming back
RT=$OUT/raproxy-e2e; rm -rf "$RT"; mkdir -p "$RT"
SP=47711 PP=47712
ra_fail() { echo "FAIL raproxy: $*"; fail=1; }
# ask <form>: the proxy's answer, as RetroArch posts it
ask() { python3 - "$PP" "$1" <<'PY'
import sys, urllib.request
req = urllib.request.Request('http://127.0.0.1:%s/dorequest.php' % sys.argv[1], data=sys.argv[2].encode(),
    headers={'User-Agent': 'RetroArch/1.22.2 (Linux) test', 'Content-Type': 'application/x-www-form-urlencoded'})
try: print(urllib.request.urlopen(req, timeout=15).read().decode())
except urllib.error.HTTPError as e: print('HTTP %d' % e.code)
PY
}
site_up() { python3 "$HERE/tests/fake-ra.py" $SP "$RT/site.log" & SITE=$!; sleep 0.5; }
site_down() { kill $SITE 2>/dev/null; wait $SITE 2>/dev/null || true; }	# (|| true: run.sh is set -e, and a killed one is 143)
printf 'ra_user=banana\nra_retroarch_token=TOK\n' > "$RT/accounts.conf"
export BANANA_RA_URL=http://127.0.0.1:$SP/dorequest.php BANANA_RA_OFFLINE_DIR=$RT/dir BANANA_ACCOUNTS=$RT/accounts.conf
make -s -C "$HERE" banana-raproxy >/dev/null || ra_fail "banana-raproxy didn't build"
site_up
"$HERE/banana-raproxy" serve $PP > "$RT/proxy.out" 2> "$RT/proxy.log" & PROXY=$!
sleep 0.5
# online: a game's start through the proxy, the answers kept
ask "r=login2&u=banana&t=TOK" | grep -q '"Token": "TOK"' || ra_fail "online login not passed on"
ask "r=achievementsets&u=banana&t=TOK&m=abcdef" | grep -q '"GameId": 42' || ra_fail "online set not passed on"
ask "r=startsession&u=banana&t=TOK&g=42&h=0&m=abcdef" | grep -q '"ID": 1001' || ra_fail "online session not passed on"
grep -q '"_ua": "RetroArch/1.22.2 (Linux) test"' "$RT/site.log" || ra_fail "the emulator's User-Agent not passed on"
# offline: the site gone; the same start from the card, an unlock queued and shown in the next session
site_down
ask "r=login2&u=banana&t=TOK" | grep -q '"Success":true' || ra_fail "offline login not answered"
ask "r=achievementsets&u=banana&t=TOK&m=abcdef" | grep -q '"GameId": 42' || ra_fail "offline set not answered from the card"
v=$(python3 -c "import hashlib; print(hashlib.md5(b'1003banana0').hexdigest())")
ask "r=awardachievement&u=banana&t=TOK&a=1003&h=0&m=abcdef&v=$v" | grep -q '"AchievementID":1003' || ra_fail "offline unlock not accepted"
[ "$("$HERE/banana-raproxy" status)" = 1 ] || ra_fail "status: $("$HERE/banana-raproxy" status), not 1 waiting"
ask "r=startsession&u=banana&t=TOK&g=42&h=0&m=abcdef" | grep -q '"ID":1003' || ra_fail "the offline session doesn't have the queued unlock"
ask "r=achievementsets&u=banana&t=TOK&m=never" | grep -q 'HTTP 503' || ra_fail "a set never kept wasn't a 503"
grep -c '"r": "awardachievement"' "$RT/site.log" | grep -qx 0 || ra_fail "an unlock reached the site while it was down"
# back online: the next request through the proxy sends the queue (its age in o, signed as the site checks)
sleep 2
site_up
ask "r=ping&u=banana&t=TOK&g=42" >/dev/null
sleep 1
grep '"r": "awardachievement"' "$RT/site.log" | grep '"a": "1003"' | grep -q '"o": "[0-9]' || ra_fail "the queue not sent with its age: $(grep award "$RT/site.log")"
grep -q 'Invalid signature' "$RT/proxy.log" && ra_fail "the site refused the queue's signature"
[ "$("$HERE/banana-raproxy" status)" = 0 ] || ra_fail "the queue not empty after it went: $("$HERE/banana-raproxy" status)"
# the menu's flush (no game running): another queued unlock, sent by "flush"
site_down
ask "r=awardachievement&u=banana&t=TOK&a=1002&h=0&m=abcdef&v=x" >/dev/null
kill $PROXY; wait $PROXY 2>/dev/null || true
"$HERE/banana-raproxy" flush | grep -q 'kept 1' || ra_fail "flush offline didn't keep it"
site_up
"$HERE/banana-raproxy" flush | grep -q 'sent 1 kept 0' || ra_fail "flush online didn't send it: $("$HERE/banana-raproxy" status)"
grep '"a": "1002"' "$RT/site.log" | grep -q '"_ua": "RetroArch/1.22.2 (Linux) test"' || ra_fail "the menu's flush not as the emulator (User-Agent)"
site_down
unset BANANA_RA_URL BANANA_ACCOUNTS
# the server leaves with the game's process (run-bananafront's exec): watched, gone within a second of it
sleep 1 & W=$!
BANANA_RA_OFFLINE_DIR=$RT/dir2 "$HERE/banana-raproxy" serve 47713 $W > /dev/null 2> "$RT/watch.log" & WP=$!
sleep 2.5
if kill -0 $WP 2>/dev/null; then ra_fail "the server stayed after the game's process"; kill $WP; fi
wait $WP 2>/dev/null || true
grep -q 'the game is over' "$RT/watch.log" || ra_fail "the server didn't say why it left: $(cat "$RT/watch.log")"
unset BANANA_RA_OFFLINE_DIR
[ $fail = 0 ] && echo "raproxy: all checks passed"
