#include "sound.h"
#include "../rnds/RndsUI.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <random>
#ifdef BANANA_ALSA
#include <alsa/asoundlib.h>
#include <sys/stat.h>
#endif
#ifdef BANANA_VORBIS
#include <vorbis/vorbisfile.h>
#endif

namespace banana
{
	// 16-bit PCM WAV only (what rnds/gen_sounds.py writes)
	static bool loadWav(const std::string& path, std::vector<int16_t>& pcm, int& rate, int& channels)
	{
		FILE* f = fopen(path.c_str(), "rb");
		if (!f) return false;
		std::vector<uint8_t> b;
		uint8_t buf[4096];
		size_t n;
		while ((n = fread(buf, 1, sizeof buf, f)) > 0) b.insert(b.end(), buf, buf + n);
		fclose(f);
		if (b.size() < 44 || memcmp(b.data(), "RIFF", 4) || memcmp(b.data() + 8, "WAVE", 4)) return false;
		size_t at = 12;
		int bits = 0;
		while (at + 8 <= b.size())
		{
			uint32_t len = b[at + 4] | (b[at + 5] << 8) | (b[at + 6] << 16) | ((uint32_t)b[at + 7] << 24);
			const uint8_t* c = b.data() + at + 8;
			if (!memcmp(b.data() + at, "fmt ", 4) && len >= 16)
			{
				if (len > b.size() - at - 8) return false;	// (a chunk that says more than the file holds)
				channels = c[2] | (c[3] << 8);
				rate = c[4] | (c[5] << 8) | (c[6] << 16) | ((uint32_t)c[7] << 24);
				bits = c[14] | (c[15] << 8);
			}
			else if (!memcmp(b.data() + at, "data", 4))
			{
				if (bits != 16 || channels < 1 || channels > 8 || rate < 8000 || rate > 192000) return false;
				len = (uint32_t)std::min<size_t>(len, b.size() - at - 8);
				pcm.resize(len / 2);
				memcpy(pcm.data(), c, pcm.size() * 2);
				return true;
			}
			// (any other chunk: one that says more than the file holds ends it. Added as it was, a LIST chunk of
			// 0xfffffff8 bytes wrapped the 32-bit sum back to where it stood: the menu read a theme's sounds for ever,
			// before its first frame, at every start)
			if (len > b.size() - at - 8) return false;
			at += 8 + (size_t)len + (len & 1);
		}
		return false;
	}

#ifdef BANANA_ALSA
	// The menu plays on the same device as the games, and the RG DS Plus's amplifier is a 48 kHz part: anything else
	// is resampled there by alsa-lib's linear converter (the image has no speexrate). Convert each clip once, here,
	// so the stream is always 48 kHz and no plug resampler is involved.
	static void to48k(std::vector<int16_t>& pcm, int& rate, int channels)
	{
		if (rate == 48000 || channels < 1 || pcm.size() / channels < 2) return;
		size_t frames = pcm.size() / channels, n = (size_t)((double)frames * 48000 / rate);
		std::vector<int16_t> out(n * channels);
		for (size_t i = 0; i < n; i++)
		{
			double x = (double)i * rate / 48000;
			size_t j = (size_t)x;
			double f = x - j;
			if (j + 1 >= frames) { j = frames - 2; f = 1; }
			for (int c = 0; c < channels; c++)
				out[i * channels + c] = (int16_t)(pcm[j * channels + c] + (pcm[(j + 1) * channels + c] - pcm[j * channels + c]) * f);
		}
		pcm.swap(out);
		rate = 48000;
	}
#endif

	Sound::Sound(const std::string& dir)
	{
		reload(dir);
		th = std::thread([this] { run(); });
	}

