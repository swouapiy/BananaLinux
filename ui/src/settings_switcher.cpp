// banana-ui: the game switcher (Settings > System > Game switcher; switcher.h has the list and bananad's part). The last
// games played, newest first: on the bottom panel a row of their covers, the one picked large on the start plate, its
// name under it; on the top panel its cover, its system, when it was left and its play time.
//   games     LEFT and RIGHT (UP and DOWN too) pick, L and R the first and last; A starts it where it was left (its
//             resume state loaded once), X its options, Y takes it out of the switcher, B back into the game left
//             (opened from a game) or back to the menu
//   options   Resume (or Start), Start fresh (from the title screen), Remove from the switcher, Clear the switcher (A
//             twice); B back to the games
// The host (main.cpp) makes the games from banana/switcher and the library, and starts the one chosen.
#include "settings.h"
#include "settings_draw.h"
#include "switcher.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>

using rnds::Color;

namespace banana
{
	namespace
	{
		enum { OPT_RESUME, OPT_FRESH, OPT_REMOVE, OPT_CLEAR };

		// "6h 40m played", "38m played"; "" never played (whole lines, as switcher::agoLine's, for the translations)
		std::string playTime(long s)
		{
			if (s <= 0) return "";
			if (s < 60) return "Under a minute played";
			char b[64];
			int h = (int)(s / 3600), m = (int)(s % 3600 / 60);
			if (h) snprintf(b, sizeof b, "%dh %dm played", h, m); else snprintf(b, sizeof b, "%dm played", m);
			return b;
		}

		// the cards on the bottom panel: the picked one at the middle, two each side (CSS px of a 640x480 panel)
		constexpr float PICK_X = 222, PICK_Y = 84, PICK_W = 196, PICK_H = 200;
		constexpr float SIDE_W = 120, SIDE_H = 140, SIDE_Y = 114, GAP = 12;
		float sideX(int off)	// off: -2, -1, 1, 2
		{
			if (off < 0) return PICK_X - (GAP + SIDE_W) * -off;
			return PICK_X + PICK_W + GAP + (GAP + SIDE_W) * (off - 1);
		}
	}

	void Settings::openSwitcher(const std::vector<SwitchGame>& games, bool fromGame)
	{
		swGames = games;
		swFromGame = fromGame && !games.empty();
		swNow = swFromGame ? games[0].rom : "";
		// (from a game: the one before it, so F held then A goes back and forth between two games)
		swSel = swFromGame && games.size() > 1 ? 1 : 0;
		swOpt = -1;
		swArmed = false;
		switchResume = switchFresh = false;
		swTex.clear();
		mOpen = true;
		page = SWITCHER;
	}

	std::string Settings::switcherState() const
	{
		if (!mOpen || page != SWITCHER) return "closed";
		return std::to_string(swSel) + " " + std::to_string(swGames.size()) + " " + std::to_string(swOpt) + " " + (swFromGame ? "1" : "0");
	}

	std::vector<Settings::SwOpt> Settings::swOptions() const
	{
		std::vector<SwOpt> o;
		if (swGames.empty()) return o;
		const SwitchGame& g = swGames[swSel];
		if (g.resumable)
		{
			o.push_back({ OPT_RESUME, "Resume", g.saved ? "Where you left it." : "From its last resume state, or its title screen without one." });
			o.push_back({ OPT_FRESH, "Start fresh", "From the title screen. The spot it was left at is let go." });
		}
		else o.push_back({ OPT_RESUME, "Start", "From the title screen: this game can't be saved halfway." });
		o.push_back({ OPT_REMOVE, "Remove from the switcher", "The game and its saves stay on the card." });
		o.push_back({ OPT_CLEAR, swArmed ? "Press A again to clear" : "Clear the switcher",
			"Every game out of the list. The games and their saves stay on the card." });
		return o;
	}

