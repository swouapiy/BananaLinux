// The collections (collections.h, Settings > Look & sound > Home row > Collections): their files on the card, the
// filters, and the home row with them: the automatic ones on and off, a list of yours and a filtered one, hidden ones,
// their games pointing at their own systems (started, starred and played as from there), one Collections tile (A on
// it, B back), and the collections at the row's end, before the Apps tile.
//   collections-test [dir]     (tests/run.sh runs it)
#include "library.h"
#include "collections.h"
#include "theme.h"
#include "../rnds/RndsRaster.h"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>

namespace banana { std::string themedIcon(const std::string&, const std::string& def) { return def; } }
namespace rnds { Bitmap romIcon(const std::string&) { return Bitmap(); } }
extern "C" int stbi_write_png(char const*, int, int, int, const void*, int) { return 0; }
namespace fs = std::filesystem;
namespace co = banana::collections;

static int fails = 0;
static void check(bool ok, const std::string& what)
{
	if (!ok) { fprintf(stderr, "FAIL %s\n", what.c_str()); fails++; }
}

static void writeFile(const std::string& path, const std::string& content)
{
	fs::create_directories(fs::path(path).parent_path());
	std::ofstream(path) << content;
}

// the row as the engine sees it: "favorites my:rpgs nds gba storeapps" (* a group's tile)
static std::string row(banana::Library& lib)
{
	std::string r;
	for (int i = 0; i < lib.systemCount(); i++) r += (r.empty() ? "" : " ") + lib.shelf(i).def.id + (lib.isGroupTile(i) ? "*" : "");
	return r;
}

static int place(banana::Library& lib, const std::string& id)
{
	for (int i = 0; i < lib.systemCount(); i++) if (lib.shelf(i).def.id == id) return i;
	return -1;
}

// a shelf's games' keys, in order: "gba/Golden Sun.gba nds/Peel.nds"
static std::string keys(banana::Library& lib, int shelf)
{
	std::string r;
	lib.openLibrary(shelf);
	for (int i = 0; i < lib.gameCount(); i++) r += (r.empty() ? "" : " ") + lib.gameKey(i);
	return r;
}