	void Sound::reload(const std::string& dir)
	{
		std::map<std::string, std::shared_ptr<const Clip>> got;
		auto load = [&](const std::string& path, const std::string& key)
		{
			auto c = std::make_shared<Clip>();
			if (!loadWav(path, c->pcm, c->rate, c->channels)) return false;
#ifdef BANANA_ALSA
			to48k(c->pcm, c->rate, c->channels);
			// (stereo, as the menu music: a sound during it then needs no new stream)
			if (c->channels == 1)
			{
				std::vector<int16_t> st(c->pcm.size() * 2);
				for (size_t i = 0; i < c->pcm.size(); i++) st[2 * i] = st[2 * i + 1] = c->pcm[i];
				c->pcm.swap(st);
				c->channels = 2;
			}
#endif
			got[key] = c;
			return true;
		};
		for (const char* n : { "scroll", "select", "back", "fav", "ready", "insert", "notify" })
		{
			// the menu's own sound, for the intro and the outro ("base:"), whatever the theme
			load(dir + "/" + n + ".wav", std::string("base:") + n);
			// a theme's own sound for it (rnds::themeFiles; "off": none), else the menu's (one that doesn't load: the
			// menu's)
			auto own = rnds::themeFiles.sounds.find(n);
			if (own != rnds::themeFiles.sounds.end() && own->second == "off") continue;
			if (own != rnds::themeFiles.sounds.end() && load(own->second, n)) continue;
			auto base = got.find(std::string("base:") + n);
			if (base != got.end()) got[n] = base->second;
		}
		std::lock_guard<std::mutex> l(m);
		clips.swap(got);
	}

	Sound::~Sound()
	{
		{
			std::lock_guard<std::mutex> l(m);
			stop = true;
		}
		cv.notify_all();
		if (th.joinable()) th.join();
	}

	void Sound::play(const std::string& name, bool closeAfter)
	{
		if (!enabled) return;
		{
			std::lock_guard<std::mutex> l(m);
			auto it = clips.find(name);
			if (it == clips.end()) return;
			queued = it->second;
			closeAfterQueued = closeAfter;
		}
		cv.notify_all();
	}

	void Sound::release(bool wait)
	{
		{
			std::lock_guard<std::mutex> l(m);
			closeNow = true;
			musicHeld = true;	// (until resume(): back in the menu)
			queued.reset();
			if (!releaseTimed) { releaseTimed = true; releasedAt = std::chrono::steady_clock::now(); }
		}
		cv.notify_all();
		if (!wait) return;
		// wait until the device is closed
		for (int i = 0; i < 100; i++)
		{
			{
				std::lock_guard<std::mutex> l(m);
				if (!closeNow) return;
			}
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
		}
	}

	// (the sound thread, the device just closed: how long after the game's start it let go)
	void Sound::logRelease()
	{
		double ms;
		{
			std::lock_guard<std::mutex> l(m);
			if (!releaseTimed) return;
			releaseTimed = false;
			ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - releasedAt).count();
		}
		if (onLog)
		{
			char b[96];
			snprintf(b, sizeof b, "sound: the device let go %.0f ms after the game's start", ms);
			onLog(b);
		}
	}

	void Sound::music(const std::vector<std::string>& files)
	{
		{
			std::lock_guard<std::mutex> l(m);
			if (files == songs) return;
			songs = files;
			songsGen++;
		}
		cv.notify_all();
	}

	void Sound::resume()
	{
		{
			std::lock_guard<std::mutex> l(m);
			musicHeld = false;
		}
		cv.notify_all();
	}

