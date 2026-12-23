#pragma once
// haptic.h: a short buzz of the handheld's vibration motor, as a phone's keyboard gives under a finger. The RG DS's
// motor is the joypad's (rocknix-singleadc-joypad: a PWM, the kernel's force feedback FF_RUMBLE on the pad's input
// device), so it is found as the input device that can rumble, opened read-write once, and one effect is kept on it:
// each buzz is that effect played again. No such device (the PC test, a board without one): nothing, no error.
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <string>
#include <sys/ioctl.h>
#include <unistd.h>

namespace banana::haptic
{
	struct Motor
	{
		int fd = -1, id = -1;
		bool looked = false;
		int played = 0;		// (tests: how many buzzes were asked for, with a motor or not)
		~Motor() { if (fd >= 0) ::close(fd); }
		void find()
		{
			looked = true;
			DIR* d = opendir("/dev/input");
			if (!d) return;
			while (dirent* e = readdir(d))
			{
				if (strncmp(e->d_name, "event", 5)) continue;
				int f = ::open((std::string("/dev/input/") + e->d_name).c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
				if (f < 0) continue;
				unsigned long ff[FF_MAX / (8 * sizeof(long)) + 1] = {};
				if (ioctl(f, EVIOCGBIT(EV_FF, sizeof ff), ff) >= 0 && (ff[FF_RUMBLE / (8 * sizeof(long))] >> (FF_RUMBLE % (8 * sizeof(long)))) & 1)
				{
					fd = f;
					break;
				}
				::close(f);
			}
			closedir(d);
		}
		// ms long, at strength (0..65535): the motor spins up in about 10 ms, so less than 20 is hardly felt
		void buzz(int ms = 25, int strength = 0xc000)
		{
			played++;
			if (!looked) find();
			if (fd < 0) return;
			ff_effect fx{};
			fx.type = FF_RUMBLE;
			fx.id = (short)id;	// (-1 the first time: the kernel gives it an id; then the same effect changed)
			fx.u.rumble.strong_magnitude = (unsigned short)strength;
			fx.replay.length = (unsigned short)ms;
			if (ioctl(fd, EVIOCSFF, &fx) < 0) { ::close(fd); fd = -1; return; }	// (the pad gone: looked for again never)
			id = fx.id;
			input_event ev{};
			ev.type = EV_FF;
			ev.code = (unsigned short)id;
			ev.value = 1;
			if (write(fd, &ev, sizeof ev) < 0) {}
		}
	};
	inline Motor& motor() { static Motor m; return m; }
	inline void tick() { motor().buzz(); }
}
