#pragma once
// The game switcher (Settings > System > Game switcher): the last games played, newest first, each to go back to where it
// was left. F held alone for a second in a game (bananad) saves the game's resume state and closes it, and the menu opens
// the switcher instead of the game's list; F in the menu opens it too. Its list is /data/banana/switcher, a game a line:
// "<unix time>\t<saved>\t<ROM path>", saved 1 when the game was left through the switcher with a resume state written
// (its row says "Saved ... ago"), 0 for a game quit some other way ("Played ... ago"). A game played again moves to the
// top. bananad's word on a switch is /run/banana/switch-request ("rom=", "emulator=", "saved=" lines), and
// /run/banana/switching is there while the game it closes is still saving.
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <string>
#include <vector>

namespace banana::switcher
{
	struct Entry { std::string rom; long long when = 0; bool saved = false; };
	struct Request { std::string rom, emulator; bool saved = false; };

	constexpr size_t KEPT = 20;	// the most the file keeps (the setting shows 5, 10 or 20 of them)

	inline std::vector<Entry> read(const std::string& path)
	{
		std::vector<Entry> out;
		FILE* f = fopen(path.c_str(), "r");
		if (!f) return out;
		char ln[4200];
		while (fgets(ln, sizeof ln, f))
		{
			std::string l = ln;
			while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
			size_t a = l.find('\t'), b = a == std::string::npos ? a : l.find('\t', a + 1);
			if (b == std::string::npos || b + 1 >= l.size()) continue;	// (a line cut short, or written by hand wrongly)
			Entry e;
			e.when = atoll(l.substr(0, a).c_str());
			e.saved = l.substr(a + 1, b - a - 1) == "1";
			e.rom = l.substr(b + 1);
			bool dup = false;
			for (auto& o : out) dup |= o.rom == e.rom;
			if (!dup && out.size() < KEPT) out.push_back(e);
		}
		fclose(f);
		return out;
	}

	// written beside and renamed over (a power cut mid-write leaves the old list, never half of one)
	inline bool write(const std::string& path, const std::vector<Entry>& list)
	{
		const std::string tmp = path + ".new";
		FILE* f = fopen(tmp.c_str(), "w");
		if (!f) return false;
		for (auto& e : list) fprintf(f, "%lld\t%d\t%s\n", e.when, e.saved ? 1 : 0, e.rom.c_str());
		bool ok = fflush(f) == 0 && !ferror(f);
		ok = fclose(f) == 0 && ok;
		if (!ok || rename(tmp.c_str(), path.c_str()) != 0) { remove(tmp.c_str()); return false; }
		return true;
	}

	// a game that ended: first in the list, its older line gone, the list kept to KEPT games
	inline void touch(std::vector<Entry>& list, const std::string& rom, long long when, bool saved)
	{
		for (size_t i = 0; i < list.size(); i++)
			if (list[i].rom == rom) { list.erase(list.begin() + i); break; }
		list.insert(list.begin(), Entry{ rom, when, saved });
		if (list.size() > KEPT) list.resize(KEPT);
	}

	inline bool drop(std::vector<Entry>& list, const std::string& rom)
	{
		for (size_t i = 0; i < list.size(); i++)
			if (list[i].rom == rom) { list.erase(list.begin() + i); return true; }
		return false;
	}

	inline bool readRequest(const std::string& path, Request& r)
	{
		r = Request();
		FILE* f = fopen(path.c_str(), "r");
		if (!f) return false;
		char ln[4200];
		while (fgets(ln, sizeof ln, f))
		{
			std::string l = ln;
			while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
			if (l.compare(0, 4, "rom=") == 0) r.rom = l.substr(4);
			else if (l.compare(0, 9, "emulator=") == 0) r.emulator = l.substr(9);
			else if (l.compare(0, 6, "saved=") == 0) r.saved = l.substr(6) == "1";
		}
		fclose(f);
		return !r.rom.empty();
	}

	// how long ago, for a row: "just now", "5 min ago", "2 hours ago", "yesterday", "3 days ago", else the date ("Dec 9");
	// the caller puts "Saved " or "Played " before it
	inline std::string ago(long long when, long long now)
	{
		long long d = now - when;
		if (when <= 0) return "";
		if (d < 60) return "just now";
		if (d < 3600) return std::to_string(d / 60) + " min ago";
		if (d < 2 * 3600) return "1 hour ago";
		if (d < 24 * 3600) return std::to_string(d / 3600) + " hours ago";
		// days by the calendar, not by 24-hour stretches: a game played at 23:00 was yesterday at 08:00
		time_t a = (time_t)when, b = (time_t)now;
		tm ta, tb;
		localtime_r(&a, &ta);
		localtime_r(&b, &tb);
		ta.tm_hour = tb.tm_hour = 12; ta.tm_min = tb.tm_min = 0; ta.tm_sec = tb.tm_sec = 0;
		long long days = (long long)((mktime(&tb) - mktime(&ta)) / 86400 + 0.5);
		if (days <= 1) return "yesterday";
		if (days < 7) return std::to_string(days) + " days ago";
		static const char* const MON[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
		std::string s = std::string(MON[ta.tm_mon]) + " " + std::to_string(ta.tm_mday);
		if (ta.tm_year != tb.tm_year) s += ", " + std::to_string(1900 + ta.tm_year);
		return s;
	}
}
