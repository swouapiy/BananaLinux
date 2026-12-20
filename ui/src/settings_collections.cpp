// banana-ui: Settings > Look & sound > Home row > Collections' own pages (collections.h): My collections (a row each,
// a page each: shown or hidden, its games or its filters, Rename, Delete), the new collection's name, and the pickers
// (settings_parental.cpp's, as Allowed games) for a list's games and a filter's systems, genres and companies
#include "settings.h"
#include "collections.h"
#include "recorder.h"

#include <algorithm>
#include <cctype>

namespace banana
{
	// the dynamic rows' keys: "coll_open.<slug>" (My collections' row, A opens its page), "coll.<slug>.<field>" (a
	// choice saved in its .conf), "coll_pick.<slug>", "coll_sys.<slug>", "coll_genre.<slug>", "coll_comp.<slug>" (the
	// pickers), "coll_rename.<slug>", "coll_delete.<slug>"; "coll_none" (no collection yet). The page's rows have a dot
	// in their key, the Collections page's own none
	static bool dynamicRow(const std::string& key)
	{
		return key == "coll_none" || (key.compare(0, 4, "coll") == 0 && key.find('.') != std::string::npos);
	}
	static std::string slugOf(const std::string& key)
	{
		size_t a = key.find('.');
		if (a == std::string::npos) return "";
		size_t b = key.find('.', a + 1);
		return key.substr(a + 1, b == std::string::npos ? std::string::npos : b - a - 1);
	}

	static std::string trim(const std::string& s)
	{
		size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
		return a == std::string::npos ? "" : s.substr(a, b - a + 1);
	}
	static std::string lower(std::string s)
	{
		for (auto& c : s) c = (char)std::tolower((unsigned char)c);
		return s;
	}

	// My collections' pages: (the row's key, the page's section), for settings.cpp's subpages (B on a page: its row)
	std::vector<std::pair<std::string, std::string>>& collPages()
	{
		static std::vector<std::pair<std::string, std::string>> v;
		return v;
	}

	static const std::vector<std::string> PLAYERS_NAMES = { "Any number", "2 or more", "3 or more", "4 or more" }, PLAYERS_VALUES = { "0", "2", "3", "4" };
	static const std::vector<std::string> DECADE_NAMES = { "Any year", "1970s", "1980s", "1990s", "2000s", "2010s", "2020s" },
		DECADE_VALUES = { "0", "1970", "1980", "1990", "2000", "2010", "2020" };

	void Settings::addCollectionRows(const std::string& focus)
	{
		items.erase(std::remove_if(items.begin(), items.end(), [](const Item& it) { return dynamicRow(it.key); }), items.end());
		auto& dyn = collPages();
		dyn.clear();
		std::vector<collections::Collection> all = collections::load(data);
		auto row = [&](const std::string& section, const std::string& label, const std::string& help, const std::string& key, Item::Kind kind,
			const std::vector<std::string>& names = {}, const std::vector<std::string>& values = {}, const std::vector<std::string>& hints = {})
		{
			Item it;
			it.section = section; it.icon = "picture"; it.label = label; it.help = help; it.key = key; it.kind = kind;
			it.names = names; it.values = values; it.hints = hints;
			if (kind == Item::CHOICE) it.file = collections::dir(data) + "/" + slugOf(key) + ".conf";
			items.push_back(it);
			if (kind == Item::CHOICE) load(items.back());
		};
		const char* MY = "My collections";
		if (all.empty())
			row(MY, "No collections yet", "Make one on the Collections page: New collection to pick its games, New filtered collection for every game that fits.", "coll_none", Item::INFO);
		for (auto& c : all)
			row(MY, c.name, c.filter ? "Every game that fits its filters. A opens it: shown or hidden, its filters, its name."
				: "The games you picked. A opens it: shown or hidden, its games, its name.", "coll_open." + c.slug, Item::PAGE);
		for (auto& c : all)
		{
			const std::string S = c.name, k = c.slug;
			dyn.push_back({ "coll_open." + k, S });
			row(S, "Home row", "Whether it has a tile on the home row (or in the Collections tile). Hidden keeps it, its games too.",
				"coll." + k + ".shown", Item::CHOICE, { "On the home row", "Off the home row" }, { "on", "off" },
				{ "On the home row, with the other collections.", "Not on the home row. It stays here, to show again." });
			if (!c.filter)
				row(S, "Games", "The games in it. A opens the list: a system at a time, A on a game adds it or takes it out, X a whole system. "
					"A game's own page (X on it in the library) has a Collections row too.", "coll_pick." + k, Item::PAGE);
			else
			{
				row(S, "Systems", "Only these systems' games. None picked: every system.", "coll_sys." + k, Item::PAGE);
				row(S, "Genres", "Only games of these genres, as Fetch artworks got them. None picked: any genre.", "coll_genre." + k, Item::PAGE);
				row(S, "Developers & publishers", "Only games these companies made or published. None picked: any.", "coll_comp." + k, Item::PAGE);
				row(S, "Players", "Only games for at least that many players, as Fetch artworks got them.", "coll." + k + ".players", Item::CHOICE,
					PLAYERS_NAMES, PLAYERS_VALUES);
				row(S, "Years", "Only games from that decade.", "coll." + k + ".decade", Item::CHOICE, DECADE_NAMES, DECADE_VALUES);
				row(S, "Played", "Every game, only the ones never played yet, or only the ones played.", "coll." + k + ".played", Item::CHOICE,
					{ "Played or not", "Never played", "Played" }, { "any", "never", "played" });
				row(S, "Favorites", "Every game that fits, or only your favorites among them.", "coll." + k + ".favorites", Item::CHOICE,
					{ "All games", "Only favorites" }, { "any", "only" });
			}
			row(S, "Rename", "A types its new name.", "coll_rename." + k, Item::PAGE);
			row(S, "Delete collection", c.filter ? "Takes this collection away. No game is touched. A asks first; A again deletes."
				: "Takes this collection away: its list of games, never the games themselves. A asks first; A again deletes.", "coll_delete." + k, Item::ACTION);
		}
		groups.clear();
		for (auto& it : items) if (std::find(groups.begin(), groups.end(), it.section) == groups.end()) groups.push_back(it.section);
		if (sel >= (int)items.size()) sel = 0;
		if (!focus.empty()) openCollection(focus);
	}

