#!/usr/bin/env python3
# A stand-in for retroachievements.org's dorequest.php (ui/tests/raproxy.sh): login2, achievementsets, startsession,
# awardachievement (o and v checked as the site checks them), ping. Each request's form goes to <log> as a line of JSON.
#   fake-ra.py <port> <log>
import hashlib, json, sys, time
from http.server import BaseHTTPRequestHandler, HTTPServer
from urllib.parse import parse_qs

PORT, LOG = int(sys.argv[1]), sys.argv[2]
unlocked = {1001: 1700000000}

class H(BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_POST(self):
        n = int(self.headers.get('Content-Length', 0))
        f = {k: v[0] for k, v in parse_qs(self.rfile.read(n).decode()).items()}
        f['_ua'] = self.headers.get('User-Agent', '')
        with open(LOG, 'a') as lg: lg.write(json.dumps(f) + '\n')
        r = f.get('r')
        if r == 'login2':
            out = {'Success': True, 'User': f['u'], 'Token': 'TOK', 'Score': 100, 'SoftcoreScore': 50, 'Messages': 0}
        elif r == 'achievementsets':
            out = {'Success': True, 'GameId': 42, 'Title': 'Test', 'Sets': [{'Achievements': [
                {'ID': 1001, 'Points': 5}, {'ID': 1002, 'Points': 10}, {'ID': 1003, 'Points': 25}]}]}
        elif r == 'startsession':
            out = {'Success': True, 'Unlocks': [{'ID': a, 'When': w} for a, w in unlocked.items()], 'HardcoreUnlocks': [], 'ServerNow': int(time.time())}
        elif r == 'awardachievement':
            a, o = int(f['a']), f.get('o', '')
            sig = f['a'] + f['u'] + f['h'] + ((f['a'] + o) if o else '')
            if hashlib.md5(sig.encode()).hexdigest() != f.get('v'):
                out = {'Success': False, 'Error': 'Invalid signature'}
            elif a in unlocked:
                out = {'Success': False, 'Error': 'User already has this achievement unlocked.'}
            else:
                unlocked[a] = int(time.time()) - int(o or 0)
                out = {'Success': True, 'AchievementID': a, 'Score': 100, 'SoftcoreScore': 75}
        else:
            out = {'Success': True}
        b = json.dumps(out).encode()
        self.send_response(200); self.send_header('Content-Type', 'application/json')
        self.send_header('Content-Length', str(len(b))); self.end_headers(); self.wfile.write(b)

HTTPServer(('127.0.0.1', PORT), H).serve_forever()
