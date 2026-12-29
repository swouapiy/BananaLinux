#pragma once
// banana-ui: why a game ended at once, in a line for the "The game didn't start" notice, from what its launcher said
// (its stdout and stderr) and its exit code (128 + the signal for a killed one).
//   1. run-retroarch's own "run-retroarch: error: <why>"
//   2. the shell's word for an emulator that crashed (Segmentation fault, Bus error, Aborted...), whatever came before
//   3. the first line that is neither the launcher's own information nor noise every start can print (ALSA's
//      sequencer missing - there's no /dev/snd/seq - and JACK not running: the ALSA one was shown for a DraStic that
//      had crashed, the shell's "Segmentation fault" further down)
//   4. the first line that isn't noise
//   5. "It ended at once (status N)."
// Cut to 120 characters.
#include <string>

namespace banana
{
	inline std::string startWhy(const std::string& said, int code)
	{
		std::string why = "It ended at once (status " + std::to_string(code) + ").";
		std::string firstLine, diagLine, errLine, crashLine;
		auto isLauncherInfo = [](const std::string& s) {
			static const char* const prefixes[] = {
				"run-retroarch: core ", "run-retroarch: buttons: ", "run-retroarch: screen border ",
				"run-retroarch: picture size ", "run-retroarch: resuming ", "run-retroarch: state slot ",
				"run-retroarch: the ", "ra-coreopts: "
			};
			for (const char* p : prefixes)
				if (s.rfind(p, 0) == 0) return true;
			return false;
		};
		auto isNoise = [](const std::string& s) {
			return s.rfind("ALSA lib ", 0) == 0 || s.find("jack server is not running") != std::string::npos ||
				s.rfind("Cannot connect to server socket", 0) == 0 || s.rfind("Cannot connect to server request channel", 0) == 0;
		};
		auto isCrash = [](const std::string& s) {
			for (const char* w : { "Segmentation fault", "Bus error", "Illegal instruction", "Aborted", "Killed" })
				if (s.find(w) != std::string::npos) return true;
			return false;
		};
		for (size_t at = 0; at < said.size(); )
		{
			const size_t nl = said.find('\n', at);
			std::string ln = said.substr(at, nl == std::string::npos ? std::string::npos : nl - at);
			at = nl == std::string::npos ? said.size() : nl + 1;
			const size_t b = ln.find_first_not_of(" \t\r");
			if (b == std::string::npos) continue;
			std::string t = ln.substr(b, ln.find_last_not_of(" \t\r") - b + 1);
			if (firstLine.empty() && !isNoise(t)) firstLine = t;
			if (t.rfind("run-retroarch: error: ", 0) == 0 && t.size() > 22)
			{
				errLine = t.substr(22);
				break;
			}
			if (crashLine.empty() && isCrash(t)) crashLine = t;
			if (diagLine.empty() && !isLauncherInfo(t) && !isNoise(t)) diagLine = t;
		}
		if (!errLine.empty()) why = errLine;
		else if (!crashLine.empty()) why = crashLine;
		else if (!diagLine.empty()) why = diagLine;
		else if (!firstLine.empty()) why = firstLine;
		if (why.size() > 120) why = why.substr(0, 117) + "...";
		return why;
	}
}
