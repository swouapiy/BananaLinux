// banana-ui: Developer options > Button & motion test. Every button lights while it is held (its evdev code named on
// the top panel as it is pressed), a tap leaves a dot where it was, and the motion sensor (the ICM-42607-P's
// accelerometer and gyroscope, inv_icm42607: /sys/bus/iio) shows its readings, turned to the handheld's own axes by the
// driver's mount matrix, with a dot that rolls as the handheld tilts.
//   B held a second goes back (a press of B alone only lights it, as every other button)
#include "settings.h"
#include "settings_draw.h"
#include <linux/input.h>
#include <dirent.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>

using rnds::Color;

namespace banana
{
	namespace
	{
		// the buttons as the bottom panel shows them, four rows
		const char* const MT_BUTTONS[] = {
			"L2", "L", "R", "R2", "Select", "Start",
			"Up", "Down", "Left", "Right", "F", "Back",
			"Y", "X", "B", "A", "L3", "R3",
		};
		constexpr int MT_COUNT = sizeof MT_BUTTONS / sizeof MT_BUTTONS[0];
		constexpr double MT_HOLD_MS = 1000;	// B held this long: back to the list
		constexpr double MT_POLL_MS = 50;	// the sensor read 20 times a second

		std::string firstLine(const std::string& path)
		{
			std::ifstream f(path);
			std::string l;
			std::getline(f, l);
			return l;
		}