	std::vector<Settings::Chip> Settings::swChips() const
	{
		if (swOpt >= 0) return { { Key::B, "B", "Back" }, { Key::A, "A", "Choose", true } };
		bool resumable = !swGames.empty() && swGames[swSel].resumable;
		return { { Key::B, "B", swNow.empty() ? "Close" : "Back to game" }, { Key::X, "X", "Options" }, { Key::Y, "Y", "Remove" },
			{ Key::A, "A", resumable ? "Resume" : "Start", true } };
	}

	Settings::Result Settings::swLaunch(int i, bool fresh)
	{
		if (i < 0 || i >= (int)swGames.size()) return NONE;
		const SwitchGame& g = swGames[i];
		launchPath = g.rom;
		switchResume = !fresh && g.resumable;
		switchFresh = fresh && g.resumable;
		// (open still, on the game picked, until the game has the panels: switcherStarting)
		swSel = i; swOpt = -1; swArmed = false;
		swStarting = true;
		return LAUNCH;
	}

	Settings::Result Settings::swRemove(int i)
	{
		if (i < 0 || i >= (int)swGames.size()) return NONE;
		if (switchDrop) switchDrop(swGames[i].rom);
		if (swGames[i].rom == swNow) swNow.clear();	// (B then closes: the game left isn't in the switcher any more)
		swGames.erase(swGames.begin() + i);
		swOpt = -1;
		swArmed = false;
		if (swGames.empty()) { mOpen = false; page = LIST; swTex.clear(); return CLOSED; }
		swSel = std::min(swSel, (int)swGames.size() - 1);
		return ACTED;
	}

	Settings::Result Settings::pressSwitcher(Key k)
	{
		if (swStarting) return NONE;	// (a game on its way)
		const int n = (int)swGames.size();
		if (k == Key::START || !n) { mOpen = false; page = LIST; swTex.clear(); return CLOSED; }
		if (swOpt >= 0)
		{
			auto o = swOptions();
			const int m = (int)o.size();
			if (k == Key::B) { swOpt = -1; swArmed = false; return MOVED; }
			if (k == Key::UP || k == Key::DOWN)
			{
				swOpt = (swOpt + (k == Key::UP ? m - 1 : 1)) % m;
				swArmed = false;
				return MOVED;
			}
			if (k != Key::A) return NONE;
			switch (o[std::min(swOpt, m - 1)].id)
			{
			case OPT_RESUME: return swLaunch(swSel, false);
			case OPT_FRESH: return swLaunch(swSel, true);
			case OPT_REMOVE: return swRemove(swSel);
			case OPT_CLEAR:
				if (!swArmed) { swArmed = true; return MOVED; }
				if (switchDrop) switchDrop("");
				swGames.clear();
				mOpen = false; page = LIST; swTex.clear();
				return CLOSED;
			}
			return NONE;
		}
		int to = swSel;
		switch (k)
		{
		case Key::LEFT: case Key::UP: to = std::max(0, swSel - 1); break;
		case Key::RIGHT: case Key::DOWN: to = std::min(n - 1, swSel + 1); break;
		case Key::L: to = 0; break;
		case Key::R: to = n - 1; break;
		case Key::A: return swLaunch(swSel, false);
		case Key::X: swOpt = 0; swArmed = false; return MOVED;
		case Key::Y: return swRemove(swSel);
		case Key::B:
			// back into the game left, where it was (its resume state, as A on it); from the menu, back to the menu
			for (int i = 0; i < n; i++) if (!swNow.empty() && swGames[i].rom == swNow) return swLaunch(i, false);
			mOpen = false; page = LIST; swTex.clear();
			return CLOSED;
		default: return NONE;
		}
		if (to == swSel) return NONE;
		swSel = to;
		return MOVED;
	}