int main(int argc, char** argv)
{
	std::string root = std::string(argc > 1 ? argv[1] : "/tmp") + "/collections-test-" + std::to_string((long)getpid());
	std::string roms = root + "/roms", data = root + "/data";
	fs::create_directories(data);
	setenv("BANANA_RUN", (root + "/run").c_str(), 1);
	const std::string settings = data + "/settings.conf";

	// ---- the files and the filters, without the library ----
	{
		co::Collection c;
		c.slug = co::newSlug(data, "RPGs & more!");
		c.name = "RPGs & more!";
		c.games = { "gba/Golden Sun.gba", "snes/Chrono.sfc" };
		check(c.slug == "rpgs-more", "the slug for \"RPGs & more!\" is " + c.slug);
		check(co::save(data, c), "a list couldn't be saved");
		check(co::newSlug(data, "rpgs more") == "rpgs-more-2", "a second slug for the same name isn't rpgs-more-2: " + co::newSlug(data, "rpgs more"));
		check(co::nameTaken(data, "rpgs & MORE!") && !co::nameTaken(data, "rpgs & more!", "rpgs-more"), "nameTaken: case or except wrong");
		co::Collection f;
		f.slug = "two-player"; f.name = "Two player"; f.filter = true; f.shown = false;
		f.f.systems = { "gba", "nds" }; f.f.genres = { "Platform", "Puzzle" }; f.f.companies = { "Nintendo" };
		f.f.players = 2; f.f.decade = 1990; f.f.played = "never"; f.f.favorites = true;
		check(co::save(data, f), "a filter couldn't be saved");
		auto all = co::load(data);
		check(all.size() == 2 && all[0].slug == "rpgs-more" && all[1].slug == "two-player", "load: not the two collections, by name");
		if (all.size() == 2)
		{
			check(!all[0].filter && all[0].games == c.games && all[0].shown, "the list didn't come back as saved");
			const co::Filter& g = all[1].f;
			check(all[1].filter && !all[1].shown && g.systems == f.f.systems && g.genres == f.f.genres && g.companies == f.f.companies
				&& g.players == 2 && g.decade == 1990 && g.played == "never" && g.favorites, "the filter didn't come back as saved");
		}
		check(co::topPlayers("1-4") == 4 && co::topPlayers("2") == 2 && co::topPlayers("") == 0 && co::topPlayers("1 - 2 Players") == 2, "topPlayers");
		check(co::mainGenre("Platform / Run & Gun") == "Platform" && co::mainGenre("Role Playing Game") == "Role Playing Game", "mainGenre");
		co::GameFacts gf;
		gf.system = "gba"; gf.genre = "Platform / Run & Gun"; gf.developer = "Nintendo"; gf.players = "1-2"; gf.year = "1995"; gf.fav = true;
		check(co::fits(f.f, gf), "a game that fits every filter didn't fit");
		gf.plays = 1;
		check(!co::fits(f.f, gf), "Never played let a played game through");
		gf.plays = 0; gf.year = "2001";
		check(!co::fits(f.f, gf), "the 1990s let a 2001 game through");
		gf.year = "1995"; gf.players = "1";
		check(!co::fits(f.f, gf), "2 or more players let a one-player game through");
		check(co::fits(co::Filter(), gf), "an empty filter didn't let a game through");
		check(co::remove(data, "two-player") && co::remove(data, "rpgs-more") && co::load(data).empty(), "remove left a collection");
	}

	// ---- the home row ----
	writeFile(root + "/systems.conf",
		"[nds]\nname = Nintendo DS\nmaker = Nintendo\next = nds\n\n"
		"[gba]\nname = Game Boy Advance\nmaker = Nintendo\next = gba\n\n"
		"[snes]\nname = Super Nintendo\nmaker = Nintendo\next = sfc\n");
	writeFile(roms + "/nds/Peel.nds", "x");
	writeFile(roms + "/gba/Golden Sun.gba", "x");
	writeFile(roms + "/gba/Banana Kart.gba", "x");
	writeFile(roms + "/snes/Chrono.sfc", "x");
	writeFile(roms + "/gba/gamelist.xml",
		"<gameList>\n"
		"<game><path>./Golden Sun.gba</path><name>Golden Sun</name><genre>Role Playing Game</genre><players>1</players><releasedate>20010801T000000</releasedate><developer>Camelot</developer></game>\n"
		"<game><path>./Banana Kart.gba</path><name>Banana Kart</name><genre>Racing / Driving</genre><players>1-4</players><releasedate>19990101T000000</releasedate><developer>Nintendo</developer></game>\n"
		"</gameList>\n");
	writeFile(roms + "/snes/gamelist.xml",
		"<gameList><game><path>./Chrono.sfc</path><name>Chrono</name><genre>Role Playing Game</genre><players>1</players><releasedate>19950311T000000</releasedate></game></gameList>\n");
	{
		// none of yours, the defaults: Recently played and Favorites only, and empty: no collection on the row
		banana::Library lib(root + "/systems.conf", roms, data, root + "/assets");
		lib.scan();
		check(row(lib) == "nds gba snes storeapps", "the default row is \"" + row(lib) + "\"");
		// a favourite: Favorites first on the row
		lib.openLibrary(place(lib, "gba"));
		lib.toggleGameFav(0);
		lib.arrange();
		check(row(lib) == "favorites nds gba snes storeapps", "with a favourite the row is \"" + row(lib) + "\"");
	}
	{
		// your own: a list (Chrono and Peel) and a filter (Role Playing Game), and every automatic one on
		co::Collection l; l.slug = "mine"; l.name = "Mine"; l.games = { "snes/Chrono.sfc", "nds/Peel.nds", "gba/Gone.gba" };
		co::Collection f; f.slug = "rpgs"; f.name = "RPGs"; f.filter = true; f.f.genres = { "Role Playing Game" };
		co::save(data, l); co::save(data, f);
		writeFile(settings, "coll_all = on\ncoll_never = on\ncoll_multi = on\ncoll_most = on\ncoll_ach = on\n");
		banana::Library lib(root + "/systems.conf", roms, data, root + "/assets");
		lib.scan();
		// (Most played and Achievements: nothing played yet, no tile)
		check(row(lib) == "favorites auto-allgames auto-neverplayed auto-at2players my:mine my:rpgs nds gba snes storeapps",
			"with every collection the row is \"" + row(lib) + "\"");
		const int mine = place(lib, "my:mine"), rpgs = place(lib, "my:rpgs");
		check(mine >= 0 && keys(lib, mine) == "snes/Chrono.sfc nds/Peel.nds", "the list's games: " + (mine >= 0 ? keys(lib, mine) : "none"));
		check(rpgs >= 0 && keys(lib, rpgs) == "snes/Chrono.sfc gba/Golden Sun.gba", "the filter's games: " + (rpgs >= 0 ? keys(lib, rpgs) : "none"));
		check(keys(lib, place(lib, "auto-at2players")) == "gba/Banana Kart.gba", "Multiplayer isn't Banana Kart alone");
		check(lib.system(mine).name == "Mine" && lib.shelf(mine).list && !lib.shelf(rpgs).list, "the list's tile isn't named Mine, a list");
		// a game played from the list: its own system's, and its play shows in Most played and Recently played
		lib.openLibrary(mine);
		check(lib.systemOf(0).id == "snes", "the list's Chrono isn't the SNES's");
		lib.recordPlay(0, 600);
		lib.arrange();
		check(row(lib).find("recently-played") == 0 && row(lib).find("auto-mostplayed") != std::string::npos, "after a play, no Recently played or Most played: " + row(lib));
		check(keys(lib, place(lib, "auto-mostplayed")) == "snes/Chrono.sfc", "Most played isn't Chrono");
		check(keys(lib, place(lib, "auto-neverplayed")).find("Chrono") == std::string::npos, "Never played still has Chrono");

		// one Collections tile: all but Recently played and Favorites in it; A opens their row, B comes back to it
		writeFile(settings, "coll_all = on\ncoll_tile = on\n");
		lib.scan();
		check(row(lib) == "recently-played favorites collections* nds gba snes storeapps", "with one tile the row is \"" + row(lib) + "\"");
		const int tile = place(lib, "collections");
		check(tile >= 0 && lib.system(tile).name == "Collections", "the tile isn't named Collections");
		int at = lib.enterGroup(tile);
		check(lib.openGroup() == "collections" && row(lib) == "auto-allgames my:mine my:rpgs" && at == 0, "the tile's row is \"" + row(lib) + "\"");
		lib.openLibrary(place(lib, "my:rpgs"));
		check(lib.gameCount() == 2 && lib.systemOf(1).id == "gba", "a game in a collection inside the tile isn't its system's");
		at = lib.leaveGroup(place(lib, "my:rpgs"));
		check(lib.openGroup().empty() && at == tile, "B didn't come back to the Collections tile");
		check(lib.enterGroup(at) == 2, "the tile didn't open on RPGs, where it was left");
		lib.leaveGroup(-1);

		// at the end: after the systems, before the Apps tile; Recently played and Favorites still first. A hidden one: none
		writeFile(data + "/collections/rpgs.conf", "name = RPGs\nkind = filter\nshown = off\ngenres = Role Playing Game\n");
		writeFile(settings, "coll_all = on\ncoll_place = end\ncoll_favorites = off\n");
		lib.scan();
		check(row(lib) == "recently-played nds gba snes auto-allgames my:mine storeapps", "at the end the row is \"" + row(lib) + "\"");
		lib.openLibrary(place(lib, "my:mine"));
		check(lib.gameCount() == 2 && lib.systemOf(0).id == "snes" && lib.systemOf(1).id == "nds", "at the end, the list's games aren't their systems'");
		lib.openLibrary(place(lib, "auto-allgames"));
		check(lib.gameCount() == 4, "All games doesn't have the four games");
		// every collection can be off the row: Recently played and Favorites too, yours as well
		writeFile(data + "/collections/mine.conf", "name = Mine\nkind = list\nshown = off\n");
		writeFile(settings, "coll_recent = off\ncoll_favorites = off\n");
		lib.scan();
		check(row(lib) == "nds gba snes storeapps", "with every collection off the row it is \"" + row(lib) + "\"");
		writeFile(data + "/collections/mine.conf", "name = Mine\nkind = list\n");
		writeFile(settings, "coll_all = on\ncoll_place = end\ncoll_favorites = off\n");
		// an empty list of yours still has its tile (where the games you pick go); an empty filter hasn't
		writeFile(data + "/collections/mine.txt", "");
		writeFile(data + "/collections/rpgs.conf", "name = RPGs\nkind = filter\ngenres = Sports\n");
		lib.scan();
		check(row(lib).find("my:mine") != std::string::npos && row(lib).find("my:rpgs") == std::string::npos, "empty: the list's tile gone or the filter's there: " + row(lib));
	}
	fs::remove_all(root);
	if (!fails) fprintf(stderr, "collections-test: all passed\n");
	return fails ? 1 : 0;
}
