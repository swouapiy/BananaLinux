// Exercise theme changes through Sound and ALSA's file/null plugins, without an audio device.
#include "../src/sound.h"
#include "../rnds/RndsUI.h"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <fstream>
#include <thread>
#include <sys/stat.h>
#include <unistd.h>
#include <cmath>
#ifdef BANANA_VORBIS
#include <vorbis/vorbisenc.h>
#endif

namespace rnds { ThemeFiles themeFiles; }

#ifdef BANANA_VORBIS
// a 2 s 440 Hz tone, 48 kHz stereo, as an Ogg Vorbis file (the menu music's format)
static bool tone(const std::string& path)
{
	FILE* f = fopen(path.c_str(), "wb");
	if (!f) return false;
	vorbis_info vi; vorbis_info_init(&vi);
	if (vorbis_encode_init_vbr(&vi, 2, 48000, 0.3f)) { fclose(f); return false; }
	vorbis_comment vc; vorbis_comment_init(&vc);
	vorbis_dsp_state vd; vorbis_analysis_init(&vd, &vi);
	vorbis_block vb; vorbis_block_init(&vd, &vb);
	ogg_stream_state os; ogg_stream_init(&os, 1);
	ogg_packet h, hc, hk; vorbis_analysis_headerout(&vd, &vc, &h, &hc, &hk);
	ogg_stream_packetin(&os, &h); ogg_stream_packetin(&os, &hc); ogg_stream_packetin(&os, &hk);
	ogg_page og;
	while (ogg_stream_flush(&os, &og)) { fwrite(og.header, 1, og.header_len, f); fwrite(og.body, 1, og.body_len, f); }
	const int N = 96000;
	for (int at = 0; at <= N; at += 1024)
	{
		int n = std::min(1024, N - at);
		if (n > 0)
		{
			float** b = vorbis_analysis_buffer(&vd, n);
			for (int i = 0; i < n; i++) b[0][i] = b[1][i] = 0.4f * (float)sin(2 * M_PI * 440 * (at + i) / 48000.0);
		}
		vorbis_analysis_wrote(&vd, n);
		while (vorbis_analysis_blockout(&vd, &vb) == 1)
		{
			vorbis_analysis(&vb, nullptr); vorbis_bitrate_addblock(&vb);
			ogg_packet op;
			while (vorbis_bitrate_flushpacket(&vd, &op))
			{
				ogg_stream_packetin(&os, &op);
				while (ogg_stream_pageout(&os, &og)) { fwrite(og.header, 1, og.header_len, f); fwrite(og.body, 1, og.body_len, f); }
			}
		}
		if (n == 0) break;
	}
	ogg_stream_clear(&os); vorbis_block_clear(&vb); vorbis_dsp_clear(&vd); vorbis_comment_clear(&vc); vorbis_info_clear(&vi);
	fclose(f);
	return true;
}
#endif

static void wav(const std::string& path, int16_t value)
{
	std::ofstream f(path, std::ios::binary);
	auto word = [&](unsigned n, int bytes) { while (bytes--) { f.put((char)n); n >>= 8; } };
	f.write("RIFF", 4); word(36 + 9600, 4); f.write("WAVEfmt ", 8); word(16, 4);
	word(1, 2); word(1, 2); word(48000, 4); word(96000, 4); word(2, 2); word(16, 2);
	f.write("data", 4); word(9600, 4);
	for (int i = 0; i < 4800; ++i) word((uint16_t)value, 2);
}

