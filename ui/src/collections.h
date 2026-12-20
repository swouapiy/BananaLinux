#pragma once
// banana-ui: collections (Settings > Look & sound > Home row > Collections), as Knulli has them: the automatic ones
// (Recently played, Favorites, All games, Never played, Most played, Multiplayer, Achievements: settings.conf's
// coll_<id> = on | off) and your own, each a tile on the home row (or all of them in one Collections tile:
// coll_tile = on), at its start or its end (coll_place = start | end). Your own, kept on the card:
//   collections/<slug>.conf   name = <shown name>, kind = list | filter, shown = on | off, and a filtered one's filters
//                             (systems, genres, companies, players, decade, played, favorites; below)
//   collections/<slug>.txt    a list's games, "<system>/<rel>" a line (the favourites' keys, as Parental controls')
// A list holds the games you picked (Settings' picker, as Allowed games, or a game's own page); a filter holds every
// game that fits its filters now, new ones as they come.
#include <set>
#include <string>
#include <vector>

namespace banana
{
	namespace collections
	{
		// the automatic collections, in the row's order: their settings.conf key is "coll_" + id, their shelf's id
		// (and icon) "auto-" + icon
		struct Auto { const char* id; const char* name; const char* shelf; bool def; };
		const std::vector<Auto>& automatic();

		struct Filter
		{
			std::set<std::string> systems;		// system ids; none: every system
			std::set<std::string> genres;		// as the scrape wrote them (gamelist.xml's genre); none: any
			std::set<std::string> companies;	// developer or publisher; none: any
			int players = 0;					// at least that many players (gamelist.xml's "1-4": its top); 0: any
			int decade = 0;						// 1990: 1990 to 1999; 0: any
			std::string played = "any";			// any | never | played
			bool favorites = false;				// only the starred ones
			bool any() const;					// a filter that lets through only some games
		};

		struct Collection
		{
			std::string slug, name;
			bool filter = false;				// kind = filter
			bool shown = true;
			std::set<std::string> games;		// a list's
			Filter f;
		};

		std::string dir(const std::string& dataDir);
		// every collection on the card, by name (case aside)
		std::vector<Collection> load(const std::string& dataDir);
		bool load(const std::string& dataDir, const std::string& slug, Collection& c);
		// its .conf and (a list) its .txt, each written beside and renamed over
		bool save(const std::string& dataDir, const Collection& c);
		bool saveGames(const std::string& dataDir, const std::string& slug, const std::set<std::string>& games);
		bool remove(const std::string& dataDir, const std::string& slug);
		// a file name for a new collection's name: lower case letters, digits and dashes, one no other collection has
		std::string newSlug(const std::string& dataDir, const std::string& name);
		// a name another collection already has (case aside), but not except's own
		bool nameTaken(const std::string& dataDir, const std::string& name, const std::string& except = "");

		// what a game is, for the filters (the library's Game, without the library)
		struct GameFacts
		{
			std::string system, genre, developer, publisher, players, year;
			int plays = 0;
			bool fav = false;
		};
		bool fits(const Filter& f, const GameFacts& g);
		int topPlayers(const std::string& players);	// "1-4" -> 4, "2" -> 2, "" -> 0
		// a genre as the filter's choices show it: the scrape's "Platform / Run & Gun" is "Platform" (its first part)
		std::string mainGenre(const std::string& genre);
	}
}