#ifdef BANANA_ALSA
	// The menu music's song: decoded 10 ms at a time as the stream wants it (libvorbisfile: a few hundred KB, whatever
	// the song's length), faded in and out. Songs must be 48 kHz (the stream's rate), mono or stereo.
	struct Song
	{
		std::vector<std::string> list;
		unsigned gen = ~0u;
		int idx = -1;
		float fade = 0;			// 0 silent .. 1 full
		bool dead = false;		// no song of the list could be read: none tried again until the list changes
		std::vector<int16_t> buf;	// decoded stereo samples not yet mixed
		std::mt19937 rng{ std::random_device{}() };
		std::function<void(const std::string&)> log;
#ifdef BANANA_VORBIS
		OggVorbis_File vf;
		bool open = false;
		int ch = 2, holes = 0;
#endif
		~Song() { close(); }
		void close()
		{
#ifdef BANANA_VORBIS
			if (open) { ov_clear(&vf); open = false; }
#endif
		}
		void reset(const std::vector<std::string>& l, unsigned g)
		{
			close();
			buf.clear();
			list = l; gen = g; idx = -1; fade = 0; dead = false;
		}
		void say(const std::string& s) { if (log) log("music: " + s); }
#ifdef BANANA_VORBIS
		// the next song: a random other one of the list (one song: itself again)
		bool next()
		{
			close();
			for (size_t tries = 0; tries < list.size() * 2; tries++)
			{
				if (list.size() == 1) idx = 0;
				else { int j; do j = (int)(rng() % list.size()); while (j == idx); idx = j; }
				if (ov_fopen(list[idx].c_str(), &vf) != 0) { say(list[idx] + " can't be read"); continue; }
				vorbis_info* vi = ov_info(&vf, -1);
				if (vi && vi->rate == 48000 && (vi->channels == 1 || vi->channels == 2))
				{
					ch = vi->channels; open = true; holes = 0;
					return true;
				}
				say(list[idx] + " isn't 48 kHz mono or stereo");
				ov_clear(&vf);
			}
			dead = true;
			return false;
		}
		// at least `samples` decoded stereo samples in buf
		bool fill(size_t samples)
		{
			char tmp[4096];
			while (buf.size() < samples)
			{
				if (!open && !next()) return false;
				int bs = 0;
				long r = ov_read(&vf, tmp, sizeof tmp, 0, 2, 1, &bs);
				if (r == 0)	// the song's end: once more (one song), else the next
				{
					if (list.size() == 1 && ov_pcm_seek(&vf, 0) == 0) continue;
					close();
					continue;
				}
				if (r < 0) { if (++holes > 50) close(); continue; }	// (a damaged page: skipped, a song of them: the next)
				const int16_t* s = (const int16_t*)tmp;
				const size_t k = (size_t)r / 2;
				if (ch == 2) buf.insert(buf.end(), s, s + k);
				else for (size_t i = 0; i < k; i++) { buf.push_back(s[i]); buf.push_back(s[i]); }
			}
			return true;
		}
#endif
		// the next `frames` stereo frames added to acc, toward `target` loudness (fading 1.5 s in, 0.4 s out);
		// returns the frames added (0: silent)
		size_t mix(int32_t* acc, size_t frames, float target, float g)
		{
			if (target > fade) fade = std::min(target, fade + 1.0f / 150);
			else if (target < fade) fade = std::max(target, fade - 1.0f / 40);
			if (fade <= 0 || dead || list.empty()) return 0;
#ifdef BANANA_VORBIS
			if (!fill(frames * 2)) return 0;
			const float k = fade * fade * g;
			for (size_t i = 0; i < frames * 2; i++) acc[i] += (int32_t)(buf[i] * k);
			buf.erase(buf.begin(), buf.begin() + (std::ptrdiff_t)(frames * 2));
			return frames;
#else
			(void)acc; (void)g;
			return 0;
#endif
		}
	};
