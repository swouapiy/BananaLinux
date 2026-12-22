// settings.conf made whole at the start (settings_defaults.cpp's normalizeSettings), on a made-up card in a temporary
// folder: Swap A/B and X/Y became two settings (#343), and a card from before keeps both its buttons as they were
#include "settings_defaults.h"
#include "settings_storage.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <string>
#include <unistd.h>
using namespace banana;
static int fails;
static void expect(const std::string& got, const std::string& want, const char* what)
{
	if (got != want) { fprintf(stderr, "FAIL %s: '%s', not '%s'\n", what, got.c_str(), want.c_str()); fails++; }
}
static void card(const std::string& dir, const std::string& text)
{
	std::ofstream(dir + "/settings.conf") << text;
}
static std::string value(const std::string& dir, const std::string& key)
{
	auto s = readSettings(dir);
	auto it = s.find(key);
	return it == s.end() ? "(none)" : it->second;
}
int main()
{
	char tmpl[] = "/tmp/settings-test.XXXXXX";
	if (!mkdtemp(tmpl)) { perror("mkdtemp"); return 1; }
	const std::string d = tmpl;

	// The Plus slot marker exists with or without a card; only a mount at the card path counts.
	const std::string mounts = d + "/mounts";
	{
		std::ofstream f(mounts);
		f << "rootfs / ext4 rw 0 0\n"
		  << "tmpfs /run tmpfs rw 0 0\n";
	}
	expect(banana::storage::mounted("/run/sd2", mounts) ? "yes" : "no", "no", "empty second-card slot is not mounted");
	expect(banana::storage::mounted("/run", mounts) ? "yes" : "no", "yes", "original /run filesystem is mounted");
	{
		std::ofstream f(mounts, std::ios::app);
		f << "/dev/mmcblk1p1 /run/sd2 vfat rw 0 0\n";
	}
	expect(banana::storage::mounted("/run/sd2", mounts) ? "yes" : "no", "yes", "inserted second card is mounted");
	unlink(mounts.c_str());
	// a card from before #343: one row swapped A/B and X/Y together; both stay swapped
	card(d, "nds_swap_ab = on\nra_swap_ab.snes = on\nra_swap_ab.gba = off\n");
	normalizeSettings(d);
	expect(value(d, "nds_swap_ab"), "on", "old card, DS: A/B still swapped");
	expect(value(d, "nds_swap_xy"), "on", "old card, DS: X/Y still swapped");
	expect(value(d, "ra_swap_ab.snes"), "on", "old card, SNES: A/B still swapped");
	expect(value(d, "ra_swap_xy.snes"), "on", "old card, SNES: X/Y still swapped");
	expect(value(d, "ra_swap_xy.gba"), "off", "old card, GBA off: X/Y off");
	expect(value(d, "ra_swap_xy.nes"), "(none)", "a system with no line gets none (the template's, else off)");

	// the request (#343): A/B swapped, X/Y as printed; the start leaves the choice alone
	card(d, "nds_swap_ab = on\nnds_swap_xy = off\nra_swap_ab.snes = on\nra_swap_xy.snes = off\n");
	normalizeSettings(d);
	expect(value(d, "nds_swap_xy"), "off", "DS: X/Y off kept with A/B on");
	expect(value(d, "ra_swap_xy.snes"), "off", "SNES: X/Y off kept with A/B on");
	// ...and a second start changes nothing
	expect(normalizeSettings(d) ? "written" : "same", "same", "a second start writes nothing");

	// X/Y alone
	card(d, "nds_swap_ab = off\nnds_swap_xy = on\n");
	normalizeSettings(d);
	expect(value(d, "nds_swap_ab"), "off", "DS: A/B off kept with X/Y on");
	expect(value(d, "nds_swap_xy"), "on", "DS: X/Y on kept");

	// a value the row doesn't have is put back to off
	card(d, "nds_swap_xy = bogus\nra_swap_xy.snes = bogus\n");
	normalizeSettings(d);
	expect(value(d, "nds_swap_xy"), "off", "DS: X/Y bogus put back");
	expect(value(d, "ra_swap_xy.snes"), "(none)", "SNES: X/Y bogus dropped (no line: off)");
	expect(settingValid("ra_swap_xy.snes", "on") ? "y" : "n", "y", "ra_swap_xy.<system> is a system's own key");

	// Shader's Display appropriate (#273): kept at the start, as the other looks are; a look it doesn't have is off
	card(d, "ra_shader = auto\n");
	normalizeSettings(d);
	expect(value(d, "ra_shader"), "auto", "Shader: Display appropriate kept");
	card(d, "ra_shader = bogus\n");
	normalizeSettings(d);
	expect(value(d, "ra_shader"), "off", "Shader: a look it doesn't have put back to off");

	// Reset options: System scope keeps emulator keys, Emulator scope restores the shipped emulator defaults and
	// clears per-system emulator overrides without losing system settings or installed Store emulators' files
	// (the companion and challenge keys are emulator settings too: Reset restores them to off)
	card(d, "nds_companion = test\nnds_challenge = bogus\ngba_challenge = on\n");
	normalizeSettings(d);
	expect(value(d, "nds_companion"), "test", "normalize keeps the companion's test value");
	expect(value(d, "nds_challenge"), "off", "normalize puts a bad challenge value back to off");
	expect(settingIsEmulator("nds_companion") ? "emu" : "system", "emu", "DS companion is an emulator setting");
	expect(settingIsEmulator("nds_challenge") ? "emu" : "system", "emu", "DS challenge mode is an emulator setting");
	expect(settingIsEmulator("gba_challenge") ? "emu" : "system", "emu", "GBA challenge mode is an emulator setting");
	card(d, "theme = light\nsounds = off\ncore.gba = mgba\nra_shader = crt\nra_btn_l2.snes = load\n"
		"ra_btn_r2.snes = load\nra_screen.psp = bottom\nretroarch_panel.psp = off\nretroarch_panel = off\n"
		"retroarch_panel_theme = dark\nbottom_idle_mode = off\nbottom_idle_seconds = 5\nbottom_dim_percent = 90\n"
		"boxart_top.psp = igdb\nboxart_bottom.psp = igdb\ncore.psp = ppsspp\ncore.dreamcast = flycast\n"
		"ra_shader.psp = crt\nnds_companion = on\nnds_challenge = on\ngba_challenge = on\n");
	expect(settingIsEmulator("retroarch_panel") ? "emu" : "system", "emu", "Second screen is an emulator setting");
	expect(settingIsEmulator("retroarch_panel_theme") ? "emu" : "system", "emu", "Second screen theme is an emulator setting");
	expect(settingIsEmulator("bottom_idle_mode") ? "emu" : "system", "emu", "Game panel idle is an emulator setting");
	expect(settingIsEmulator("boxart_top.psp") ? "emu" : "system", "system", "per-system box art is a system setting");
	resetSettings(d, ResetScope::Emulator);
	expect(value(d, "core.gba"), "gpsp", "emulator reset restores the shipped core.gba");
	expect(value(d, "ra_shader"), "off", "emulator reset restores ra_shader");
	expect(value(d, "ra_btn_r2.snes"), "ff", "emulator reset restores the template's R2 default");
	expect(value(d, "retroarch_panel"), "panel", "emulator reset restores retroarch_panel");
	expect(value(d, "retroarch_panel_theme"), "theme", "emulator reset restores retroarch_panel_theme");
	expect(value(d, "bottom_idle_mode"), "dim", "emulator reset restores bottom_idle_mode");
	expect(value(d, "bottom_idle_seconds"), "30", "emulator reset restores bottom_idle_seconds");
	expect(value(d, "bottom_dim_percent"), "25", "emulator reset restores bottom_dim_percent");
	expect(value(d, "ra_btn_l2.snes"), "(none)", "emulator reset clears a per-system button override");
	expect(value(d, "ra_screen.psp"), "(none)", "emulator reset clears the PSP screen override");
	expect(value(d, "retroarch_panel.psp"), "(none)", "emulator reset clears the PSP second-screen override");
	expect(value(d, "ra_shader.psp"), "(none)", "emulator reset clears the PSP shader override");
	expect(value(d, "core.psp"), "(none)", "emulator reset clears an unknown core override");
	expect(value(d, "core.dreamcast"), "(none)", "emulator reset clears an unknown Dreamcast core override");
	expect(value(d, "boxart_top.psp"), "igdb", "emulator reset keeps per-system box art");
	expect(value(d, "boxart_bottom.psp"), "igdb", "emulator reset keeps per-system Bottom box art");
	expect(value(d, "nds_companion"), "off", "emulator reset turns off the DS companion");
	expect(value(d, "nds_challenge"), "off", "emulator reset turns off the DS challenge mode");
	expect(value(d, "gba_challenge"), "off", "emulator reset turns off the GBA challenge mode");
	expect(value(d, "theme"), "light", "emulator reset keeps the menu theme");
	expect(value(d, "sounds"), "off", "emulator reset keeps menu sounds");
	card(d, "theme = light\nsounds = off\ncore.gba = mgba\nra_shader = crt\nra_btn_l2.snes = load\n"
		"ra_screen.psp = bottom\nretroarch_panel = off\nboxart_top.psp = igdb\n");
	resetSettings(d, ResetScope::System);
	expect(value(d, "theme"), "dark", "system reset restores theme");
	expect(value(d, "sounds"), "on", "system reset restores sounds");
	expect(value(d, "ra_shader"), "crt", "system reset keeps ra_shader");
	expect(value(d, "ra_btn_l2.snes"), "load", "system reset keeps a per-system button");
	expect(value(d, "ra_screen.psp"), "bottom", "system reset keeps the PSP screen");
	expect(value(d, "retroarch_panel"), "off", "system reset keeps retroarch_panel");
	expect(value(d, "boxart_top.psp"), "(none)", "system reset clears per-system box art back to auto");

	// a new card: both off
	unlink((d + "/settings.conf").c_str());
	normalizeSettings(d);
	expect(value(d, "nds_swap_ab"), "off", "new card: A/B off");
	expect(value(d, "nds_swap_xy"), "off", "new card: X/Y off");

	// a template key the schema doesn't know: once on the card, the card's value, however many starts (it was added
	// again at every start: 20 ff_button lines on a handheld), and a card's old copies cleaned up
	auto count = [&](const std::string& key)
	{
		std::ifstream f(d + "/settings.conf");
		std::string ln;
		int n = 0;
		while (std::getline(f, ln)) if (ln.rfind(key + " =", 0) == 0) n++;
		return std::to_string(n);
	};
	const std::string et = d + "/etc-settings.conf";
	std::ofstream(et) << "# the image's template\ntheme = light\nzz_new = a\n";
	setenv("BANANA_ETC_SETTINGS", et.c_str(), 1);
	card(d, "theme = dark\nzz_new = b\n");
	normalizeSettings(d);
	normalizeSettings(d);
	normalizeSettings(d);
	expect(count("zz_new"), "1", "an unknown template key: one line after three starts");
	expect(value(d, "zz_new"), "b", "an unknown template key: the card's value kept");
	card(d, "theme = dark\nzz_new = b\nzz_new = b\nzz_new = c\n");
	normalizeSettings(d);
	expect(count("zz_new"), "1", "an unknown template key's copies: one left");
	expect(value(d, "zz_new"), "c", "an unknown template key's copies: the last one's value");
	card(d, "theme = dark\n");
	normalizeSettings(d);
	normalizeSettings(d);
	expect(count("zz_new"), "1", "an unknown template key missing: added once");
	expect(value(d, "zz_new"), "a", "an unknown template key missing: the template's value");
	unsetenv("BANANA_ETC_SETTINGS");
	unlink(et.c_str());

	// Fast-forward button, Offline achievements and the GBA's Back button: the menu's choices survive a start
	card(d, "ff_button = toggle\nra_offline = off\nra_btn_back.gba = menu\n");
	normalizeSettings(d);
	expect(value(d, "ff_button"), "toggle", "ff_button toggle kept");
	expect(value(d, "ra_offline"), "off", "ra_offline off kept");
	expect(value(d, "ra_btn_back.gba"), "menu", "the GBA's Back button: Menu kept (it went back to Companion)");
	card(d, "ff_button = sideways\n");
	normalizeSettings(d);
	expect(value(d, "ff_button"), "hold", "ff_button nonsense: hold");

	unlink((d + "/settings.conf").c_str());
	rmdir(tmpl);
	if (!fails) fprintf(stderr, "settings-test: all passed\n");
	return fails ? 1 : 0;
}
