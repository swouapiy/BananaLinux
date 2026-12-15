// psp_icon.h (#526): a PSP game's ICON0.PNG out of a made-up ISO (ISO 9660 as UMD images have it), the same ISO as a
// CSO (deflated blocks and stored ones) and a PBP; nothing from a game without one, a cut-short file or a broken CSO.
//   tests/psp-icon-test <out dir>
#include "psp_icon.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <zlib.h>

static int passed = 0, failed = 0;
static void check(bool ok, const char* what)
{
	if (ok) passed++; else failed++;
	fprintf(stderr, "%s: %s\n", ok ? "ok" : "FAIL", what);
}
typedef std::vector<unsigned char> Bytes;
static void put32(Bytes& b, size_t at, uint32_t v) { for (int i = 0; i < 4; i++) b[at + i] = (unsigned char)(v >> (8 * i)); }
static void put32be(Bytes& b, size_t at, uint32_t v) { for (int i = 0; i < 4; i++) b[at + 3 - i] = (unsigned char)(v >> (8 * i)); }
// a directory record at b[at]: its length
static size_t record(Bytes& b, size_t at, const std::string& name, uint32_t extent, uint32_t size, bool dir)
{
	size_t len = 33 + name.size();
	if (len & 1) len++;
	b[at] = (unsigned char)len;
	put32(b, at + 2, extent); put32be(b, at + 6, extent);
	put32(b, at + 10, size); put32be(b, at + 14, size);
	b[at + 25] = dir ? 2 : 0;
	b[at + 32] = (unsigned char)name.size();
	memcpy(&b[at + 33], name.data(), name.size());
	return len;
}
// an ISO: root (sector 20) with "." "..", UMD_DATA.BIN and PSP_GAME (21); PSP_GAME with SYSDIR, PARAM.SFO and, with
// icon, ICON0.PNG;1 (sectors 22-) spread over two sectors and more
static Bytes iso(const Bytes& icon, bool withIcon)
{
	Bytes b(64 * 2048, 0);
	size_t p = 16 * 2048;
	b[p] = 1; memcpy(&b[p + 1], "CD001", 5); b[p + 6] = 1;
	record(b, p + 156, std::string(1, '\0'), 20, 2048, true);
	b[17 * 2048] = 255; memcpy(&b[17 * 2048 + 1], "CD001", 5);	// (the set's terminator)
	size_t r = 20 * 2048;
	r += record(b, r, std::string(1, '\0'), 20, 2048, true);
	r += record(b, r, std::string(1, '\1'), 20, 2048, true);
	r += record(b, r, "UMD_DATA.BIN;1", 40, 16, false);
	r += record(b, r, "PSP_GAME", 21, 2048, true);
	size_t g = 21 * 2048;
	g += record(b, g, std::string(1, '\0'), 21, 2048, true);
	g += record(b, g, std::string(1, '\1'), 20, 2048, true);
	g += record(b, g, "ICON0", 41, 2048, true);	// (a directory of that name first: not the file)
	g += record(b, g, "PARAM.SFO;1", 41, 100, false);
	g += record(b, g, "SYSDIR", 42, 2048, true);
	if (withIcon) g += record(b, g, "ICON0.PNG;1", 22, (uint32_t)icon.size(), false);
	memcpy(&b[22 * 2048], icon.data(), icon.size());
	return b;
}
// a CSO of it: 2048-byte blocks, deflated but for every third one (stored)
static Bytes cso(const Bytes& is, unsigned align)
{
	uint32_t blocks = (uint32_t)(is.size() / 2048);
	Bytes out(24 + (blocks + 1) * 4, 0);
	memcpy(&out[0], "CISO", 4);
	put32(out, 4, 24); put32(out, 8, (uint32_t)is.size()); put32(out, 16, 2048);
	out[20] = 1; out[21] = (unsigned char)align;
	for (uint32_t i = 0; i < blocks; i++)
	{
		while (out.size() % (1u << align)) out.push_back(0);
		uint32_t at = (uint32_t)(out.size() >> align);
		const unsigned char* src = &is[i * 2048];
		if (i % 3 == 2)
		{
			put32(out, 24 + i * 4, at | 0x80000000u);
			out.insert(out.end(), src, src + 2048);
			continue;
		}
		put32(out, 24 + i * 4, at);
		z_stream z; memset(&z, 0, sizeof z);
		deflateInit2(&z, 9, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY);
		Bytes c(4096);
		z.next_in = const_cast<unsigned char*>(src); z.avail_in = 2048;
		z.next_out = c.data(); z.avail_out = (uInt)c.size();
		deflate(&z, Z_FINISH);
		c.resize(c.size() - z.avail_out);
		deflateEnd(&z);
		out.insert(out.end(), c.begin(), c.end());
	}
	while (out.size() % (1u << align)) out.push_back(0);
	put32(out, 24 + blocks * 4, (uint32_t)(out.size() >> align));
	return out;
}
static std::string write(const std::string& dir, const char* name, const Bytes& b)
{
	std::string p = dir + "/" + name;
	FILE* f = fopen(p.c_str(), "wb");
	if (f) { fwrite(b.data(), 1, b.size(), f); fclose(f); }
	return p;
}