#endif

	void Sound::run()
	{
#ifdef BANANA_ALSA
		// While the device is open the stream never stops: after a sound, silence follows, until QUIET with nothing to
		// play. The RG DS Plus's speaker amplifiers (aw88166) are started by their driver when the stream powers up,
		// and the first try fails because the I2S clock isn't running yet; the next try is ~0.4 s later and finds no
		// clock either if a short click has already ended, so an amplifier gave up for the whole time the device was
		// open (one speaker, or none). A running stream lets the retry find its clock. Writing 10 ms at a time also
		// lets a new sound cut the one playing (a held direction scrolls fast) within the 30 ms buffer.
		// The menu music keeps it open (each 10 ms block its next 10 ms, the menu's sounds added on top).
		const auto QUIET = std::chrono::seconds(20);
		snd_pcm_t* pcm = nullptr;
		int openRate = 0, openCh = 0;
		std::vector<int16_t> silence;
		auto closeDev = [&] { if (pcm) { snd_pcm_drop(pcm); snd_pcm_close(pcm); pcm = nullptr; } };
		// Where sound plays (speakers or headphones) is bananad's /run/banana/asound.conf, which it replaces when the
		// jack changes. alsa-lib reads its configuration once per process (a file it loaded through a hook, as
		// /etc/asound.conf is, isn't looked at again), so a change means: close, forget the configuration, open again.
		auto routeId = [] { struct stat st; return stat("/run/banana/asound.conf", &st) ? 0LL : (long long)st.st_ino * 1000003LL + st.st_mtim.tv_sec * 1000000000LL + st.st_mtim.tv_nsec; };
		long long routeLoaded = routeId();
		int routeCheck = 0;
		auto openDev = [&](int rate, int ch)
		{
			if (long long r = routeId(); r != routeLoaded) { snd_config_update_free_global(); routeLoaded = r; }
			if (snd_pcm_open(&pcm, "default", SND_PCM_STREAM_PLAYBACK, 0) < 0) { pcm = nullptr; return false; }
			if (snd_pcm_set_params(pcm, SND_PCM_FORMAT_S16_LE, SND_PCM_ACCESS_RW_INTERLEAVED, ch, rate, 1, 30000) < 0)
			{
				snd_pcm_close(pcm); pcm = nullptr; return false;
			}
			openRate = rate; openCh = ch;
			silence.assign((size_t)(openRate / 100) * openCh, 0);
			return true;
		};
		std::shared_ptr<const Clip> cur;
		size_t at = 0;			// cur's next frame
		// the sound cur cut in on, when cur is a launch's last cue (the cartridge's click): played on under it to its end
		// instead of cut off. A starts the launch with the "ready" chime (0.46 s) and the click comes ~140 ms later since
		// the insert plays 3x as fast (0.5.0): the chime was cut off after a third of it (QA #12)
		std::shared_ptr<const Clip> under;
		size_t underAt = 0;
		std::vector<int32_t> acc;
		std::vector<int16_t> mixed;
		bool closeAfter = false;	// cur was a launch's last cue: the device closes once it has played out
		int tail = -1;			// then the 10 ms blocks of silence still to write before the close
		// (150 ms: ALSA's 30 ms buffer and what the speaker amplifiers keep after it, so the chime's end is heard; the
		// launch's own close cut it off, testers said)
		const int TAIL = 15;
		bool closing = false;	// release() asked while a sound played: the close once it has played out
		auto lastSound = std::chrono::steady_clock::now();
		// the menu music: its song, and whether the handheld is away (bananad's file: "<total> <since>", since > 0 now)
		Song song;
		song.log = [this](const std::string& s) { if (onLog) onLog(s); };
		bool away = false;
		int awayCheck = 0;
		auto readAway = [this] { double t = 0, s = 0; FILE* f = fopen(awayFile.c_str(), "r"); if (!f) return false; bool a = fscanf(f, "%lf %lf", &t, &s) == 2 && s > 0; fclose(f); return a; };
		for (;;)
		{
			std::shared_ptr<const Clip> next;
			bool wantMusic = false;
			{
				std::unique_lock<std::mutex> l(m);
				auto music = [this] { return !songs.empty() && !musicHeld; };
				// closed: nothing to do, until a sound, or the music (looking every 0.5 s whether the handheld is back)
				while (!pcm && !stop && !closeNow && !queued)
				{
					if (!music()) { cv.wait(l); continue; }
					l.unlock();
					away = readAway();
					l.lock();
					if (!away && music()) break;
					cv.wait_for(l, std::chrono::milliseconds(500));
				}
				if (stop) break;
				if (closeNow)	// a game is starting: the device closed, after the sound still playing (the chime)
				{
					if (pcm && (cur || under || tail > 0)) closing = true;
					else
					{
						l.unlock();
						closeDev();
						logRelease();
						l.lock();
						cur = under = nullptr; tail = -1; closeAfter = closing = false; closeNow = false;
						continue;
					}
				}
				next = std::move(queued);
				if (next) { closeAfter = closeAfterQueued; tail = -1; }
				wantMusic = music();
				if (song.gen != songsGen) song.reset(songs, songsGen);
			}
			if (!next && !cur && !under && tail == 0)
			{
				closeDev();
				logRelease();
				tail = -1;
				closeAfter = closing = false;
				std::lock_guard<std::mutex> l(m);
				closeNow = false;
				continue;
			}
			// the music plays: wanted, the handheld here, no game starting
			const bool musicOn = wantMusic && !away && !closeAfter && !closing;
			auto now = std::chrono::steady_clock::now();
			if (next)
			{
				const Clip& c = *next;
				// (only a launch's cue plays over the sound before it; any other cuts it, as a held direction's scroll must)
				bool keep = closeAfter && cur && pcm && openRate == c.rate && openCh == c.channels;
				if (keep) { under = cur; underAt = at; }
				else under = nullptr;
				if (pcm && (openRate != c.rate || openCh != c.channels)) closeDev();
				if (!pcm && !openDev(c.rate, c.channels)) continue;
				cur = std::move(next);
				at = 0;
				lastSound = now;
			}
			else if (!pcm)	// the music, the device closed
			{
				if (!musicOn || !openDev(48000, 2)) { std::this_thread::sleep_for(std::chrono::milliseconds(500)); continue; }
				lastSound = now;
			}
			else if (!cur && !under && now - lastSound >= QUIET) { closeDev(); continue; }
			// the jack changed while the stream runs (every 250 ms): the next sound opens where sound plays now
			if (++routeCheck >= 25) { routeCheck = 0; if (routeId() != routeLoaded) { closeDev(); cur = under = nullptr; continue; } }
			// the lid shut, asleep (every 500 ms): the music fades out, the device closes QUIET later
			if (wantMusic && ++awayCheck >= 50) { awayCheck = 0; away = readAway(); }
			// the next 10 ms: the sounds' and the music's, summed (clipped); silence with neither
			const size_t F = (size_t)openRate / 100;
			acc.assign(F * openCh, 0);
			size_t n = 0;
			const bool hadClip = cur || under;
			const float g = gain;
			auto add = [&](std::shared_ptr<const Clip>& c, size_t& a)
			{
				if (!c) return;
				size_t total = c->pcm.size() / openCh, k = std::min<size_t>(F, total - a);
				const int16_t* s = c->pcm.data() + a * openCh;
				for (size_t i = 0; i < k * openCh; i++) acc[i] += (int32_t)(s[i] * g);
				a += k; n = std::max(n, k);
				if (a >= total) c = nullptr;
			};
			add(cur, at);
			add(under, underAt);
			if (openCh == 2)
				if (size_t k = song.mix(acc.data(), F, musicOn ? 1.0f : 0.0f, musicGain); k) { n = std::max(n, k); lastSound = now; }
			if (hadClip && !cur && !under) { lastSound = now; if (closeAfter || closing) tail = TAIL; }
			else if (!hadClip && tail > 0) tail--;
			const int16_t* p = silence.data();
			snd_pcm_sframes_t frames = (snd_pcm_sframes_t)F;
			if (n)
			{
				mixed.resize(n * openCh);
				for (size_t i = 0; i < mixed.size(); i++) mixed[i] = (int16_t)std::min(32767, std::max(-32768, acc[i]));
				p = mixed.data();
				frames = (snd_pcm_sframes_t)n;
			}
			while (frames > 0)
			{
				snd_pcm_sframes_t w = snd_pcm_writei(pcm, p, (snd_pcm_uframes_t)frames);	// blocks while the buffer is full
				if (w < 0) { if (snd_pcm_recover(pcm, (int)w, 1) < 0) { closeDev(); cur = under = nullptr; break; } continue; }
				frames -= w; p += w * openCh;
			}
		}
		closeDev();
#else
		std::unique_lock<std::mutex> l(m);
		for (;;)
		{
			cv.wait(l, [this] { return stop || closeNow || queued; });
			if (stop) break;
			closeNow = false;
			queued.reset();
		}
#endif
	}
}
