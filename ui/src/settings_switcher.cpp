// banana-ui: the game switcher (Settings > System > Game switcher; switcher.h has the list and bananad's part). The last
// games played, newest first, over the picture of where the newest was left (bananad's, both panels; a little dimmed):
// on the top panel a glass banner over its top third with the picked game's cover, system, name, when it was left and its
// play time; on the bottom panel a glass banner over its lower half with the games' covers in a row, the picked one in the
// middle (nothing left of the first), the next on its right and a piece of the one after when there is one.
//   games     LEFT and RIGHT (UP and DOWN too) pick, L and R the first and last; A starts it where it was left (its
//             resume state loaded once), X its options, Y takes it out of the switcher, B back to where you were: into the
//             game left (opened from a game, where it was) or to the menu (Onion OS's way)
//   options   Resume (or Start), Start fresh (from the title screen), Remove from the switcher, Clear the switcher (A
//             twice); B back to the games
// The host (main.cpp) makes the games from banana/switcher and the library, and starts the one chosen.
#include "settings.h"
#include "settings_draw.h"
#include "switcher.h"
#include "glass.h"
#include <algorithm>
#include <chrono>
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

		// the banners (CSS px of a 640x480 panel): the top one over the top third, the bottom one over the lower half
		constexpr float BAND_TOP_H = 160, BAND_BOT_Y = 240;
		// the covers on the bottom banner: square, the picked one in the middle, the others a step each way
		constexpr float TILE = 136, TILE_Y = 252, STEP = TILE + 18, MID_X = 320 - TILE / 2;
		const Color INK(1, 1, 1), SUB = Color::hex(0xe8e2d2), MUTED = Color::hex(0xd8d2c2);	// (on the banners' dark glass, in any theme)
	}

	void Settings::openSwitcher(const std::vector<SwitchGame>& games, bool fromGame)
	{
		swGames = games;
		swFromGame = fromGame && !games.empty();
		swNow = swFromGame ? games[0].rom : "";
		// (on the newest: the game left when opened from one, in the middle with the one before it on its right)
		swSel = 0;
		swOpt = -1;
		swArmed = false;
		swAt = (float)swSel;
		swBack = games.empty() ? std::string() : games[0].shot;
		swDrag = false;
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
		return { { Key::B, "B", "Back" }, { Key::X, "X", "Options" }, { Key::Y, "Y", "Remove" },
			{ Key::A, "A", resumable ? "Resume" : "Start", true } };
	}

	Settings::Result Settings::swLaunch(int i, bool fresh)
	{
		if (i < 0 || i >= (int)swGames.size()) return NONE;
		const SwitchGame& g = swGames[i];
		launchPath = g.rom;
		switchResume = !fresh && g.resumable;
		switchFresh = fresh && g.resumable;
		mOpen = false;
		page = LIST;
		swTex.clear();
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
		// the picked cover starts its game; another one is picked
		if (downY < TILE_Y || downY > TILE_Y + TILE + 24) return NONE;
		const float at = swAt >= 0 ? swAt : (float)swSel;
		for (int off = -3; off <= 3; off++)
		{
			int i = swSel + off;
			float x = MID_X + (i - at) * STEP;
			if (downX < x || downX > x + TILE || i < 0 || i >= (int)swGames.size()) continue;
			if (!off) return pressSwitcher(Key::A);
			swSel = i;
			return MOVED;
		}
		return NONE;
	}

	namespace { double swClock() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); } }

	// a finger on the bottom banner moving sideways, further than a tap wanders: the covers follow it (a cover a STEP),
	// the one in the middle picked as they go; past the ends, a little give
	bool Settings::swTouchMove(float cx, float cy)
	{
		(void)cy;
		const int n = (int)swGames.size();
		if (swOpt >= 0 || n < 2 || downY < BAND_BOT_Y || downY >= 418) return false;
		const double t = swClock();
		if (!swDrag)
		{
			float ax = std::fabs(cx - downX), ay = std::fabs(cy - downY);
			if (ax <= 16 || ax < ay) return false;
			swDrag = true;
			swDragFrom = swDragPos = swAt >= 0 ? swAt : (float)swSel;
			swDragVel = 0;
			swDragAt = t;
			downX = cx;	// (no jump by the distance it took to tell)
		}
		const float hi = (float)(n - 1);
		float at = swDragFrom - (cx - downX) / STEP;
		if (at < 0) at /= 3; else if (at > hi) at = hi + (at - hi) / 3;
		const double dt = std::max(1.0, t - swDragAt);
		swDragVel += ((at - swDragPos) * 1000.0f / (float)dt - swDragVel) * 0.5f;
		swDragVel = std::max(-12.0f, std::min(12.0f, swDragVel));	// (a jittery reading can't throw the shelf)
		swDragPos = at;
		swDragAt = t;
		swSel = std::max(0, std::min(n - 1, (int)std::lround(at)));
		return true;
	}

	// the finger let go of the shelf: it settles on a whole cover (a flick carries it on, a third of a second's worth)
	Settings::Result Settings::swEndDrag()
	{
		const int n = (int)swGames.size();
		float to = swDragPos;
		if (swClock() - swDragAt < 100) to += swDragVel * 0.3f;	// (a finger that stopped before letting go: no flick)
		swSel = std::max(0, std::min(n - 1, (int)std::lround(to)));
		swAt = swDragPos;	// (it eases on from where the finger left it)
		swDrag = false;
		return MOVED;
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

	// a picture filled to w x h device px (cut to its shape, centred): a cover on the shelf. A picture of both panels
	// (bananad's) gives its top one
	rnds::TexPtr Settings::swArtFill(const std::string& path, int w, int h)
	{
		if (path.empty() || w <= 0 || h <= 0) return nullptr;
		const std::string key = "fill:" + std::to_string(w) + "x" + std::to_string(h) + ":" + path;
		auto it = swTex.find(key);
		if (it != swTex.end()) return it->second;
		rnds::Bitmap b = rnds::decodeFile(path);
		if (!b.empty() && path.find("/switcher-shots/") != std::string::npos && b.h > b.w) b = rnds::crop(b, 0, 0, b.w, b.h / 2);
		b = rnds::cover(b, w, h);
		rnds::TexPtr t = b.empty() ? nullptr : be->upload(b, true);
		swTex[key] = t;
		return t;
	}

	// the picked game's picture as it was left, split into its panels and filled to them, sharp and (the banner's part)
	// blurred: made once the shelf stops on it (swTex keeps them as "back:<file>:<panel>" and ":band<panel>")
	void Settings::swBuildBack(const std::string& path)
	{
		const std::string mark = "back:" + path;
		if (swTex.count(mark)) return;
		swTex[mark] = nullptr;
		rnds::Bitmap b = path.empty() ? rnds::Bitmap() : rnds::decodeFile(path);
		if (b.empty()) return;
		const int sw = (int)std::lround(X(640)), sh = (int)std::lround(X(480));
		// (bananad's: the top panel over the bottom one, or one panel alone, shown on the top)
		const bool both = b.h > b.w;
		for (int k = 0; k < (both ? 2 : 1); k++)
		{
			rnds::Bitmap full = rnds::cover(both ? rnds::crop(b, 0, k ? b.h / 2 : 0, b.w, k ? b.h - b.h / 2 : b.h / 2) : b, sw, sh);
			if (full.empty()) continue;
			const int by = (int)std::lround(X(k ? BAND_BOT_Y : 0)), bh = (int)std::lround(X(k ? 480 - BAND_BOT_Y : BAND_TOP_H));
			rnds::Bitmap band = rnds::crop(full, 0, by, sw, bh);
			boxBlur(band, std::max(1, (int)std::lround(X(12))));
			swTex[mark + ":" + std::to_string(k)] = be->upload(full, false);
			swTex[mark + ":band" + std::to_string(k)] = be->upload(band, false);
		}
	}

	// a panel's background: the picture (the theme's screen without one), dimmed a little, and its glass banner
	void Settings::swBackdrop(int k)
	{
		const std::string& path = swBack;
		swBuildBack(path);
		auto get = [&](const std::string& key) { auto it = swTex.find(key); return it == swTex.end() ? nullptr : it->second; };
		rnds::TexPtr full = get("back:" + path + ":" + std::to_string(k)), band = get("back:" + path + ":band" + std::to_string(k));
		const float sw = std::round(X(640)), sh = std::round(X(480));
		if (full) be->draw(full, 0, 0, (float)full->w, (float)full->h, Color(1, 1, 1, 1));
		else box("screen", false, 0, 0, 640, 480);
		be->fill(0, 0, sw, sh, Color(0.04f, 0.04f, 0.055f, 0.3f));
		const float y = std::round(X(k ? BAND_BOT_Y : 0)), h = std::round(X(k ? 480 - BAND_BOT_Y : BAND_TOP_H));
		if (band) be->draw(band, 0, y, (float)band->w, (float)band->h, Color(1, 1, 1, 1));
		be->fill(0, y, sw, h, Color(23 / 255.f, 24 / 255.f, 29 / 255.f, band ? 0.6f : 0.82f));
		const float line = std::max(1.f, std::round(s));
		be->fill(0, k ? y : y + h - line, sw, line, Color(1, 1, 1, 0.22f));
	}

	// a game's cover, else its picture as it was left (bananad's, through the switcher), fitted into the box, its shape
	// kept; without either, the box with the game's name
	void Settings::swPicture(const SwitchGame& g, float x, float y, float w, float h, float alpha)
	{
		SPal p = pal(light);
		rnds::TexPtr t = swArt(g.art);
		if (!t) t = swArt(g.shot);
		if (t)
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
		const Color accent = Color::hex(rnds::accent.base);
		advance();	// (the shelf eased toward the picked game, or under the finger)
		// the picked game's picture behind both panels, once the shelf has stopped on it (one made per stop, not one for
		// every game slid past); the one before it let go
		if (!swDrag && (swAt < 0 || swAt == (float)swSel) && swBack != swGames[swSel].shot)
		{
			for (auto it = swTex.begin(); it != swTex.end();)
				it = it->first.compare(0, 5, "back:") == 0 ? swTex.erase(it) : std::next(it);
			swBack = swGames[swSel].shot;
		}

		// ---- top: the picked game on the banner ----
		beginScreen(0);
		swBackdrop(0);
		swPicture(g, 24, 18, 94, 124, 1);
		const char* tag = g.resumable ? "Resume" : "Start";
		const float tagW = text(tag, true, 16, 0, 0, p.onPick, true, 1.5f, true) + 28, tagX = 616 - tagW;
		box("pick", true, tagX, 63, tagW, 34);
		text(tag, true, 16, tagX + 14, 70, p.onPick, true, 1.5f);
		const float tx = 140, tw = tagX - 16 - tx;
		text(fit(g.system, true, 15, tw, true, 1.6f), true, 15, tx, 24, MUTED, true, 1.6f);
		{
			AsNamed an(*this);
			wrapped(g.title, 28, tx, 46, tw, 2, INK);
		}
		// when it was left, then its play time (each its own line for the translations)
		std::string w = !swNow.empty() && g.rom == swNow ? std::string("Just left") : switcher::agoLine(g.saved, g.when, nowT);
		std::string pt = playTime(g.seconds);
		float lx = tx;
		if (!w.empty())
		{
			std::string f = fit(w, false, 17, tw);
			text(f, false, 17, lx, 120, SUB);
			lx += text(f, false, 17, 0, 0, SUB, false, 0, true);
		}
		if (!pt.empty() && lx < tx + tw - 40)
		{
			if (!w.empty()) { AsNamed an(*this); text("  ·  ", false, 17, lx, 120, MUTED); lx += text("  ·  ", false, 17, 0, 0, MUTED, false, 0, true); }
			text(fit(pt, false, 17, tx + tw - lx), false, 17, lx, 120, SUB);
		}
		be->endScreen();

		// ---- bottom: the games on the banner, or the picked one's options ----
		beginScreen(1);
		swBackdrop(1);
		if (swOpt >= 0)
		{
			be->fill(0, 0, std::round(X(640)), std::round(X(480)), Color(0.04f, 0.04f, 0.055f, 0.55f));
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
			box("bubble", false, 18, 14, 604, 54);
			AsNamed an(*this);
			text(fit(g.title, true, 22, 560), true, 22, 38, 28, p.ink);
		}
		else
		{
			const int tile = (int)std::lround(X(TILE));
			const float at = swAt >= 0 ? swAt : (float)swSel;
			for (int i = std::max(0, (int)std::floor(at) - 3); i < n && i <= (int)std::ceil(at) + 3; i++)
			{
				const float x = std::round(MID_X + (i - at) * STEP);
				if (x <= -TILE || x >= 640) continue;
				const SwitchGame& e = swGames[i];
				const bool on = i == swSel;
				if (on)
				{
					// (the picked one: a frame in the accent, a little away from the cover)
					const float o = 7, t = 4;
					be->fill(std::round(X(x - o)), std::round(X(TILE_Y - o)), std::round(X(TILE + 2 * o)), std::round(X(t)), accent);
					be->fill(std::round(X(x - o)), std::round(X(TILE_Y + TILE + o - t)), std::round(X(TILE + 2 * o)), std::round(X(t)), accent);
					be->fill(std::round(X(x - o)), std::round(X(TILE_Y - o)), std::round(X(t)), std::round(X(TILE + 2 * o)), accent);
					be->fill(std::round(X(x + TILE + o - t)), std::round(X(TILE_Y - o)), std::round(X(t)), std::round(X(TILE + 2 * o)), accent);
				}
				rnds::TexPtr t = swArtFill(e.art, tile, tile);
				if (!t) t = swArtFill(e.shot, tile, tile);
				if (t) be->draw(t, std::round(X(x)), std::round(X(TILE_Y)), (float)t->w, (float)t->h, Color(1, 1, 1, 1));
				else swPicture(e, x, TILE_Y, TILE, TILE, 1);
				AsNamed an(*this);
				textFit(e.title, true, 15, x, TILE_Y + TILE + 6, TILE, on ? accent : SUB, on);
			}
		}
		drawChips(swChips());
		be->endScreen();
	}
}
