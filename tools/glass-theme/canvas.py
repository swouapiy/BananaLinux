#!/usr/bin/env python3
# Glass themes: every system icon Canvas has (Siddy212/canvas-es, _inc/systems/carousel-icons-icons, CC0 1.0), whether
# Banana runs that system yet or not, so a system added later finds its icon already there. Each one trimmed to what it
# draws and fitted, centred, in 192 x 192, as glass/icons/<Canvas's name>.png. An icon already in that folder (the
# ones picked by hand, Banana's own drawings) is left alone; so is a Canvas icon that is one of those under another
# name (SAME below). The names Canvas spells differently from systems.conf and Plaza's (fetch-ra.py) are listed too
# (ALIAS), so one id finds its icon in both themes. glass-dark.json gets the lines between GEN_START and GEN_END (run
# bake.py after it for Glass light). Canvas's collection icons (auto-*, custom-collections, now-playing, completed)
# come along: the collections use them (and Most played, which Canvas hasn't: its folder with a flame, most_played).
#   python3 tools/glass-theme/canvas.py      (needs Pillow with WebP, and the network)
import json, os, re, sys, tempfile, urllib.request
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
THEMES = os.path.join(HERE, '../../system/rootfs/usr/share/banana/themes')
OUT = os.path.join(THEMES, 'glass/icons')
LIST = 'https://api.github.com/repos/Siddy212/canvas-es/contents/_inc/systems/carousel-icons-icons'
N = 192
# Canvas's name -> the icon already here that is the same picture
SAME = {'tg16cd': 'pcenginecd', 'pico8': 'pico-8', 'music': None, 'ports': None}	# None: ours, a different thing
# an id systems.conf or Plaza uses -> Canvas's name for that system
ALIAS = {
    'jaguar': 'atarijaguar', 'jaguarcd': 'atarijaguarcd', 'gamecube': 'gc', 'bbc': 'bbcmicro', 'astrocde': 'astrocade',
    'cplus4': 'plus4', 'atari8bit': 'atari800', 'mpv': 'mplayer', 'tic80': 'tic-80', 'default': '_default',
    'collections': 'custom-collections',
}
GEN_START = '    // every other icon Canvas has (canvas.py writes these lines: a new system finds its icon here)\n'
GEN_END = "    // (end of canvas.py's lines)\n"


def fit(path):
    im = Image.open(path).convert('RGBA')
    bb = im.getbbox()
    if bb: im = im.crop(bb)
    f = N / max(im.size)
    im = im.resize((max(1, round(im.width * f)), max(1, round(im.height * f))), Image.LANCZOS)
    c = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    c.paste(im, ((N - im.width) // 2, (N - im.height) // 2))
    return c


def most_played():
    """Most played (a collection Canvas has no icon for): Canvas's empty folder with a flame on it, in the grey of
    its collections' signs (needs resvg-py)"""
    import io, resvg_py
    flame = ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" fill="#717171"><path d="M33 4c2 10 14 16 14 31'
             'a15 15 0 0 1-30 0c0-7 3-11 6-14 0 5 2 8 5 9-2-10 2-19 5-26z"/></svg>')
    g = Image.open(io.BytesIO(resvg_py.svg_to_bytes(svg_string=flame, width=256, height=256))).convert('RGBA')
    g = g.crop(g.getbbox())
    h = 52
    g = g.resize((round(g.width * h / g.height), h), Image.LANCZOS)
    base = Image.open(os.path.join(OUT, 'default.png')).convert('RGBA')
    base.alpha_composite(g, (N // 2 - g.width // 2, 104 - h // 2))
    return base


def main():
    files = json.load(urllib.request.urlopen(LIST, timeout=60))
    tmp = tempfile.mkdtemp(prefix='canvas-')
    made = []
    for f in sorted(files, key=lambda f: f['name']):
        name = f['name']
        if not name.endswith('.webp'): continue
        stem = name[:-5]
        if stem in SAME: continue
        key = 'default' if stem == '_default' else stem
        dst = os.path.join(OUT, key + '.png')
        made.append(key)
        if os.path.exists(dst): continue
        src = os.path.join(tmp, name)
        urllib.request.urlretrieve(f['download_url'], src)
        fit(src).save(dst, optimize=True)
        print(key)
    if not os.path.exists(os.path.join(OUT, 'auto-mostplayed.png')):
        most_played().save(os.path.join(OUT, 'auto-mostplayed.png'), optimize=True)
    made.append('auto-mostplayed')
    write_json(sorted(made))


def write_json(keys):
    p = os.path.join(THEMES, 'glass-dark.json')
    src = open(p).read()
    if GEN_START in src:
        a = src.index(GEN_START); b = src.index(GEN_END) + len(GEN_END)
        src = src[:a] + src[b:]
    named = set(re.findall(r'"([^"]+)": "glass/icons/', src))
    items = [(k, k) for k in keys if k not in named]
    have = set(keys) | named
    items += [(a, 'default' if c == '_default' else c) for a, c in sorted(ALIAS.items())
              if a not in have and ('default' if c == '_default' else c) in have]
    lines, line = [], '   '
    for k, v in items:
        item = ' "%s": "glass/icons/%s.png",' % (k, v)
        if len(line) + len(item) > 118:
            lines.append(line); line = '   '
        line += item
    if items: lines.append(line)
    at = src.index('"icons": {\n') + len('"icons": {\n')
    src = src[:at] + GEN_START + ''.join(l + '\n' for l in lines) + GEN_END + src[at:]
    open(p, 'w').write(src)


if __name__ == '__main__':
    main()
