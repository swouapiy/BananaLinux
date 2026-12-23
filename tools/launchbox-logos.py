#!/usr/bin/env python3
# The games' logos LaunchBox has, for the games libretro's thumbnails have no logo of (all of PSP's and arcade's, and
# the gaps of every other system's): a list made from the LaunchBox
# games database (https://gamesdb.launchbox-app.com/Metadata.zip), shipped as /usr/share/banana/launchbox-logos.tsv.
# banana-scrape matches a game's name against it and fetches that one logo from images.launchbox-app.com, so the
# handheld never downloads the database itself. Run again to refresh it:
#   curl -O https://gamesdb.launchbox-app.com/Metadata.zip && unzip Metadata.zip Metadata.xml
#   python3 tools/launchbox-logos.py Metadata.xml > system/rootfs/usr/share/banana/launchbox-logos.tsv
# A line: <platform> TAB <name> TAB <logo file>, a game's other names (GameAlternateName) as lines of their own.
import sys
import xml.etree.ElementTree as ET

# every platform banana-scrape asks it for (its LAUNCHBOX table): the systems libretro's thumbnails have no logos of
# (PSP, arcade), and every other system for the games whose logo libretro lacks
PLATFORMS = {"Sony PSP", "Sony PSP Minis", "Arcade", "SNK Neo Geo MVS", "SNK Neo Geo AES",
             "Nintendo Game Boy Advance", "Nintendo Game Boy Color", "Nintendo Game Boy", "Nintendo Entertainment System",
             "Super Nintendo Entertainment System", "Sega Genesis", "Commodore 64", "Sinclair ZX Spectrum",
             "Sony Playstation", "Nintendo 64", "Sega Dreamcast", "Nintendo 3DS", "MS-DOS", "Nintendo Famicom Disk System",
             "Sega Master System", "Sega Game Gear", "Sega SG-1000", "Sega CD", "Sega 32X", "Sega Saturn",
             "SNK Neo Geo Pocket", "SNK Neo Geo Pocket Color", "WonderSwan", "WonderSwan Color", "Atari Lynx",
             "Nintendo Virtual Boy", "Nintendo Pokemon Mini", "NEC TurboGrafx-16", "NEC TurboGrafx-CD", "Atari 2600",
             "Atari 7800", "ColecoVision", "Mattel Intellivision", "GCE Vectrex", "Magnavox Odyssey 2", "Amstrad CPC",
             "Amstrad GX4000", "Atari 800", "Atari XEGS", "Atari 5200", "Arduboy"}
# a logo's region, the best first (the names are English)
REGIONS = ["North America", "World", "United States", "", "Europe", "United Kingdom", "Australia", "Japan"]


def rank(region):
    return REGIONS.index(region) if region in REGIONS else len(REGIONS)


games = {}	# DatabaseID -> (platform, name)
alts = {}	# DatabaseID -> [names]
logos = {}	# DatabaseID -> (rank, file)
for _, e in ET.iterparse(sys.argv[1]):
    t = e.tag
    if t == "Game":
        p = e.findtext("Platform") or ""
        if p in PLATFORMS:
            games[e.findtext("DatabaseID")] = (p, (e.findtext("Name") or "").strip())
        e.clear()
    elif t == "GameAlternateName":
        alts.setdefault(e.findtext("DatabaseID"), []).append((e.findtext("AlternateName") or "").strip())
        e.clear()
    elif t == "GameImage":
        if e.findtext("Type") == "Clear Logo":
            i, r = e.findtext("DatabaseID"), rank(e.findtext("Region") or "")
            if i not in logos or r < logos[i][0]:
                logos[i] = (r, e.findtext("FileName"))
        e.clear()

clean = lambda s: s.replace("\t", " ").replace("\n", " ")
out = set()
for i, (p, name) in games.items():
    if i not in logos:
        continue
    f = logos[i][1]
    for n in [name] + alts.get(i, []):
        if n:
            out.add((p, clean(n), f))
for row in sorted(out):
    print("\t".join(row))
