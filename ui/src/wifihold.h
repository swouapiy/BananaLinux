#pragma once
// Wi-Fi's power saving off while files move (#535: the RTL8821CS's light power save took transfers down to 100-150 kB/s
// on 5 GHz): usr/libexec/banana/wifi-busy, held for this process while one of these lives, given back as it goes (power
// saving comes back 5 s after the last hold lets go). Bshare's transfers, banana-sync's runs, banana-fetch's jobs and
// banana-scrape's scrapes hold it, each under its own name. BANANA_WIFI_BUSY points the tests at another tool; without
// the tool (a host build) it does nothing.
#include <cstdlib>
#include <fcntl.h>
#include <string>
#include <sys/wait.h>
#include <unistd.h>

namespace banana
{
	struct WifiHold
	{
		std::string who;
		explicit WifiHold(std::string w) : who(std::move(w)) { run("hold"); }
		~WifiHold() { run("release"); }
		WifiHold(const WifiHold&) = delete;
		WifiHold& operator=(const WifiHold&) = delete;
		void run(const char* what)
		{
			const char* t = getenv("BANANA_WIFI_BUSY");
			std::string tool = t && *t ? t : "/usr/libexec/banana/wifi-busy";
			if (access(tool.c_str(), X_OK) != 0) return;
			std::string pid = std::to_string(getpid());
			pid_t p = fork();
			if (p == 0)
			{
				int nul = open("/dev/null", O_RDWR);
				if (nul >= 0) { dup2(nul, 0); dup2(nul, 1); dup2(nul, 2); }
				execl(tool.c_str(), tool.c_str(), what, who.c_str(), pid.c_str(), (char*)nullptr);
				_exit(127);
			}
			if (p > 0) waitpid(p, nullptr, 0);
		}
	};
}