	Settings::Result Settings::touchSwitcher(float cx, float cy)
	{
		if (swStarting) return NONE;
		(void)cy;
		if (downY >= 418 && downY <= 466)
		{
			Key k = chipAt(swChips(), downX);
			return k == Key::NONE ? NONE : pressSwitcher(k);
		}
		if (swOpt >= 0)
		{
			// a row: picked and chosen at once
			int r = (int)((downY - 80) / 66);
			if (downY < 80 || r < 0 || r >= (int)swOptions().size()) return NONE;
			if (r != swOpt) { swOpt = r; swArmed = false; }
			return pressSwitcher(Key::A);
		}
		// the picked card starts its game; another card is picked
		if (downX >= PICK_X && downX <= PICK_X + PICK_W && downY >= PICK_Y && downY <= PICK_Y + PICK_H) return pressSwitcher(Key::A);
		if (downY < SIDE_Y || downY > SIDE_Y + SIDE_H) return NONE;
		for (int off : { -2, -1, 1, 2 })
		{
			float x = sideX(off);
			int i = swSel + off;
			if (downX >= x && downX <= x + SIDE_W && i >= 0 && i < (int)swGames.size()) { swSel = i; return MOVED; }
		}
		return NONE;
	}

	rnds::TexPtr Settings::swArt(const std::string& path)
	{
		if (path.empty()) return nullptr;
		auto it = swTex.find(path);
		if (it != swTex.end()) return it->second;
		rnds::Bitmap b = rnds::decodeFile(path);
		rnds::TexPtr t = b.empty() ? nullptr : be->upload(b, true);
		swTex[path] = t;	// (none kept too: a cover that can't be read isn't read again each frame)
		return t;
	}

	// a game's cover fitted into the box, its shape kept; without one, the box with the system's name
	void Settings::swPicture(const SwitchGame& g, float x, float y, float w, float h, float alpha)
	{
		SPal p = pal(light);
		if (rnds::TexPtr t = swArt(g.art))
		{
			float k = std::min(w / t->w, h / t->h);
			float dw = t->w * k, dh = t->h * k;
			be->draw(t, std::round(X(x + (w - dw) / 2)), std::round(X(y + (h - dh) / 2)), std::round(X(dw)), std::round(X(dh)), Color(1, 1, 1, alpha));
			return;
		}
		// (no cover scraped: a dark card with a frame, its name a third of the way down, as a box would hold it)
		Color body = p.panelBody, frame = p.edge, ink = p.muted;
		body.a *= alpha; frame.a *= alpha; ink.a *= alpha;
		const float b = std::max(2.f, w / 60);
		be->fill(std::round(X(x)), std::round(X(y)), std::round(X(w)), std::round(X(h)), frame);
		be->fill(std::round(X(x + b)), std::round(X(y + b)), std::round(X(w - 2 * b)), std::round(X(h - 2 * b)), body);
		AsNamed an(*this);
		const float size = std::min(22.f, std::max(12.f, w / 9));
		wrapped(g.title, size, x + size * 0.6f, y + h / 3, w - size * 1.2f, 4, ink);
	}

