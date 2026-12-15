#pragma once
// A PSP game's own picture (#526): PSP_GAME/ICON0.PNG, the 144x80 icon the PSP's own menu shows, read out of the game
// file for a game with no box art, as a DS game shows its banner's icon.
//   ISO:  ISO 9660, 2048-byte sectors: the primary volume descriptor at sector 16, the root directory's record at its
//         byte 156; a directory record: its length (byte 0), extent (LE u32 at 2), data length (LE u32 at 10), flags
//         (25, bit 1 a directory), name length (32), name (33; files end in ";1")
//   CSO:  "CISO", header size (u32), the ISO's size (u64 at 8), block size (u32 at 16), version (byte 20), index
//         alignment (byte 21); from byte 24 one u32 per block and one more: bit 31 stored as it is, else raw deflate;
//         the rest << alignment is the block's offset (version 2's LZ4 blocks aren't read: no picture then)
//   PBP:  "\0PBP", ICON0's offset at byte 12, the next section's (ICON1) at 16 (pbp.h)
// CHD isn't read (its own codecs: libchdr). Header-only, so the menu and its host test read the same way.
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <strings.h>
#include <vector>
#include <zlib.h>

namespace banana
{
	namespace pspicon
	{
		namespace detail
		{
			inline std::uint32_t le32(const unsigned char* p)
			{
				return (std::uint32_t)p[0] | (std::uint32_t)p[1] << 8 | (std::uint32_t)p[2] << 16 | (std::uint32_t)p[3] << 24;
			}
			const std::uint32_t MAX_ICON = 1u << 20;	// (ICON0 is ~10-40 KB: anything past a megabyte isn't one)
			const unsigned char PNG_SIG[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };

			// the ISO's bytes, from a plain ISO or a CSO
			struct Disc
			{
				FILE* f = nullptr;
				bool cso = false;
				std::uint64_t total = 0;
				std::uint32_t block = 2048;
				unsigned align = 0;
				std::vector<std::uint32_t> index;
				std::vector<unsigned char> raw, blk;
				long long cached = -1;

				~Disc() { if (f) fclose(f); }
				bool open(const std::string& path)
				{
					f = fopen(path.c_str(), "rb");
					if (!f) return false;
					unsigned char h[24];
					if (fread(h, 1, 24, f) != 24) return false;
					if (memcmp(h, "CISO", 4) != 0)
					{
						if (fseeko(f, 0, SEEK_END) != 0) return false;
						total = (std::uint64_t)ftello(f);
						return true;
					}
					cso = true;
					total = (std::uint64_t)le32(h + 8) | (std::uint64_t)le32(h + 12) << 32;
					block = le32(h + 16);
					align = h[21];
					if (h[20] > 1 || block < 2048 || block > (1u << 20) || (block & (block - 1)) || align > 31 || total == 0 || total > (1ULL << 33)) return false;
					std::uint64_t n = (total + block - 1) / block + 1;
					index.resize((size_t)n);
					std::vector<unsigned char> b((size_t)n * 4);
					if (fread(b.data(), 1, b.size(), f) != b.size()) return false;
					for (size_t i = 0; i < n; i++) index[i] = le32(&b[i * 4]);
					blk.resize(block);
					return true;
				}
				bool readBlock(std::uint64_t i)
				{
					if ((long long)i == cached) return true;
					if (i + 1 >= index.size()) return false;
					std::uint64_t at = (std::uint64_t)(index[i] & 0x7fffffffu) << align, end = (std::uint64_t)(index[i + 1] & 0x7fffffffu) << align;
					if (end <= at || end - at > (std::uint64_t)block * 2) return false;
					raw.resize((size_t)(end - at));
					if (fseeko(f, (off_t)at, SEEK_SET) != 0 || fread(raw.data(), 1, raw.size(), f) != raw.size()) return false;
					if (index[i] & 0x80000000u)
					{
						if (raw.size() < block) return false;
						memcpy(blk.data(), raw.data(), block);
					}
					else
					{
						z_stream z;
						memset(&z, 0, sizeof z);
						if (inflateInit2(&z, -15) != Z_OK) return false;
						z.next_in = raw.data(); z.avail_in = (uInt)raw.size();
						z.next_out = blk.data(); z.avail_out = block;
						int r = inflate(&z, Z_FINISH);
						bool whole = (r == Z_STREAM_END || r == Z_OK || r == Z_BUF_ERROR) && z.avail_out == 0;
						inflateEnd(&z);
						if (!whole) return false;
					}
					cached = (long long)i;
					return true;
				}
				bool read(std::uint64_t off, unsigned char* out, std::uint32_t len)
				{
					if (off > total || len > total - off) return false;
					if (!cso) return fseeko(f, (off_t)off, SEEK_SET) == 0 && fread(out, 1, len, f) == len;
					while (len)
					{
						std::uint64_t b = off / block;
						std::uint32_t in = (std::uint32_t)(off % block), n = std::min(len, block - in);
						if (!readBlock(b)) return false;
						memcpy(out, blk.data() + in, n);
						out += n; off += n; len -= n;
					}
					return true;
				}
			};