	void Settings::openCollection(const std::string& slug)
	{
		for (size_t i = 0; i < items.size(); i++)
			if (items[i].key == "coll_open." + slug)
			{
				returnTo[items[i].key] = { (int)i, std::max(groupStart(groupOf((int)i)), (int)i - ROWS + 1) };
				openSection(items[i].label);
				return;
			}
	}

	std::string Settings::collValue(const std::string& key) const
	{
		collections::Collection c;
		if (!collections::load(data, slugOf(key), c)) return "";
		std::string field = key.compare(0, 5, "coll.") == 0 ? key.substr(key.rfind('.') + 1) : "";
		auto count = [](size_t n, const char* one, const char* many) { return std::to_string(n) + " " + (n == 1 ? one : many); };
		if (field == "shown") return c.shown ? "on" : "off";
		if (field == "players") return std::to_string(c.f.players);
		if (field == "decade") return std::to_string(c.f.decade);
		if (field == "played") return c.f.played;
		if (field == "favorites") return c.f.favorites ? "only" : "any";
		if (key.compare(0, 10, "coll_open.") == 0) return !c.shown ? "Off the row" : c.filter ? "Filtered" : count(c.games.size(), "game", "games");
		if (key.compare(0, 10, "coll_pick.") == 0) return count(c.games.size(), "game", "games");
		if (key.compare(0, 9, "coll_sys.") == 0) return c.f.systems.empty() ? "Every system" : count(c.f.systems.size(), "system", "systems");
		if (key.compare(0, 11, "coll_genre.") == 0) return c.f.genres.empty() ? "Any genre" : count(c.f.genres.size(), "genre", "genres");
		if (key.compare(0, 10, "coll_comp.") == 0) return c.f.companies.empty() ? "Any" : count(c.f.companies.size(), "company", "companies");
		if (key.compare(0, 12, "coll_rename.") == 0) return c.name;
		return "";
	}

	void Settings::collSet(const std::string& key, const std::string& value)
	{
		collections::Collection c;
		if (!collections::load(data, slugOf(key), c)) return;
		std::string field = key.substr(key.rfind('.') + 1);
		if (field == "shown") c.shown = value != "off";
		else if (field == "players") c.f.players = atoi(value.c_str());
		else if (field == "decade") c.f.decade = atoi(value.c_str());
		else if (field == "played") c.f.played = value;
		else if (field == "favorites") c.f.favorites = value == "only";
		if (!collections::save(data, c)) toast("The collection couldn't be saved", "Is the card full or read-only?", 0xff5a4f, 2, 5000);
	}