int main()
{
	char name[] = "/tmp/banana-sound-XXXXXX";
	char* dir = mkdtemp(name);
	if (!dir) return 1;
	std::string root = dir, fifo = root + "/output", config = root + "/alsa.conf";
	wav(root + "/select.wav", 3000);
	wav(root + "/first.wav", 6000);
	wav(root + "/second.wav", 9000);
	if (mkfifo(fifo.c_str(), 0600) != 0) return 1;
	int fd = open(fifo.c_str(), O_RDONLY | O_NONBLOCK);
	if (fd < 0) return 1;
	{ std::ofstream f(config); f << "pcm.!default { type file slave.pcm { type null } file \"" << fifo << "\" format \"raw\" }\n"; }
	setenv("ALSA_CONFIG_PATH", config.c_str(), 1);
	std::atomic<bool> done{false}, first{false}, second{false}, fallback{false};
	std::atomic<long> loud{0};	// the music's samples heard (|v| > 2000, not one of the clips' values)
	std::thread reader([&] {
		unsigned char b[4096];
		while (!done) {
			ssize_t n = read(fd, b, sizeof b);
			for (ssize_t i = 0; i + 1 < n; i += 2) {
				int v = b[i] | (b[i + 1] << 8);
				if (v == 6000) first = true;
				if (v == 9000) second = true;
				if (v == 3000) fallback = true;
				int sv = (int16_t)v;
				if ((sv > 2000 || sv < -2000) && sv != 3000 && sv != 6000 && sv != 9000) loud++;
			}
			if (n <= 0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
	});
	auto heard = [](std::atomic<bool>& flag) {
		for (int i = 0; i < 2000 && !flag; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
		return flag.load();
	};
	int result = 0;
	{
		rnds::themeFiles.sounds["select"] = root + "/first.wav";
		banana::Sound sound(root);
		sound.play("select");
		if (!heard(first)) { fprintf(stderr, "FAIL first theme sound\n"); result = 1; }
		rnds::themeFiles.sounds["select"] = root + "/second.wav";
		sound.reload(root);
		sound.play("select");
		if (!heard(second)) { fprintf(stderr, "FAIL reloaded theme sound\n"); result = 1; }
		rnds::themeFiles.sounds["select"] = root + "/missing.wav";
		sound.reload(root);
		sound.play("select");
		if (!heard(fallback)) { fprintf(stderr, "FAIL fallback theme sound\n"); result = 1; }
#ifdef BANANA_VORBIS
		// the menu music: it plays, stops while away and after release(), comes back after, and stops with no songs
		const std::string song = root + "/song.ogg", awayF = root + "/away";
		sound.awayFile = awayF;
		auto awayIs = [&](const char* t) { std::ofstream(awayF) << t; };
		auto music = [&](int ms) { long a = loud; std::this_thread::sleep_for(std::chrono::milliseconds(ms)); return loud - a; };
		if (!tone(song)) { fprintf(stderr, "FAIL the test song can't be written\n"); result = 1; }
		awayIs("0 0");
		sound.music({ song });
		if (music(2500) <= 0) { fprintf(stderr, "FAIL the music plays\n"); result = 1; }
		if (music(2500) <= 0) { fprintf(stderr, "FAIL the song loops\n"); result = 1; }
		awayIs("5 1");
		music(1500);
		if (long n = music(800); n > 0) { fprintf(stderr, "FAIL the music stops while away (%ld)\n", n); result = 1; }
		awayIs("5 0");
		if (music(2500) <= 0) { fprintf(stderr, "FAIL the music comes back\n"); result = 1; }
		sound.release();
		if (long n = music(1500); n > 0) { fprintf(stderr, "FAIL the music stops for a game (%ld)\n", n); result = 1; }
		sound.resume();
		if (music(2500) <= 0) { fprintf(stderr, "FAIL the music after the game\n"); result = 1; }
		sound.music({});
		music(800);
		if (long n = music(800); n > 0) { fprintf(stderr, "FAIL the music off (%ld)\n", n); result = 1; }
		unlink(song.c_str()); unlink(awayF.c_str());
#endif
	}
	done = true;
	reader.join();
	close(fd);
	unlink(fifo.c_str()); unlink(config.c_str());
	unlink((root + "/select.wav").c_str()); unlink((root + "/first.wav").c_str()); unlink((root + "/second.wav").c_str());
	rmdir(root.c_str());
	if (!result) fprintf(stderr, "sound-reload-test: all passed\n");
	return result;
}