		// "a, b, c; d, e, f; g, h, i" (the driver's mount matrix), identity when there is none or it doesn't read
		void readMatrix(const std::string& path, float m[9])
		{
			for (int i = 0; i < 9; i++) m[i] = i % 4 == 0 ? 1 : 0;
			std::string l = firstLine(path);
			if (l.empty()) return;
			float v[9];
			if (sscanf(l.c_str(), "%f , %f , %f ; %f , %f , %f ; %f , %f , %f", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7], &v[8]) == 9)
				for (int i = 0; i < 9; i++) m[i] = v[i];
		}
	}

	// a button's name for this page: L2 and R2 come as L and R, Back, L3 and R3 as OTHER (their codes tell them apart)
	std::string Settings::motionButton(Key k, int code)
	{
		switch (code)
		{
		case BTN_TL2: return "L2";
		case BTN_TR2: return "R2";
		case BTN_THUMBL: return "L3";
		case BTN_THUMBR: return "R3";
		case BTN_Z: return "Back";
		case BTN_MODE: return "F";
		default: break;
		}
		switch (k)
		{
		case Key::UP: return "Up";
		case Key::DOWN: return "Down";
		case Key::LEFT: return "Left";
		case Key::RIGHT: return "Right";
		case Key::A: return "A";
		case Key::B: return "B";
		case Key::X: return "X";
		case Key::Y: return "Y";
		case Key::L: return "L";
		case Key::R: return "R";
		case Key::START: return "Start";
		case Key::SELECT: return "Select";
		case Key::MENU: return "F";
		default: return "";
		}
	}

	void Settings::openMotion()
	{
		page = MOTION;
		mtHeld.clear();
		mtLast.clear();
		mtTouch = false;
		mtBSince = -1;
		mtNext = 0;
		// the sensor's two devices (the accelerometer's and the gyroscope's): the ones with those channels
		mtAccel.clear(); mtGyro.clear();
		const char* root = getenv("BANANA_IIO");
		std::string dir = root && *root ? root : "/sys/bus/iio/devices";
		if (DIR* d = opendir(dir.c_str()))
		{
			while (dirent* e = readdir(d))
			{
				if (e->d_name[0] == '.') continue;
				std::string p = dir + "/" + e->d_name;
				if (mtAccel.empty() && !firstLine(p + "/in_accel_x_raw").empty()) mtAccel = p;
				if (mtGyro.empty() && !firstLine(p + "/in_anglvel_x_raw").empty()) mtGyro = p;
			}
			closedir(d);
		}
		mtSensor = firstLine((mtAccel.empty() ? mtGyro : mtAccel) + "/name");
		readMatrix(mtAccel + "/in_accel_mount_matrix", mtAccelM);
		readMatrix(mtGyro + "/in_anglvel_mount_matrix", mtGyroM);
		for (float& v : mtAcc) v = 0;
		for (float& v : mtRot) v = 0;
		mtRead = false;
		readMotion();
	}

	// one reading of both: raw times scale (m/s², rad/s), turned by the mount matrix to the handheld's axes
	void Settings::readMotion()
	{
		auto one = [](const std::string& dev, const char* kind, const float m[9], float out[3])
		{
			if (dev.empty()) return false;
			const char* ax[3] = { "x", "y", "z" };
			float raw[3];
			float scale = (float)atof(firstLine(dev + "/in_" + kind + "_scale").c_str());
			for (int i = 0; i < 3; i++)
			{
				std::string s = firstLine(dev + "/in_" + kind + "_" + ax[i] + "_raw");
				if (s.empty()) return false;
				raw[i] = (float)atof(s.c_str()) * scale;
			}
			for (int r = 0; r < 3; r++) out[r] = m[r * 3] * raw[0] + m[r * 3 + 1] * raw[1] + m[r * 3 + 2] * raw[2];
			return true;
		};
		bool a = one(mtAccel, "accel", mtAccelM, mtAcc);
		bool g = one(mtGyro, "anglvel", mtGyroM, mtRot);
		mtRead = a || g;
	}

	bool Settings::updateMotion(double t)
	{
		bool changed = false;
		if (mtBSince >= 0 && t - mtBSince >= MT_HOLD_MS)
		{
			mtBSince = -1;
			page = LIST;
			return true;
		}
		if (t >= mtNext)
		{
			mtNext = t + MT_POLL_MS;
			readMotion();
			changed = mtRead;
		}
		return changed;
	}

	Settings::Result Settings::pressMotion(Key k)
	{
		std::string n = motionButton(k, pressCode);
		if (n.empty()) return NONE;
		mtHeld[n] = pressCode;
		char b[64];
		snprintf(b, sizeof b, "%s (code %d)", n.c_str(), pressCode);
		mtLast = b;
		if (n == "B" && mtBSince < 0) mtBSince = now;
		return MOVED;
	}

	void Settings::release(int code)
	{
		if (!mOpen || page != MOTION) return;
		for (auto it = mtHeld.begin(); it != mtHeld.end();)
		{
			if (it->second == code)
			{
				if (it->first == "B") mtBSince = -1;
				it = mtHeld.erase(it);
			}
			else ++it;
		}
	}

	Settings::Result Settings::touchMotion(float cx, float cy)
	{
		mtTouch = true;
		mtTouchX = cx; mtTouchY = cy;
		return MOVED;
	}

	void Settings::renderMotion()
	{
		SPal p = pal(light);
		auto fmt = [](const char* label, const float v[3], float k, const char* unit)
		{
			char b[96];
			snprintf(b, sizeof b, "%s  %+7.2f  %+7.2f  %+7.2f %s", label, v[0] * k, v[1] * k, v[2] * k, unit);
			return std::string(b);
		};

		// ---- top: the sensor's readings, the level, the last button ----
		beginScreen(0);
		box("screen", false, 0, 0, 640, 480);
		box("hero", false, 18, 20, 604, 436);
		text("Button & motion test", true, 17, 50, 46, p.muted, true, 1.4f);
		if (!mtRead)
		{
			// (the RG DS Plus has none: Anbernic's own Plus firmware turns it off, and nothing answers where the RG DS
			// has it. Only the RG DS's device tree has the node)
			const char* tb = getenv("BANANA_BOARD");
			std::string board = tb ? tb : "";
			if (!tb) { std::ifstream bf("/etc/banana/board"); std::getline(bf, board); }
			if (board.compare(0, 9, "rgds-plus") == 0)
				wrapped("The RG DS Plus has no motion sensor: only the RG DS has one. The buttons can still be tested here.", 20, 50, 84, 540, 4, p.ink);
			else
				wrapped("No motion sensor found. The handheld's accelerometer and gyroscope need the kernel's inv_icm42607 driver.", 20, 50, 84, 540, 4, p.ink);
		}
		else
		{
			AsNamed an(*this);
			text(mtSensor.empty() ? std::string("Motion sensor") : mtSensor, true, 22, 50, 78, p.ink);
			text("X, Y, Z (the handheld's axes)", false, 16, 50, 110, p.muted);
			text(fmt("Accelerometer", mtAcc, 1, "m/s\xc2\xb2"), false, 18, 50, 138, p.ink);
			text(fmt("Gyroscope    ", mtRot, 57.29578f, "\xc2\xb0/s"), false, 18, 50, 166, p.ink);
			// the level: a dot that rolls downhill (gravity across the screen's plane), the rim at 1 g
			const float cx = 470, cy = 300, r = 96;
			box("slot", false, cx - r, cy - r, 2 * r, 2 * r);
			be->fill(std::round(X(cx - r)), std::round(X(cy)), std::round(X(2 * r)), std::round(X(1)), p.muted);
			be->fill(std::round(X(cx)), std::round(X(cy - r)), std::round(X(1)), std::round(X(2 * r)), p.muted);
			float dx = std::max(-1.f, std::min(1.f, -mtAcc[0] / 9.81f)), dy = std::max(-1.f, std::min(1.f, mtAcc[1] / 9.81f));
			be->fill(std::round(X(cx + dx * (r - 12) - 10)), std::round(X(cy + dy * (r - 12) - 10)), std::round(X(20)), std::round(X(20)), p.accent);
		}
		text("Last button", false, 16, 50, 232, p.muted);
		{
			AsNamed an(*this);
			text(mtLast.empty() ? std::string("-") : mtLast, true, 22, 50, 256, p.ink);
		}
		wrapped("Press any button: it lights below while it's held. Hold B for a second to leave.", 17, 50, 320, 300, 5, p.muted);
		be->endScreen();

		// ---- bottom: the buttons, lit while held; the last tap ----
		beginScreen(1);
		box("screen", false, 0, 0, 640, 480);
		for (int i = 0; i < MT_COUNT; i++)
		{
			const float w = 96, h = 64, gap = 6;
			float x = 18 + (i % 6) * (w + gap) + 2, y = 40 + (i / 6) * (h + gap * 3);
			bool on = mtHeld.count(MT_BUTTONS[i]) > 0;
			box(on ? "pick" : "slot", on, x, y, w, h);
			AsNamed an(*this);
			float tw = text(MT_BUTTONS[i], true, 22, 0, 0, p.ink, false, 0, true);
			text(MT_BUTTONS[i], true, 22, x + std::round((w - tw) / 2), y + 20, on ? p.onPick : p.ink);
		}
		text(mtTouch ? "Touched: the dot" : "Tap anywhere", false, 16, 24, 300, p.muted);
		if (mtTouch)
			be->fill(std::round(X(mtTouchX - 8)), std::round(X(mtTouchY - 8)), std::round(X(16)), std::round(X(16)), p.accent);
		be->endScreen();
	}

	std::string Settings::motionState() const
	{
		char b[160];
		std::string held;
		for (auto& h : mtHeld) held += (held.empty() ? "" : ",") + h.first;
		snprintf(b, sizeof b, "%s accel %.2f %.2f %.2f gyro %.2f %.2f %.2f held [%s] last %s", mtRead ? "sensor" : "none",
			mtAcc[0], mtAcc[1], mtAcc[2], mtRot[0], mtRot[1], mtRot[2], held.c_str(), mtLast.empty() ? "-" : mtLast.c_str());
		return b;
	}
}