	Settings::Result Settings::collAction(const std::string& key)
	{
		if (key == "coll_new_list" || key == "coll_new_filter")
		{
			collNewFilter = key == "coll_new_filter";
			collFromGame = false;
			startEntry(ENTRY_COLL_NEW, collNewFilter ? "New filtered collection" : "New collection", "Its name", LIST, "");
			return MOVED;
		}
		const std::string slug = slugOf(key);
		if (key.compare(0, 12, "coll_rename.") == 0)
		{
			collections::Collection c;
			if (!collections::load(data, slug, c)) return MOVED;
			pickColl = slug;
			startEntry(ENTRY_COLL_RENAME, "Rename collection", c.name, LIST, c.name);
			return MOVED;
		}
		if (key.compare(0, 10, "coll_pick.") == 0) { openCollPicker(PICK_COLL_GAMES, slug); return MOVED; }
		if (key.compare(0, 9, "coll_sys.") == 0) { openCollPicker(PICK_COLL_SYSTEMS, slug); return MOVED; }
		if (key.compare(0, 11, "coll_genre.") == 0) { openCollPicker(PICK_COLL_GENRES, slug); return MOVED; }
		if (key.compare(0, 10, "coll_comp.") == 0) { openCollPicker(PICK_COLL_COMPANIES, slug); return MOVED; }
		return NONE;
	}

	// the keyboard's START on a new collection's name (or a renamed one's): one no other collection or Settings page has
	Settings::Result Settings::collEntry(bool rename)
	{
		std::string name = trim(pw);
		if (name.empty()) { message = "Type a name first."; return MOVED; }
		if (name.find('|') != std::string::npos) { message = "A name can't have a | in it."; return MOVED; }
		bool page = false;
		for (auto& it : items) if (it.section == name && !(rename && it.key.find("." + pickColl) != std::string::npos)) page = true;
		if (collections::nameTaken(data, name, rename ? pickColl : "") || page) { message = "Another collection or page has that name."; return MOVED; }
		collections::Collection c;
		if (rename)
		{
			if (!collections::load(data, pickColl, c)) { page = false; return MOVED; }
			c.name = name;
		}
		else
		{
			c.slug = collections::newSlug(data, name);
			c.name = name;
			c.filter = collNewFilter;
			if (collFromGame && !gameKey.empty()) c.games.insert(gameKey);
		}
		pw.clear();
		message.clear();
		if (!collections::save(data, c)) { toast("The collection couldn't be saved", "Is the card full or read-only?", 0xff5a4f, 2, 5000); this->page = entryBack; return MOVED; }
		recordEvent("settings", "collection %s: %s", rename ? "renamed" : "made", c.name.c_str());
		if (!rename && collFromGame)
		{
			// made from a game's page: the game in it, back on that page
			collFromGame = false;
			addCollectionRows();
			pgCollValue = gameCollValue();
			this->page = GAME;
			toast("Added to " + c.name, "", 0x6ad07a, 1, 2500);
			return COLLECTIONS;
		}
		this->page = LIST;
		addCollectionRows(c.slug);
		// a new list: its games picked straight away, as Allowed games' (B there: its page)
		if (!rename && !c.filter) openCollPicker(PICK_COLL_GAMES, c.slug);
		return COLLECTIONS;
	}

	std::string Settings::gameCollValue() const
	{
		int in = 0, lists = 0;
		for (auto& c : collections::load(data))
			if (!c.filter) { lists++; in += c.games.count(gameKey) > 0; }
		if (!lists) return "Make a collection";
		return in == 0 ? "In none" : in == 1 ? "In 1 collection" : "In " + std::to_string(in) + " collections";
	}

