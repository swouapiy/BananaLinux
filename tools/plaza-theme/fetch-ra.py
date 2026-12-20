#!/usr/bin/env python3
# Plaza theme: RetroArch's monochrome system shapes (libretro/retroarch-assets, src/xmb/monochrome, CC BY 4.0), one
# per Banana system that RetroArch has, cleaned to plain white shapes (no styles, metadata or namespaces) in ra/<id>.svg.
# make.py draws them on Plaza's tiles. Run again to fetch the ones not in ra/ yet (--again: all of them; needs the
# network).
import os, re, sys, urllib.parse, urllib.request
import xml.etree.ElementTree as ET

HERE = os.path.dirname(os.path.abspath(__file__))
BASE = 'https://raw.githubusercontent.com/libretro/retroarch-assets/master/src/xmb/monochrome/'
# Banana's system id -> RetroArch's file name
RA = {
    'nds': 'Nintendo - Nintendo DS', 'gba': 'Nintendo - Game Boy Advance', 'gbc': 'Nintendo - Game Boy Color',
    'gb': 'Nintendo - Game Boy', 'nes': 'Nintendo - Nintendo Entertainment System',
    'fds': 'Nintendo - Family Computer Disk System', 'snes': 'Nintendo - Super Nintendo Entertainment System',
    'n64': 'Nintendo - Nintendo 64', 'virtualboy': 'Nintendo - Virtual Boy', 'pokemini': 'Nintendo - Pokemon Mini',
    'gameandwatch': 'Nintendo - Game & Watch', 'megadrive': 'Sega - Mega Drive - Genesis',
    'mastersystem': 'Sega - Master System - Mark III', 'gamegear': 'Sega - Game Gear', 'sg-1000': 'Sega - SG-1000',
    'megacd': 'Sega - Mega-CD - Sega CD', 'sega32x': 'Sega - 32X', 'psx': 'Sony - PlayStation',
    'psp': 'Sony - PlayStation Portable', 'c64': 'Commodore - 64', 'zxspectrum': 'Sinclair - ZX Spectrum',
    'ngp': 'SNK - Neo Geo Pocket', 'ngpc': 'SNK - Neo Geo Pocket Color', 'neogeo': 'SNK - Neo Geo',
    'wonderswan': 'Bandai - WonderSwan', 'wonderswancolor': 'Bandai - WonderSwan Color', 'atarilynx': 'Atari - Lynx',
    'atari2600': 'Atari - 2600', 'atari7800': 'Atari - 7800', 'pcengine': 'NEC - PC Engine - TurboGrafx 16',
    'pcenginecd': 'NEC - PC Engine CD - TurboGrafx-CD', 'colecovision': 'Coleco - ColecoVision',
    'intellivision': 'Mattel - Intellivision', 'vectrex': 'GCE - Vectrex', 'odyssey2': 'Magnavox - Odyssey2',
    'arcade': 'Arcade Controller', 'cps1': 'Capcom - CP System I', 'cps2': 'Capcom - CP System II',
    'cps3': 'Capcom - CP System III', 'pico-8': 'PICO-8',
    'pad': 'The 3DO Company - 3DO',     # the generic pad: a system RetroArch has no shape for
}
# every other system RetroArch has a shape for, whether Banana runs it yet or not (#: a new system gets its tile without
# a new fetch): RetroArch's name -> the id systems.conf would give it (Batocera's / ES-DE's folder name where there is
# one). Left out: RetroArch's variants of one system (Digital, DLC, Source Code, Non-Redump...) and its non-systems.
EXTRA = {
    '1292 Advanced Programmable Video System': 'apvs', '2048': '2048', 'ACT - Apricot PC Xi': 'apricotpcxi',
    'APF - Imagination Machine': 'apfim', 'APF - MP-1000': 'apfm1000', 'Acorn - Archimedes': 'archimedes',
    'Acorn - Atom': 'atom', 'Acorn - BBC Micro': 'bbc', 'Acorn - Risc PC': 'riscpc', 'Amazon - Fire TV': 'firetv',
    'Amazon - Luna': 'luna', 'Amstrad - CPC': 'amstradcpc', 'Amstrad - GX4000': 'gx4000',
    'Analogue - Analogue Pocket': 'analoguepocket', 'Anarch': 'anarch', 'Apple - I': 'apple1', 'Apple - II': 'apple2',
    'Apple - II Plus': 'apple2plus', 'Apple - IIe': 'apple2e', 'Apple - IIGS': 'apple2gs', 'Apple - Macintosh': 'macintosh',
    'Apple - Macintosh II': 'macintosh2', 'Apple-Bandai - Pippin': 'pippin', 'Arduboy Inc - Arduboy': 'arduboy',
    'Atari - 5200': 'atari5200', 'Atari - 8-bit Family': 'atari8bit', 'Atari - 800': 'atari800',
    'Atari - Jaguar': 'jaguar', 'Atari - Jaguar CD': 'jaguarcd', 'Atari - Pong': 'pong', 'Atari - ST': 'atarist',
    'Atari - XEGS': 'xegs', 'BBC - Bridge Companion': 'bridgecompanion', 'BBK Electronics - Longman 4980': 'longman4980',
    'Bally - Astrocade': 'astrocde', 'Bandai - Design Master Denshi Mangajuku': 'designmaster',
    'Bandai - Gundam RX-78': 'rx78', 'Bandai - Playdia': 'playdia', 'Bandai - Super Vision 8000': 'supervision8000',
    'Bandai - Tamagotchi P1': 'tamagotchi', 'Bandai - Terebikko': 'terebikko',
    'Benesse - Pocket Challenge V2': 'pocketchallengev2', 'Benesse - Pocket Challenge W': 'pocketchallengew',
    'Bit Corporation - Gamate': 'gamate', 'CHIP-8': 'chip8', 'Cannonball': 'cannonball', 'Casio - Loopy': 'loopy',
    'Casio - PV-1000': 'pv1000', 'Cave Story': 'cavestory', 'ChaiLove': 'chailove',
    'Coleco - ColecoVision ADAM': 'adam', 'Commodore - Amiga': 'amiga', 'Commodore - CBM-II': 'cbm2',
    'Commodore - CD32': 'amigacd32', 'Commodore - CDTV': 'amigacdtv', 'Commodore - PET': 'pet',
    'Commodore - Plus-4': 'cplus4', 'Commodore - VIC-20': 'c20', 'Connor - VideoSmarts': 'videosmarts', 'DICE': 'dice',
    'DOOM': 'prboom', 'DOOM 3': 'doom3', 'DOOM 3 - Resurrection of Evil': 'doom3roe', 'DOS': 'dos',
    'Dinothawr': 'dinothawr', 'Dungeon Crawl Stone Soup': 'dcss', 'Elektor - TV Games Computer': 'elektor',
    'Elektronika - BK-0010_BK-0011': 'bk', 'Elektronika Inzenjering Galaksija': 'galaksija',
    'Emerson - Arcadia 2001': 'arcadia', 'Enterprise - 128': 'enterprise', 'Entex - Adventure Vision': 'advision',
    'Entex - Select-A-Game': 'selectagame', 'Epoch - Cassette Vision': 'cassettevision',
    'Epoch - Game Pocket Computer': 'gamepock', 'Epoch - Super Cassette Vision': 'scv',
    'Epoch - TV Tennis Electrotennis': 'electrotennis', 'FBNeo - Arcade Games': 'fbneo', 'FFmpeg': 'mpv',
    'Fairchild - Channel F': 'channelf', 'Flashback': 'reminiscence', 'Fujitsu - FM Towns': 'fmtowns',
    'Fujitsu - FM-7': 'fm7', 'Fujitsu - FMR50': 'fmr50', 'Fukutake Publishing - StudyBox': 'studybox',
    'Funtech - Super Acan': 'supracan', 'Game Music Emu': 'vgmplay', 'GameMaker': 'gamemaker',
    'GamePark - GP2X': 'gp2x', 'GamePark - GP32': 'gp32', 'Gong': 'gong', 'Handheld Electronic Game': 'lcdgames',
    'Hartung - Game Master': 'gmaster', 'Hitachi - S1': 'hitachis1', 'IBM - PC and Compatibles': 'pc',
    'Infocom - Z-Machine': 'zmachine', 'Interton - VC 4000': 'vc4000', "Jump 'n Bump": 'jumpnbump',
    'Konami - Picno': 'picno', 'LeapFrog - LeapPad': 'leappad', 'LeapFrog - Leapster Learning Game System': 'leapster',
    'LeapFrog - My First LeapPad': 'myfirstleappad', 'LowRes NX': 'lowresnx', 'Lutro': 'lutro',
    'Luxor - ABC 800': 'abc800', 'MAME': 'mame', 'MAME 2000': 'mame2000', 'MAME 2003': 'mame2003',
    'MAME 2003 Midway': 'mame2003midway', 'MAME 2003-Plus': 'mame2003plus', 'MAME 2010': 'mame2010',
    'MAME 2015': 'mame2015', 'MAME 2016': 'mame2016', 'Magnavox - Odyssey': 'odyssey', 'McSoftServe': 'mcsoftserve',
    'Mega Duck': 'megaduck', 'MicroW8': 'microw8', 'Microsoft - MSX': 'msx1', 'Microsoft - MSX2': 'msx2',
    'Microsoft - Xbox': 'xbox', 'Microsoft - Xbox 360': 'xbox360', 'Microsoft - Xbox One': 'xboxone',
    'Microsoft - Xbox Series': 'xboxseries', 'Milton-Bradley - Omni': 'omni', 'Minecraft': 'craft',
    'Mobile - J2ME': 'j2me', 'Mobile - Palm OS': 'palm', 'Mobile - Pocket PC': 'pocketpc', 'Mobile - Symbian': 'symbian',
    'MojoZork': 'mojozork', 'MrBoom': 'mrboom', 'NEC - PC Engine SuperGrafx': 'supergrafx',
    'NEC - PC-8001 - PC-8801': 'pc88', 'NEC - PC-98': 'pc98', 'NEC - PC-FX': 'pcfx', 'Nichibutsu - My Vision': 'myvision',
    'Nintendo - Family BASIC': 'familybasic', 'Nintendo - Family Computer Network System': 'famicomnetwork',
    'Nintendo - Family Computer': 'famicom', 'Nintendo - GameCube': 'gamecube', 'Nintendo - Nintendo 3DS': '3ds',
    'Nintendo - New Nintendo 3DS': 'n3ds', 'Nintendo - Nintendo 64DD': 'n64dd', 'Nintendo - Nintendo DSi': 'dsi',
    'Nintendo - Satellaview': 'satellaview', 'Nintendo - Sufami Turbo': 'sufami', 'Nintendo - Switch': 'switch',
    'Nintendo - Wii': 'wii', 'Nintendo - Wii U': 'wiiu', 'Nintendo - amiibo': 'amiibo', 'Nintendo - e-Reader': 'ereader',
    'Nokia - N-Gage': 'ngage', 'Oberon - RISC': 'oberon', 'Ouya - Ouya': 'ouya', 'Palm Inc - PalmPilot': 'palmpilot',
    'Philips - P2000T': 'p2000t', 'Philips - Videopac+': 'videopacplus', 'PocketCDG': 'pocketcdg',
    'PuzzleScript': 'puzzlescript', 'Quake': 'tyrquake', 'Quake II': 'vitaquake2', 'Quake III': 'quake3',
    'RCA - Studio II': 'studio2', 'RPG Maker': 'easyrpg', 'Rick Dangerous': 'xrick', 'SAMMY - Atomiswave': 'atomiswave',
    'SEGA - NAOMI': 'naomi', 'SEGA - NAOMI 2': 'naomi2', 'SNK - Neo Geo CD': 'neogeocd', 'Sanyo - MBC-550': 'mbc550',
    'ScummVM': 'scummvm', 'Sega - Beena': 'beena', 'Sega - Dreamcast': 'dreamcast', 'Sega - PICO': 'pico',
    'Sega - Saturn': 'saturn', 'Sega - VMU': 'vmu', 'Seta - Aleck64': 'aleck64', 'Sharp - MZ-2200': 'mz2200',
    'Sharp - MZ-700': 'mz700', 'Sharp - X1': 'x1', 'Sharp - X68000': 'x68000', 'Sinclair - ZX 81': 'zx81',
    'Sony - PlayStation 2': 'ps2', 'Sony - PlayStation 3': 'ps3', 'Sony - PlayStation 4': 'ps4',
    'Sony - PlayStation 5': 'ps5', 'Sony - PlayStation Vita': 'psvita', 'Sony - PocketStation': 'pocketstation',
    'Spectravideo - SVI-318 - SVI-328': 'spectravideo', 'Star Trek Voyager - Elite Force': 'eliteforce',
    'Super Bros War': 'superbroswar', 'SyobonAction': 'syobonaction', 'TIC-80': 'tic-80',
    'Tangerine Computer Systems - Oric': 'oric', 'TeleNova - Compis': 'compis', 'Texas Instruments - TI-83': 'ti83',
    'Texas Instruments - TI-99-4A': 'ti99', 'The 3DO Company - 3DO': '3do', 'The Powder Toy': 'powdertoy',
    'Thomson - MOTO': 'thomson', 'Tiger - Game.com': 'gamecom', 'Tomb Raider': 'openlara', 'Toshiba - Pasopia': 'pasopia',
    'Toshiba - Visicom': 'visicom', 'Uzebox': 'uzebox', 'VM Labs - NUON': 'nuon', 'VTech - CreatiVision': 'crvision',
    'VTech - Mobigo': 'mobigo', 'VTech - V.Smile': 'vsmile', 'VaporSpec': 'vaporspec', 'Videoton - TV-Computer': 'tvc',
    'VirtualXT': 'virtualxt', 'WASM-4': 'wasm4', 'Watara - Supervision': 'supervision', 'Wolfenstein 3D': 'ecwolf',
    'Yamaha - Copera': 'copera', 'Zeebo - Zeebo': 'zeebo', 'iQue - iQue': 'ique',
}
for _name, _sid in EXTRA.items():
    RA.setdefault(_sid, _name)

