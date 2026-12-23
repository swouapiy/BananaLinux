#pragma once
// The menu music's songs (Settings > Look & sound > Sound > Menu music): the image's music folder
// (/usr/share/banana/music, BANANA_MUSIC_DIR in tests), its songs.tsv naming them, a line a song:
// "<file>\t<title>\t<artist>". A file songs.tsv doesn't name isn't offered.
// settings.conf menu_music: off, shuffle (every song, a random one after each) or one song's file (it loops).
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <string>
#include <sys/stat.h>
#include <vector>

namespace banana
{
	struct MenuSong { std::string file, title, artist; };

	inline std::string menuMusicDir()
	{
		const char* e = getenv("BANANA_MUSIC_DIR");
		return e && *e ? e : "/usr/share/banana/music";
	}

	inline std::vector<MenuSong> menuSongs(const std::string& dir = menuMusicDir())
	{
		std::vector<MenuSong> out;
		std::ifstream f(dir + "/songs.tsv");
		std::string ln;
		while (std::getline(f, ln))
		{
			if (ln.empty() || ln[0] == '#') continue;
			size_t a = ln.find('\t');
			if (a == std::string::npos) continue;
			size_t b = ln.find('\t', a + 1);
			MenuSong s{ ln.substr(0, a), ln.substr(a + 1, b == std::string::npos ? std::string::npos : b - a - 1),
				b == std::string::npos ? "" : ln.substr(b + 1) };
			struct stat st;
			if (s.file.empty() || s.file.find('/') != std::string::npos || stat((dir + "/" + s.file).c_str(), &st) != 0) continue;
			out.push_back(s);
		}
		return out;
	}

	// the music's gain under the menu's sounds for menu_music_volume (10..100, in %; 50 as before the setting)
	inline float menuMusicGain(const std::string& v)
	{
		int p = atoi(v.c_str());
		if (p <= 0) p = 50;
		return std::min(100, std::max(10, p)) / 100.0f;
	}
	// the files the Sound plays for menu_music's value (none: off)
	inline std::vector<std::string> menuMusicFiles(const std::string& value, const std::string& dir = menuMusicDir())
	{
		std::vector<std::string> out;
		if (value.empty() || value == "off") return out;
		for (auto& s : menuSongs(dir))
			if (value == "shuffle" || value == s.file) out.push_back(dir + "/" + s.file);
		return out;
	}
}