int main(int argc, char** argv)
{
	std::string out = argc > 1 ? argv[1] : "/tmp";
	using banana::pspicon::icon0;
	// a PNG's signature and 5000 bytes that change (three sectors' worth, so the CSO's read crosses blocks)
	Bytes icon = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };
	for (int i = 0; i < 5000; i++) icon.push_back((unsigned char)(i * 7 + i / 13));
	Bytes is = iso(icon, true);
	check(icon0(write(out, "game.iso", is)) == icon, "an ISO: ICON0.PNG from PSP_GAME (past a directory named ICON0)");
	check(icon0(write(out, "GAME.ISO", is)) == icon, "the extension in capitals");
	check(icon0(write(out, "game.cso", cso(is, 0))) == icon, "a CSO: deflated and stored blocks");
	check(icon0(write(out, "game2.cso", cso(is, 2))) == icon, "a CSO with its index aligned (<< 2)");
	check(icon0(write(out, "noicon.iso", iso(icon, false))).empty(), "a game without ICON0.PNG: nothing");
	Bytes cut(is.begin(), is.begin() + 22 * 2048 + 1000);
	check(icon0(write(out, "cut.iso", cut)).empty(), "an ISO cut short in the icon: nothing");
	Bytes notpng = is; notpng[22 * 2048] = 'X';
	check(icon0(write(out, "notpng.iso", notpng)).empty(), "an ICON0.PNG that isn't a PNG: nothing");
	Bytes bad = cso(is, 0); bad[24 + 22 * 4] ^= 0x10;	// (the icon's block points elsewhere)
	check(icon0(write(out, "bad.cso", bad)).empty(), "a CSO whose block doesn't inflate: nothing");
	Bytes v2 = cso(is, 0); v2[20] = 2;
	check(icon0(write(out, "v2.cso", v2)).empty(), "a CSO version 2 (LZ4 blocks): nothing, not garbage");
	check(icon0(write(out, "small.iso", Bytes(100, 0))).empty(), "a file too small to be an ISO: nothing");
	// a PBP: header, PARAM.SFO, ICON0, then ICON1's offset
	Bytes pbp(40, 0);
	memcpy(&pbp[0], "\0PBP", 4);
	put32(pbp, 8, 40); put32(pbp, 12, 40); put32(pbp, 16, 40 + (uint32_t)icon.size());
	pbp.insert(pbp.end(), icon.begin(), icon.end());
	check(icon0(write(out, "EBOOT.PBP", pbp)) == icon, "a PBP: ICON0 up to ICON1");
	put32(pbp, 16, 40);
	check(icon0(write(out, "noicon.pbp", pbp)).empty(), "a PBP with no ICON0 (both offsets the same): nothing");
	check(icon0(out + "/missing.iso").empty(), "a file that isn't there: nothing");
	check(!banana::pspicon::readable("game.chd") && banana::pspicon::readable("a.CSO"), "CHD isn't read; CSO is");
	fprintf(stderr, "psp-icon: %d passed, %d failed\n", passed, failed);
	return failed ? 1 : 0;
}
