// banana-ui: collections' files on the card and their filters (collections.h)
#include "collections.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <dirent.h>
#include <fstream>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>

namespace banana
{
	namespace collections
	{
		const std::vector<Auto>& automatic()
		{
			static const std::vector<Auto> all = {
				{ "recent", "Recently played", "recently-played", true },
				{ "favorites", "Favorites", "favorites", true },
				{ "all", "All games", "auto-allgames", false },
				{ "never", "Never played", "auto-neverplayed", false },
				{ "most", "Most played", "auto-mostplayed", false },
				{ "multi", "Multiplayer", "auto-at2players", false },
				{ "ach", "Achievements", "auto-retroachievements", false },
			};
			return all;
		}

		bool Filter::any() const
		{
			return !systems.empty() || !genres.empty() || !companies.empty() || players > 0 || decade > 0 || played != "any" || favorites;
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

		// a set kept on one line, its items split by '|' (names have spaces and slashes, never a bar)
		static std::set<std::string> split(const std::string& v)
		{
			std::set<std::string> out;
			std::stringstream ss(v);
			for (std::string p; std::getline(ss, p, '|');) { p = trim(p); if (!p.empty()) out.insert(p); }
			return out;
		}

		static std::string join(const std::set<std::string>& s)
		{
			std::string out;
			for (auto& p : s) out += (out.empty() ? "" : "|") + p;
			return out;
		}

		static bool writeAtomic(const std::string& path, const std::string& body)
		{
			std::string tmp = path + ".new";
			FILE* f = fopen(tmp.c_str(), "w");
			if (!f) return false;
			bool ok = fwrite(body.data(), 1, body.size(), f) == body.size();
			ok = fflush(f) == 0 && fsync(fileno(f)) == 0 && ok;
			ok = fclose(f) == 0 && ok;
			if (!ok || rename(tmp.c_str(), path.c_str()) != 0) { unlink(tmp.c_str()); return false; }
			return true;
		}

		std::string dir(const std::string& dataDir) { return dataDir + "/collections"; }

		bool load(const std::string& dataDir, const std::string& slug, Collection& c)
		{
			std::ifstream f(dir(dataDir) + "/" + slug + ".conf");
			if (!f) return false;
			c = Collection();
			c.slug = slug;
			std::string ln;
			while (std::getline(f, ln))
			{
				size_t eq = ln.find('=');
				if (eq == std::string::npos || trim(ln)[0] == '#') continue;
				std::string k = trim(ln.substr(0, eq)), v = trim(ln.substr(eq + 1));
				if (k == "name") c.name = v;
				else if (k == "kind") c.filter = v == "filter";
				else if (k == "shown") c.shown = v != "off";
				else if (k == "systems") c.f.systems = split(v);
				else if (k == "genres") c.f.genres = split(v);
				else if (k == "companies") c.f.companies = split(v);
				else if (k == "players") c.f.players = atoi(v.c_str());
				else if (k == "decade") c.f.decade = atoi(v.c_str());
				else if (k == "played") c.f.played = v == "never" || v == "played" ? v : "any";
				else if (k == "favorites") c.f.favorites = v == "only";
			}
			if (c.name.empty()) c.name = slug;
			if (!c.filter)
			{
				std::ifstream g(dir(dataDir) + "/" + slug + ".txt");
				while (std::getline(g, ln)) { ln = trim(ln); if (!ln.empty() && ln[0] != '#') c.games.insert(ln); }
			}
			return true;
		}

		std::vector<Collection> load(const std::string& dataDir)
		{
			std::vector<Collection> out;
			DIR* d = opendir(dir(dataDir).c_str());
			if (!d) return out;
			while (dirent* e = readdir(d))
			{
				std::string n = e->d_name;
				if (n.size() <= 5 || n[0] == '.' || n.compare(n.size() - 5, 5, ".conf") != 0) continue;
				Collection c;
				if (load(dataDir, n.substr(0, n.size() - 5), c)) out.push_back(c);
			}
			closedir(d);
			std::sort(out.begin(), out.end(), [](const Collection& a, const Collection& b)
			{
				std::string la = lower(a.name), lb = lower(b.name);
				return la != lb ? la < lb : a.slug < b.slug;
			});
			return out;
		}

		bool save(const std::string& dataDir, const Collection& c)
		{
			mkdir(dir(dataDir).c_str(), 0755);
			std::string body = "# a collection of the home row (Settings > Look & sound > Home row > Collections)\n";
			body += "name = " + c.name + "\n";
			body += std::string("kind = ") + (c.filter ? "filter" : "list") + "\n";
			body += std::string("shown = ") + (c.shown ? "on" : "off") + "\n";
			if (c.filter)
			{
				body += "systems = " + join(c.f.systems) + "\n";
				body += "genres = " + join(c.f.genres) + "\n";
				body += "companies = " + join(c.f.companies) + "\n";
				body += "players = " + std::to_string(c.f.players) + "\n";
				body += "decade = " + std::to_string(c.f.decade) + "\n";
				body += "played = " + c.f.played + "\n";
				body += std::string("favorites = ") + (c.f.favorites ? "only" : "any") + "\n";
			}
			if (!writeAtomic(dir(dataDir) + "/" + c.slug + ".conf", body)) return false;
			return c.filter || saveGames(dataDir, c.slug, c.games);
		}

		bool saveGames(const std::string& dataDir, const std::string& slug, const std::set<std::string>& games)
		{
			mkdir(dir(dataDir).c_str(), 0755);
			std::string body;
			for (auto& g : games) body += g + "\n";
			return writeAtomic(dir(dataDir) + "/" + slug + ".txt", body);
		}

		bool remove(const std::string& dataDir, const std::string& slug)
		{
			std::string base = dir(dataDir) + "/" + slug;
			unlink((base + ".txt").c_str());
			return unlink((base + ".conf").c_str()) == 0;
		}

		std::string newSlug(const std::string& dataDir, const std::string& name)
		{
			std::string s;
			for (unsigned char c : name)
			{
				if (std::isalnum(c) && c < 0x80) s += (char)std::tolower(c);
				else if (!s.empty() && s.back() != '-') s += '-';
			}
			while (!s.empty() && s.back() == '-') s.pop_back();
			if (s.empty()) s = "collection";
			if (s.size() > 40) s.resize(40);
			std::string out = s;
			for (int n = 2; access((dir(dataDir) + "/" + out + ".conf").c_str(), F_OK) == 0; n++) out = s + "-" + std::to_string(n);
			return out;
		}

		bool nameTaken(const std::string& dataDir, const std::string& name, const std::string& except)
		{
			std::string l = lower(trim(name));
			for (auto& c : load(dataDir))
				if (c.slug != except && lower(c.name) == l) return true;
			return false;
		}

		int topPlayers(const std::string& players)
		{
			int top = 0, cur = 0;
			bool in = false;
			for (char c : players)
			{
				if (std::isdigit((unsigned char)c)) { cur = cur * 10 + (c - '0'); in = true; }
				else { if (in) top = std::max(top, cur); cur = 0; in = false; }
			}
			if (in) top = std::max(top, cur);
			return top;
		}

		std::string mainGenre(const std::string& genre)
		{
			std::string g = genre;
			for (const char* sep : { " / ", "/", ",", ";", " - " })
			{
				size_t at = g.find(sep);
				if (at != std::string::npos) g = g.substr(0, at);
			}
			return trim(g);
		}

		bool fits(const Filter& f, const GameFacts& g)
		{
			if (!f.systems.empty() && !f.systems.count(g.system)) return false;
			if (!f.genres.empty() && !f.genres.count(mainGenre(g.genre))) return false;
			if (!f.companies.empty() && !f.companies.count(trim(g.developer)) && !f.companies.count(trim(g.publisher))) return false;
			if (f.players > 0 && topPlayers(g.players) < f.players) return false;
			if (f.decade > 0)
			{
				int y = atoi(g.year.substr(0, 4).c_str());
				if (y < f.decade || y > f.decade + 9) return false;
			}
			if (f.played == "never" && g.plays > 0) return false;
			if (f.played == "played" && g.plays == 0) return false;
			if (f.favorites && !g.fav) return false;
			return true;
		}
	}
}