			// a name's record in the directory at extent/size: its extent and size
			inline bool find(Disc& d, std::uint32_t extent, std::uint32_t size, const char* name, bool dir, std::uint32_t& outExtent, std::uint32_t& outSize)
			{
				if (size > (1u << 20)) size = 1u << 20;	// (a directory of the PSP's is a few sectors)
				std::vector<unsigned char> buf(size);
				if (!d.read((std::uint64_t)extent * 2048, buf.data(), size)) return false;
				size_t want = strlen(name);
				for (size_t at = 0; at < size;)
				{
					unsigned len = buf[at];
					if (len == 0) { at = (at / 2048 + 1) * 2048; continue; }	// (records don't cross a sector)
					if (len < 34 || at + len > size) return false;
					const unsigned char* r = &buf[at];
					unsigned nl = r[32];
					if (33 + nl <= len)
					{
						std::string n((const char*)r + 33, nl);
						if (!dir) { size_t semi = n.find(';'); if (semi != std::string::npos) n.resize(semi); }
						bool isDir = (r[25] & 2) != 0;
						if (isDir == dir && n.size() == want && strncasecmp(n.c_str(), name, want) == 0)
						{
							outExtent = le32(r + 2); outSize = le32(r + 10);
							return true;
						}
					}
					at += len;
				}
				return false;
			}

			inline bool isPng(const std::vector<unsigned char>& v) { return v.size() > 8 && memcmp(v.data(), PNG_SIG, 8) == 0; }

			inline std::string ext(const std::string& path)
			{
				size_t dot = path.rfind('.');
				std::string e = dot == std::string::npos ? "" : path.substr(dot + 1);
				for (char& c : e) c = (char)tolower((unsigned char)c);
				return e;
			}
		}

		// the file types read (by extension)
		inline bool readable(const std::string& path)
		{
			std::string e = detail::ext(path);
			return e == "iso" || e == "cso" || e == "pbp";
		}

		// ICON0.PNG's bytes, empty when the game has none (or isn't readable)
		inline std::vector<unsigned char> icon0(const std::string& path)
		{
			using namespace detail;
			std::vector<unsigned char> png;
			std::string e = ext(path);
			if (e == "pbp")
			{
				FILE* f = fopen(path.c_str(), "rb");
				if (!f) return png;
				unsigned char h[20];
				if (fread(h, 1, 20, f) == 20 && memcmp(h, "\0PBP", 4) == 0)
				{
					std::uint32_t at = le32(h + 12), end = le32(h + 16);
					if (end > at && end - at <= MAX_ICON && fseeko(f, at, SEEK_SET) == 0)
					{
						png.resize(end - at);
						if (fread(png.data(), 1, png.size(), f) != png.size()) png.clear();
					}
				}
				fclose(f);
				if (!isPng(png)) png.clear();
				return png;
			}
			if (e != "iso" && e != "cso") return png;
			Disc d;
			if (!d.open(path)) return png;
			unsigned char pvd[2048];
			if (!d.read(16 * 2048, pvd, 2048) || pvd[0] != 1 || memcmp(pvd + 1, "CD001", 5) != 0) return png;
			std::uint32_t rootExt = le32(pvd + 156 + 2), rootSize = le32(pvd + 156 + 10), gExt, gSize, iExt, iSize;
			if (!find(d, rootExt, rootSize, "PSP_GAME", true, gExt, gSize)) return png;
			if (!find(d, gExt, gSize, "ICON0.PNG", false, iExt, iSize) || iSize == 0 || iSize > MAX_ICON) return png;
			png.resize(iSize);
			if (!d.read((std::uint64_t)iExt * 2048, png.data(), iSize) || !isPng(png)) png.clear();
			return png;
		}
	}
}
