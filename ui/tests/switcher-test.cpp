// The game switcher's list (switcher.h): /data/banana/switcher read and written, a game played again moved to the top,
// bananad's switch-request read, and the line under a game ("Saved 5 min ago")
#include "switcher.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <unistd.h>
using namespace banana::switcher;
static int fails;
static void expect(bool ok, const char* what) { if (!ok) { fprintf(stderr, "FAIL %s\n", what); fails++; } }
static void put(const std::string& path, const char* text) { FILE* f = fopen(path.c_str(), "w"); fputs(text, f); fclose(f); }
int main()
{
	char dir[] = "/tmp/switcher-test-XXXXXX";
	if (!mkdtemp(dir)) { fprintf(stderr, "FAIL no temporary folder\n"); return 1; }
	const std::string d = dir, list = d + "/switcher";

	// no file yet (a new card): no games
	expect(read(list).empty(), "no list yet: no games");

	// a game played moves to the top, once; the list keeps KEPT games
	std::vector<Entry> l;
	touch(l, "/data/roms/nds/Peel Quest.nds", 100, true);
	touch(l, "/data/roms/gba/Starfall.gba", 200, false);
	touch(l, "/data/roms/nds/Peel Quest.nds", 300, false);
	expect(l.size() == 2, "a game played again is in the list once");
	expect(l[0].rom == "/data/roms/nds/Peel Quest.nds" && l[0].when == 300 && !l[0].saved, "...at the top, with its last play");
	for (int i = 0; i < 30; i++) touch(l, "/data/roms/nes/" + std::to_string(i) + ".nes", 400 + i, false);
	expect(l.size() == KEPT, "the list keeps KEPT games");
	expect(l[0].rom == "/data/roms/nes/29.nes", "...the newest first");

	// written and read back as it was; a name with spaces and a tab-free path survive
	std::vector<Entry> w = { { "/data/roms/snes/Moss Knight (USA).sfc", 1700000000, true }, { "/run/sd2/roms/gb/Block.gb", 1690000000, false } };
	expect(write(list, w), "the list is written");
	expect(access((list + ".new").c_str(), F_OK) != 0, "...with no .new left beside it");
	auto r = read(list);
	expect(r.size() == 2 && r[0].rom == w[0].rom && r[0].when == w[0].when && r[0].saved && r[1].rom == w[1].rom && !r[1].saved,
		"...and read back as it was");

	// a file written by hand or cut short: its broken lines left out, a game twice taken once
	put(list, "1700000000\t1\t/data/roms/nds/A.nds\nnot a line\n1690000000\t0\t/data/roms/nds/A.nds\n12\t0\n1600000000\t0\t/data/roms/gb/B.gb\r\n");
	r = read(list);
	expect(r.size() == 2 && r[0].rom == "/data/roms/nds/A.nds" && r[1].rom == "/data/roms/gb/B.gb", "broken lines and a second line for a game are left out");

	// drop: the game's line goes, the others stay in order
	expect(drop(r, "/data/roms/nds/A.nds") && r.size() == 1 && r[0].rom == "/data/roms/gb/B.gb", "a game taken out of the switcher");
	expect(!drop(r, "/data/roms/nds/A.nds"), "...and not twice");

	// bananad's word on a switch
	Request q;
	put(d + "/req", "rom=/data/roms/nds/Peel Quest.nds\nemulator=bananads\nsaved=1\n");
	expect(readRequest(d + "/req", q) && q.rom == "/data/roms/nds/Peel Quest.nds" && q.emulator == "bananads" && q.saved, "a switch-request is read");
	expect(q.shot.empty(), "...with no picture");
	put(d + "/req", "rom=/data/roms/gba/Orchard.gba\nemulator=retroarch\nsaved=1\nshot=/run/banana/switch-shot.ppm\n");
	expect(readRequest(d + "/req", q) && q.shot == "/run/banana/switch-shot.ppm", "...one with the game's picture");
	// a game's picture's name: plain, the same every time, another for another game
	const std::string n1 = shotName("/data/roms/nds/Peel Quest [!] (USA).nds");
	expect(n1.size() == 20 && n1.find_first_not_of("0123456789abcdef") == 16 && n1.substr(16) == ".ppm", ("a picture's name is 16 hex digits and .ppm: " + n1).c_str());
	expect(n1 == shotName("/data/roms/nds/Peel Quest [!] (USA).nds") && n1 != shotName("/data/roms/nds/Peel Quest.nds"), "...the same for a game, another for another");
	put(d + "/req", "rom=/data/roms/ports/Celeste.sh\nemulator=\nsaved=0\n");
	expect(readRequest(d + "/req", q) && q.emulator.empty() && !q.saved, "...one for a game with no resume state");
	put(d + "/req", "emulator=retroarch\n");
	expect(!readRequest(d + "/req", q), "...and one with no game isn't taken");
	expect(!readRequest(d + "/none", q), "...nor no file");

	// "... ago"
	setenv("TZ", "UTC0", 1);
	tzset();
	const long long now = 1765630800;	// 2025-12-13 13:00 UTC
	expect(agoLine(false, now - 20, now) == "Played just now", "under a minute: just now");
	expect(agoLine(true, now - 20, now) == "Saved just now", "...saved");
	expect(agoLine(false, now - 5 * 60, now) == "Played 5 min ago", "minutes");
	expect(agoLine(true, now - 90 * 60, now) == "Saved 1 hour ago", "an hour and a half: 1 hour");
	expect(agoLine(false, now - 5 * 3600, now) == "Played 5 hours ago", "hours");
	expect(agoLine(true, now - 30 * 3600, now) == "Saved yesterday", "yesterday by the calendar");
	expect(agoLine(false, now - 3 * 86400, now) == "Played 3 days ago", "days");
	expect(agoLine(true, now - 10 * 86400, now) == "Saved 2025-12-03", "more than a week: the date, in numbers");
	expect(agoLine(false, now - 400 * 86400, now) == "Played 2024-11-08", "another year");
	expect(agoLine(true, now + 30, now) == "Saved just now", "a clock set back: just now");
	expect(agoLine(false, 0, now).empty(), "no time: nothing");

	unlink(list.c_str());
	unlink((d + "/req").c_str());
	rmdir(dir);
	if (!fails) fprintf(stderr, "switcher-test: all passed\n");
	return fails ? 1 : 0;
}
