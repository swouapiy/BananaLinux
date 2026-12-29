// startwhy-test: the line "The game didn't start" shows for a game that ended at once (start_why.h).
//   make -C ui tests/startwhy-test && ui/tests/startwhy-test
#include "../src/start_why.h"
#include <cstdio>

static int failed = 0, passed = 0;
static void check(const std::string& got, const std::string& want, const char* what)
{
	if (got == want) { passed++; return; }
	failed++;
	fprintf(stderr, "FAIL %s: got \"%s\", want \"%s\"\n", what, got.c_str(), want.c_str());
}

int main()
{
	using banana::startWhy;
	// the DraStic crash seen on the handheld: ALSA's sequencer warning first, the shell's Segmentation fault after
	check(startWhy("ALSA lib seq_hw.c:466:(snd_seq_hw_open) open /dev/snd/seq failed: No such file or directory\n"
		"/usr/libexec/banana/run-drastic: line 80:  1234 Segmentation fault      ./drastic \"$ROM\"\n", 139),
		"/usr/libexec/banana/run-drastic: line 80:  1234 Segmentation fault      ./drastic \"$ROM\"", "a crash under ALSA's noise");
	// the crash line wins over an ordinary line before it
	check(startWhy("loading the game\nBus error (core dumped)\n", 135), "Bus error (core dumped)", "a crash after a line");
	// run-retroarch's own error comes first of all
	check(startWhy("run-retroarch: core snes9x\nrun-retroarch: error: the core snes9x isn't installed\nSegmentation fault\n", 1),
		"the core snes9x isn't installed", "run-retroarch's error");
	// the launcher's information skipped, the first real line kept
	check(startWhy("run-retroarch: core gambatte\nALSA lib pcm.c:2664: Unknown PCM default\nNo such ROM\n", 1),
		"No such ROM", "launcher info and noise skipped");
	// only noise: the status
	check(startWhy("ALSA lib seq_hw.c:466: open /dev/snd/seq failed\njack server is not running or cannot be started\n", 139),
		"It ended at once (status 139).", "only noise");
	// nothing said
	check(startWhy("", 1), "It ended at once (status 1).", "nothing said");
	// only launcher info: its first line, as before
	check(startWhy("run-retroarch: core gambatte\n", 1), "run-retroarch: core gambatte", "only launcher info");
	// cut to 120
	check(startWhy(std::string(200, 'x') + "\n", 1), std::string(117, 'x') + "...", "a long line cut");
	fprintf(stderr, "startwhy-test: %d passed, %d failed\n", passed, failed);
	return failed ? 1 : 0;
}