	void Settings::renderSwitcher()
	{
		SPal p = pal(light);
		const long long nowT = (long long)time(nullptr);
		const int n = (int)swGames.size();
		if (!n) return;
		const SwitchGame& g = swGames[swSel];
		const bool isNow = !swNow.empty() && g.rom == swNow;
		auto when = [&](const SwitchGame& x) -> std::string
		{
			if (!swNow.empty() && x.rom == swNow) return "Just left";
			return switcher::agoLine(x.saved, x.when, nowT);
		};

		// ---- top: the game picked, its cover and what it was ----
		beginScreen(0);
		box("screen", false, 0, 0, 640, 480);
		box("hero", false, 18, 20, 604, 436);
		swPicture(g, 46, 56, 220, 340, 1);
		text(g.system, true, 17, 296, 62, p.muted, true, 1.4f);
		{
			AsNamed an(*this);
			wrapped(g.title, 28, 296, 90, 300, 3, p.ink);
		}
		std::string w = when(g);
		if (!w.empty()) text(fit(w, true, 22, 300), true, 22, 296, 214, p.accent);
		std::string pt = playTime(g.seconds);
		if (!pt.empty()) text(fit(pt, false, 18, 300), false, 18, 296, 248, p.muted);
		const char* say = !g.resumable ? "This game can't be saved halfway: it starts from its title screen."
			: isNow ? "B goes back into it, where you left it."
			: g.saved ? "A goes back to where you left it."
			: "A starts it from its last resume state, or from its title screen without one.";
		wrapped(say, 18, 296, 300, 300, 4, p.muted);
		be->endScreen();

		// ---- bottom: the games, or the picked one's options ----
		beginScreen(1);
		box("screen", false, 0, 0, 640, 480);
		if (swOpt >= 0)
		{
			auto o = swOptions();
			for (int r = 0; r < (int)o.size(); r++)
			{
				bool on = r == swOpt;
				float y = 80 + r * 66;
				box(on ? "pick" : "slot", on, 18, y, 604, 58);
				Color c = on ? p.onPick : p.ink;
				text(fit(o[r].label, true, 19, 560), true, 19, 36, y + 8, c);
				text(fit(o[r].sub, false, 15, 560), false, 15, 36, y + 33, on ? p.onPickAccent : p.muted);
			}
		}
		else
		{
			for (int off : { -2, -1, 1, 2 })
			{
				int i = swSel + off;
				if (i < 0 || i >= n) continue;
				float x = sideX(off);
				box("slot", false, x, SIDE_Y, SIDE_W, SIDE_H);
				swPicture(swGames[i], x + 10, SIDE_Y + 12, SIDE_W - 20, SIDE_H - 24, std::abs(off) == 2 ? 0.45f : 1);
				if (!swNow.empty() && swGames[i].rom == swNow)
				{
					float tw = text("Now", true, 15, 0, 0, p.accent, true, 1.4f, true);
					text("Now", true, 15, x + (SIDE_W - tw) / 2, SIDE_Y + SIDE_H + 8, p.accent, true, 1.4f);
				}
			}
			box("pick", true, PICK_X, PICK_Y, PICK_W, PICK_H);
			swPicture(g, PICK_X + 14, PICK_Y + 12, PICK_W - 28, PICK_H - 52, 1);
			const char* plate = swStarting ? "Starting..." : !g.resumable ? "Start" : isNow ? "Now" : "Resume";
			float pw = text(plate, true, 17, 0, 0, p.onPick, true, 2, true);
			text(plate, true, 17, PICK_X + (PICK_W - pw) / 2, PICK_Y + PICK_H - 32, p.onPick, true, 2);
			{
				AsNamed an(*this);
				float tw = std::min(600.f, text(g.title, true, 22, 0, 0, p.ink, false, 0, true));
				textFit(g.title, true, 22, 320 - tw / 2, 300, tw, p.ink, true);
			}
			// (the system alone: when it was played is on the top panel, a line of its own a translation finds)
			float sw = std::min(600.f, text(g.system, false, 17, 0, 0, p.muted, false, 0, true));
			textFit(g.system, false, 17, 320 - sw / 2, 334, sw, p.muted, false);
			// where the picked one is in the list: a bar with its part lit
			float bx = 40, bw = 560, seg = bw / n;
			be->fill(std::round(X(bx)), std::round(X(378)), std::round(X(bw)), std::round(X(6)), p.line);
			be->fill(std::round(X(bx + seg * swSel)), std::round(X(378)), std::round(X(std::max(6.f, seg))), std::round(X(6)), p.accent);
		}
		box("bubble", false, 18, 14, 604, 54);
		{
			AsNamed an(*this, swOpt >= 0);
			text(swOpt >= 0 ? fit(g.title, true, 22, 440) : std::string("Game switcher"), true, 22, 38, 28, p.ink);
		}
		std::string count = std::to_string(swSel + 1) + " / " + std::to_string(n);
		float cw = text(count, true, 17, 0, 0, p.muted, false, 0, true);
		text(count, true, 17, 602 - cw, 31, p.muted);
		drawChips(swChips());
		be->endScreen();
	}
}