	void Settings::openCollPicker(PickFor what, const std::string& slug)
	{
		pickFor = what;
		pickColl = slug;
		pickBack = what == PICK_GAME_COLLS ? GAME : LIST;
		kidGames.clear(); kidSys.clear();
		collections::Collection c;
		if (what != PICK_GAME_COLLS && !collections::load(data, slug, c)) return;
		std::vector<parental::GameRef> games = allGames ? allGames() : std::vector<parental::GameRef>();
		if (what == PICK_COLL_GAMES)
		{
			// systems, then their games, as Allowed games
			for (auto& g : games)
			{
				kidGames.push_back({ g.system, g.key, g.title, c.games.count(g.key) > 0 });
				if (std::find(kidSys.begin(), kidSys.end(), g.system) == kidSys.end()) kidSys.push_back(g.system);
			}
			kidLevel = 0;
		}
		else
		{
			// one list: its entries (sys = the list's title, key = what is kept, title = what is shown), by name
			std::string head;
			std::vector<KidGame> v;
			auto add = [&](const std::string& key, const std::string& title, bool on)
			{
				for (auto& e : v) if (e.key == key) return;
				v.push_back({ head, key, title, on });
			};
			if (what == PICK_COLL_SYSTEMS)
			{
				head = "Systems";
				for (auto& g : games) add(g.sysId, g.system, c.f.systems.count(g.sysId) > 0);
				for (auto& s : c.f.systems) add(s, s, true);	// (one picked whose games are gone: still there to take off)
			}
			else if (what == PICK_COLL_GENRES)
			{
				head = "Genres";
				for (auto& g : games) { std::string m = collections::mainGenre(g.genre); if (!m.empty()) add(m, m, c.f.genres.count(m) > 0); }
				for (auto& s : c.f.genres) add(s, s, true);
			}
			else if (what == PICK_COLL_COMPANIES)
			{
				head = "Developers & publishers";
				for (auto& g : games)
					for (const std::string* who : { &g.developer, &g.publisher })
					{
						std::string t = trim(*who);
						if (!t.empty()) add(t, t, c.f.companies.count(t) > 0);
					}
				for (auto& s : c.f.companies) add(s, s, true);
			}
			else
			{
				head = "Collections";
				for (auto& l : collections::load(data))
					if (!l.filter) add(l.slug, l.name, l.games.count(gameKey) > 0);
			}
			if (what != PICK_COLL_SYSTEMS && what != PICK_GAME_COLLS)
				std::sort(v.begin(), v.end(), [](const KidGame& a, const KidGame& b) { return lower(a.title) < lower(b.title); });
			kidGames = v;
			kidSys = { head };
			kidLevel = 1;
		}
		kidSysSel = 0; kidRow = 0; kidSysRow = 0; kidTop = 0;
		kidDirty = false;
		page = KIDGAMES;
	}

	// the picker's B (or START): what changed kept. A list's games that aren't on the card now (the second card out, a
	// game deleted) stay in it, as Allowed games keeps them
	Settings::Result Settings::collPickerLeave()
	{
		bool was = kidDirty;
		kidDirty = false;
		if (!was) { page = pickBack; return MOVED; }
		bool ok = true;
		if (pickFor == PICK_GAME_COLLS)
		{
			for (auto& e : kidGames)
			{
				collections::Collection c;
				if (!collections::load(data, e.key, c) || c.games.count(gameKey) == (size_t)(e.on ? 1 : 0)) continue;
				if (e.on) c.games.insert(gameKey); else c.games.erase(gameKey);
				ok = collections::saveGames(data, c.slug, c.games) && ok;
			}
			pgCollValue = gameCollValue();
		}
		else
		{
			collections::Collection c;
			if (collections::load(data, pickColl, c))
			{
				std::set<std::string> on;
				for (auto& e : kidGames) if (e.on) on.insert(e.key);
				if (pickFor == PICK_COLL_GAMES)
				{
					for (auto& e : kidGames) { if (e.on) c.games.insert(e.key); else c.games.erase(e.key); }
					ok = collections::saveGames(data, c.slug, c.games);
				}
				else
				{
					(pickFor == PICK_COLL_SYSTEMS ? c.f.systems : pickFor == PICK_COLL_GENRES ? c.f.genres : c.f.companies) = on;
					ok = collections::save(data, c);
				}
			}
		}
		if (!ok) toast("The collection couldn't be saved", "Is the card full or read-only?", 0xff5a4f, 2, 5000);
		page = pickBack;
		return COLLECTIONS;	// (the home row read again, with what it holds now)
	}

	// the game page's Collections row: the lists the game is in, or (none yet) a new one's name, the game in it
	Settings::Result Settings::gameCollections()
	{
		bool any = false;
		for (auto& c : collections::load(data)) any = any || !c.filter;
		if (any) { openCollPicker(PICK_GAME_COLLS, ""); return MOVED; }
		collNewFilter = false;
		collFromGame = true;
		startEntry(ENTRY_COLL_NEW, "New collection", "Its name: this game goes in it", GAME, "");
		return MOVED;
	}
}