SVG = 'http://www.w3.org/2000/svg'
KEEP = {'svg', 'g', 'path', 'polygon', 'rect', 'circle', 'ellipse', 'polyline', 'line'}
ATTR = {'d', 'points', 'x', 'y', 'width', 'height', 'rx', 'ry', 'cx', 'cy', 'r', 'x1', 'y1', 'x2', 'y2', 'transform',
        'fill-rule', 'clip-rule', 'opacity'}
ET.register_namespace('', SVG)


def clean(data):
    root = ET.fromstring(data)
    vb = root.get('viewBox')
    if not vb:
        w = float(re.sub('[a-z]', '', root.get('width', '64'))); h = float(re.sub('[a-z]', '', root.get('height', '64')))
        vb = '0 0 %g %g' % (w, h)

    def walk(el):
        out = ET.Element('{%s}%s' % (SVG, el.tag.split('}')[-1]))
        for k, v in el.attrib.items():
            if '}' not in k and k in ATTR: out.set(k, v)
        st = el.get('style', '')
        m = re.search(r'fill-rule:\s*(\w+)', st)
        if m: out.set('fill-rule', m.group(1))
        if re.search(r'fill:\s*none', st) or el.get('fill') == 'none': out.set('fill', 'none')
        for c in el:
            if c.tag.split('}')[-1] in KEEP: out.append(walk(c))
        return out
    new = walk(root)
    new.attrib.clear()
    new.set('viewBox', vb); new.set('fill', '#ffffff')
    return ET.tostring(new, encoding='unicode')


AGAIN = '--again' in sys.argv     # fetch them all anew; else only the ones not in ra/ yet
for sid, name in sorted(RA.items()):
    if not AGAIN and os.path.exists(os.path.join(HERE, 'ra', sid + '.svg')):
        continue
    url = BASE + urllib.parse.quote(name + '.svg')
    try:
        data = urllib.request.urlopen(url, timeout=30).read()
    except Exception as e:
        print('%s: %s' % (sid, e), file=sys.stderr); continue
    open(os.path.join(HERE, 'ra', sid + '.svg'), 'w').write(clean(data) + '\n')
    print(sid)
