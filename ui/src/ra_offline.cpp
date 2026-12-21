// Offline RetroAchievements: what banana-raproxy keeps, answers and sends (ra_offline.h)
#include "ra_offline.h"
#include "json.h"
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <fstream>
#include <set>
#include <sstream>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

namespace banana::raoff
{
	const char* const DIR = "/data/banana/ra-offline";

	std::string dir()
	{
		const char* e = getenv("BANANA_RA_OFFLINE_DIR");
		return e && *e ? e : DIR;
	}

	// ---- the form ----------------------------------------------------------------------------------------------
	std::string urlDecode(const std::string& s)
	{
		std::string o;
		for (size_t i = 0; i < s.size(); i++)
		{
			if (s[i] == '+') o += ' ';
			else if (s[i] == '%' && i + 2 < s.size() && isxdigit((unsigned char)s[i + 1]) && isxdigit((unsigned char)s[i + 2]))
			{
				o += (char)strtol(s.substr(i + 1, 2).c_str(), nullptr, 16);
				i += 2;
			}
			else o += s[i];
		}
		return o;
	}

	std::string urlEncode(const std::string& s)
	{
		static const char* hex = "0123456789ABCDEF";
		std::string o;
		for (unsigned char c : s)
		{
			if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o += (char)c;
			else { o += '%'; o += hex[c >> 4]; o += hex[c & 15]; }
		}
		return o;
	}

	Form parseForm(const std::string& body)
	{
		Form f;
		size_t at = 0;
		while (at <= body.size())
		{
			size_t e = body.find('&', at);
			if (e == std::string::npos) e = body.size();
			std::string kv = body.substr(at, e - at);
			if (!kv.empty())
			{
				size_t eq = kv.find('=');
				f.fields.push_back({ urlDecode(kv.substr(0, eq)), eq == std::string::npos ? "" : urlDecode(kv.substr(eq + 1)) });
			}
			at = e + 1;
		}
		return f;
	}

	std::string Form::get(const std::string& k) const
	{
		for (auto& kv : fields) if (kv.first == k) return kv.second;
		return "";
	}

	void Form::set(const std::string& k, const std::string& v)
	{
		for (auto& kv : fields) if (kv.first == k) { kv.second = v; return; }
		fields.push_back({ k, v });
	}

	std::string Form::encode() const
	{
		std::string o;
		for (auto& kv : fields) o += (o.empty() ? "" : "&") + urlEncode(kv.first) + "=" + urlEncode(kv.second);
		return o;
	}

	// a key's piece as a file name allows: letters, digits, - and _ (a hash is hex, an account's name alphanumeric)
	static std::string safe(const std::string& s)
	{
		std::string o;
		for (unsigned char c : s) o += isalnum(c) || c == '-' || c == '_' ? (char)c : '_';
		return o.substr(0, 64);
	}

	std::string cacheKey(const Form& f)
	{
		const std::string r = f.kind(), u = safe(f.get("u")), g = safe(f.get("g")), m = safe(f.get("m"));
		if (r == "login2") return u.empty() ? "" : "login2-" + u;
		if (r == "achievementsets" || r == "patch") return !g.empty() ? r + "-g" + g : !m.empty() ? r + "-m" + m : "";
		if (r == "gameid") return m.empty() ? "" : "gameid-" + m;
		if (r == "startsession") return u.empty() || g.empty() ? "" : "startsession-" + u + "-" + g;
		return "";
	}

	// ---- hashes ------------------------------------------------------------------------------------------------
	static std::string hexOf(const unsigned char* d, size_t n)
	{
		static const char* hex = "0123456789abcdef";
		std::string o;
		for (size_t i = 0; i < n; i++) { o += hex[d[i] >> 4]; o += hex[d[i] & 15]; }
		return o;
	}

	std::string awardSignature(uint32_t ach, const std::string& user, bool hardcore, uint32_t secondsSince)
	{
		std::string in = std::to_string(ach) + user + (hardcore ? "1" : "0");
		if (secondsSince) in += std::to_string(ach) + std::to_string(secondsSince);
		unsigned char d[EVP_MAX_MD_SIZE];
		unsigned n = 0;
		EVP_Digest(in.data(), in.size(), d, &n, EVP_md5(), nullptr);
		return hexOf(d, n);
	}

	// ---- the store ---------------------------------------------------------------------------------------------
	static std::string readAll(const std::string& p)
	{
		std::ifstream in(p, std::ios::binary);
		if (!in) return "";
		std::ostringstream ss;
		ss << in.rdbuf();
		return ss.str();
	}

	// written whole beside it, flushed, renamed over it (a power cut leaves the old one or the new one)
	static bool writeAll(const std::string& p, const std::string& body, mode_t mode = 0644)
	{
		std::string t = p + ".new";
		int fd = open(t.c_str(), O_WRONLY | O_CREAT | O_TRUNC, mode);
		if (fd < 0) return false;
		bool ok = write(fd, body.data(), body.size()) == (ssize_t)body.size();
		ok = fsync(fd) == 0 && ok;
		close(fd);
		if (!ok || rename(t.c_str(), p.c_str()) != 0) { unlink(t.c_str()); return false; }
		return true;
	}

	static void mkdirs(const std::string& p)
	{
		for (size_t at = 1; at <= p.size(); at++)
			if (at == p.size() || p[at] == '/') mkdir(p.substr(0, at).c_str(), 0755);
	}

	// the queue's lock (the server appends while a flush runs)
	struct Lock
	{
		int fd;
		explicit Lock(const std::string& d) { fd = open((d + "/queue.lock").c_str(), O_RDWR | O_CREAT, 0600); if (fd >= 0) flock(fd, LOCK_EX); }
		~Lock() { if (fd >= 0) { flock(fd, LOCK_UN); close(fd); } }
	};

	Store::Store(const std::string& dir) : d(dir) { mkdirs(d + "/cache"); }

	std::string Store::get(const std::string& k) const { return k.empty() ? "" : readAll(d + "/cache/" + k + ".json"); }

	void Store::put(const std::string& k, const std::string& body) { if (!k.empty()) writeAll(d + "/cache/" + k + ".json", body); }

	std::string Store::key() const
	{
		std::string p = d + "/key", k = readAll(p);
		if (k.size() >= 64) return k.substr(0, 64);
		unsigned char r[32] = {};
		int fd = open("/dev/urandom", O_RDONLY);
		if (fd >= 0) { if (read(fd, r, sizeof r) != (ssize_t)sizeof r) {} close(fd); }
		k = hexOf(r, sizeof r);
		writeAll(p, k, 0600);
		return k;
	}

	std::string Store::mac(const std::string& prev, const std::string& line) const
	{
		std::string k = key(), in = prev + "\n" + line;
		unsigned char out[EVP_MAX_MD_SIZE];
		unsigned n = 0;
		HMAC(EVP_sha256(), k.data(), (int)k.size(), (const unsigned char*)in.data(), in.size(), out, &n);
		return hexOf(out, n);
	}

	static std::string lineOf(const Entry& e)
	{
		return e.user + "\t" + std::to_string(e.ach) + "\t" + std::to_string(e.game) + "\t" + e.hash + "\t" +
			std::to_string(e.when) + "\t" + std::to_string(e.points);
	}

	static std::vector<Entry> readQueue(const std::string& text, const std::function<std::string(const std::string&, const std::string&)>& mac, bool* ok)
	{
		std::vector<Entry> es;
		std::istringstream in(text);
		std::string ln, prev;
		bool good = true;
		while (std::getline(in, ln))
		{
			if (ln.empty()) continue;
			size_t t = ln.rfind('\t');
			if (t == std::string::npos) { good = false; break; }
			std::string body = ln.substr(0, t), m = ln.substr(t + 1);
			if (mac(prev, body) != m) { good = false; break; }
			prev = m;
			std::vector<std::string> c;
			std::istringstream fs(body);
			for (std::string x; std::getline(fs, x, '\t');) c.push_back(x);
			if (c.size() < 6) { good = false; break; }
			Entry e;
			e.user = c[0]; e.ach = (uint32_t)strtoul(c[1].c_str(), nullptr, 10); e.game = (uint32_t)strtoul(c[2].c_str(), nullptr, 10);
			e.hash = c[3]; e.when = strtoll(c[4].c_str(), nullptr, 10); e.points = (uint32_t)strtoul(c[5].c_str(), nullptr, 10);
			es.push_back(e);
		}
		if (ok) *ok = good;
		return good ? es : std::vector<Entry>();
	}

	std::vector<Entry> Store::queue(bool* ok) const
	{
		return readQueue(readAll(d + "/queue.tsv"), [this](const std::string& p, const std::string& l) { return mac(p, l); }, ok);
	}

	size_t Store::pending() const { return queue().size(); }

	static std::string lastMac(const std::string& text)
	{
		size_t e = text.find_last_not_of('\n');
		if (e == std::string::npos) return "";
		size_t s = text.rfind('\n', e);
		std::string ln = text.substr(s == std::string::npos ? 0 : s + 1, e + 1 - (s == std::string::npos ? 0 : s + 1));
		size_t t = ln.rfind('\t');
		return t == std::string::npos ? "" : ln.substr(t + 1);
	}

	// what waits, for the menu (it has no HMAC): <dir>/pending.tsv, a line per unlock: game, achievement, when, account
	static void writePending(const std::string& d, const std::vector<Entry>& es)
	{
		std::string t;
		for (auto& e : es) t += std::to_string(e.game) + "\t" + std::to_string(e.ach) + "\t" + std::to_string(e.when) + "\t" + e.user + "\n";
		writeAll(d + "/pending.tsv", t);
	}

	bool Store::append(const Entry& e)
	{
		Lock l(d);
		std::string text = readAll(d + "/queue.tsv");
		bool ok = true;
		readQueue(text, [this](const std::string& p, const std::string& x) { return mac(p, x); }, &ok);
		if (!ok) return false;	// (a queue changed by hand: nothing more goes in it)
		std::string body = lineOf(e);
		if (!writeAll(d + "/queue.tsv", text + body + "\t" + mac(lastMac(text), body) + "\n")) return false;
		writePending(d, queue());
		return true;
	}

	bool Store::rewrite(const std::vector<Entry>& es)
	{
		std::string text, prev;
		for (auto& e : es)
		{
			std::string body = lineOf(e), m = mac(prev, body);
			text += body + "\t" + m + "\n";
			prev = m;
		}
		if (!writeAll(d + "/queue.tsv", text)) return false;
		writePending(d, es);
		return true;
	}

	void Store::log(const std::string& line) const
	{
		FILE* f = fopen((d + "/sent.log").c_str(), "a");
		if (!f) return;
		char ts[32];
		time_t t = time(nullptr);
		strftime(ts, sizeof ts, "%Y-%m-%d %H:%M:%S", localtime(&t));
		fprintf(f, "%s %s\n", ts, line.c_str());
		fclose(f);
	}

	// ---- answers -----------------------------------------------------------------------------------------------
	static std::string jstr(const std::string& s)
	{
		std::string o = "\"";
		for (unsigned char c : s)
		{
			if (c == '"' || c == '\\') { o += '\\'; o += (char)c; }
			else if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
			else o += (char)c;
		}
		return o + "\"";
	}

	// the game a hash is (the last startsession said it); 0 when not known
	static uint32_t gameOf(const Store& s, const std::string& hash)
	{
		std::string g = s.get("hashgame-" + safe(hash));
		return (uint32_t)strtoul(g.c_str(), nullptr, 10);
	}

	// an achievement's points in the kept set (achievementsets: Sets[].Achievements[]; patch: PatchData.Achievements[])
	static uint32_t pointsOf(const Store& s, const std::string& hash, uint32_t game, uint32_t ach)
	{
		std::vector<std::string> keys = { "achievementsets-m" + safe(hash), "patch-m" + safe(hash) };
		if (game) { keys.push_back("achievementsets-g" + std::to_string(game)); keys.push_back("patch-g" + std::to_string(game)); }
		for (auto& k : keys)
		{
			JPtr j = parseJson(s.get(k));
			if (!j) continue;
			std::vector<const JVal*> lists;
			if (const JVal* sets = j->get("Sets"); sets && sets->isArr())
				for (auto& st : sets->arr) if (const JVal* a = st->get("Achievements")) lists.push_back(a);
			if (const JVal* pd = j->get("PatchData")) if (const JVal* a = pd->get("Achievements")) lists.push_back(a);
			for (const JVal* a : lists)
				if (a->isArr())
					for (auto& x : a->arr) if ((uint32_t)x->num("ID") == ach) return (uint32_t)x->num("Points");
		}
		return 0;
	}

	static void unlocksOf(const JVal* j, const char* name, std::vector<std::pair<uint32_t, long long>>& out)
	{
		const JVal* a = j ? j->get(name) : nullptr;
		if (a && a->isArr()) for (auto& x : a->arr) out.push_back({ (uint32_t)x->num("ID"), (long long)x->num("When") });
	}

	static std::string unlockArray(const std::vector<std::pair<uint32_t, long long>>& v)
	{
		std::string o = "[";
		for (size_t i = 0; i < v.size(); i++)
			o += (i ? "," : "") + std::string("{\"ID\":") + std::to_string(v[i].first) + ",\"When\":" + std::to_string(v[i].second) + "}";
		return o + "]";
	}

	std::string withPending(const std::string& session, const std::vector<Entry>& pending, const std::string& user,
		uint32_t game, const std::string& hash, long long now)
	{
		JPtr j = parseJson(session);
		std::vector<std::pair<uint32_t, long long>> soft, hard;
		unlocksOf(j.get(), "Unlocks", soft);
		unlocksOf(j.get(), "HardcoreUnlocks", hard);
		std::set<uint32_t> have;
		for (auto& u : soft) have.insert(u.first);
		for (auto& u : hard) have.insert(u.first);
		for (auto& e : pending)
		{
			if (e.user != user || (e.game != game && (hash.empty() || e.hash != hash))) continue;
			if (have.insert(e.ach).second) soft.push_back({ e.ach, e.when });
		}
		return "{\"Success\":true,\"Unlocks\":" + unlockArray(soft) + ",\"HardcoreUnlocks\":" + unlockArray(hard) +
			",\"ServerNow\":" + std::to_string(now) + "}";
	}

	Reply offlineAnswer(Store& s, const Form& f, long long now)
	{
		const std::string r = f.kind(), user = f.get("u");
		if (r == "login2")
		{
			// the last login's answer (score, avatar), with the token the emulator has; none kept and a token given:
			// the account as it is (a token it can't check offline is checked at the next sync)
			std::string kept = s.get(cacheKey(f)), t = f.get("t");
			JPtr j = parseJson(kept);
			if (t.empty() && j) t = j->str("Token");
			if (user.empty() || t.empty()) return {};
			unsigned score = j ? (unsigned)j->num("Score") : 0, soft = j ? (unsigned)j->num("SoftcoreScore") : 0;
			for (auto& e : s.queue()) if (e.user == user) soft += e.points;
			return { 200, "{\"Success\":true,\"User\":" + jstr(j ? j->str("User", user) : user) + ",\"Token\":" + jstr(t) +
				",\"Score\":" + std::to_string(score) + ",\"SoftcoreScore\":" + std::to_string(soft) + ",\"Messages\":0" +
				(j && !j->str("AvatarUrl").empty() ? ",\"AvatarUrl\":" + jstr(j->str("AvatarUrl")) : "") + "}" };
		}
		if (r == "achievementsets" || r == "patch" || r == "gameid")
		{
			std::string kept = s.get(cacheKey(f));
			if (kept.empty()) return {};
			return { 200, kept };
		}
		if (r == "startsession")
		{
			uint32_t g = (uint32_t)strtoul(f.get("g").c_str(), nullptr, 10);
			if (!g) return {};
			if (!f.get("m").empty()) s.put("hashgame-" + safe(f.get("m")), std::to_string(g));
			return { 200, withPending(s.get(cacheKey(f)), s.queue(), user, g, f.get("m"), now) };
		}
		if (r == "awardachievement")
		{
			Entry e;
			e.user = user; e.hash = f.get("m"); e.when = now;
			e.ach = (uint32_t)strtoul(f.get("a").c_str(), nullptr, 10);
			e.game = gameOf(s, e.hash);
			if (!e.ach || user.empty()) return {};
			e.points = pointsOf(s, e.hash, e.game, e.ach);
			bool known = false;
			auto q = s.queue();
			for (auto& x : q) if (x.user == user && x.ach == e.ach) known = true;
			if (!known && s.append(e)) s.log("queued " + std::to_string(e.ach) + " game " + std::to_string(e.game) + " (" + user + ")");
			// the score as it will be: the last login's, and the queue's points on the softcore one
			JPtr j = parseJson(s.get("login2-" + safe(user)));
			unsigned score = j ? (unsigned)j->num("Score") : 0, soft = j ? (unsigned)j->num("SoftcoreScore") : 0;
			for (auto& x : s.queue()) if (x.user == user) soft += x.points;
			return { 200, "{\"Success\":true,\"Score\":" + std::to_string(score) + ",\"SoftcoreScore\":" + std::to_string(soft) +
				",\"AchievementID\":" + std::to_string(e.ach) + "}" };
		}
		if (r == "ping") return { 200, "{\"Success\":true}" };
		if (r == "submitlbentry") return { 200, "{\"Success\":false,\"Error\":\"Offline: leaderboard scores need a connection.\"}" };
		return {};
	}

	void keepAnswer(Store& s, const Form& f, const Reply& r)
	{
		if (r.status != 200) return;
		JPtr ok = parseJson(r.body);
		if (!ok || !ok->flag("Success")) return;	// (as JSON: the site's spacing isn't a promise)
		const std::string k = f.kind();
		if (k == "startsession" && !f.get("m").empty()) s.put("hashgame-" + safe(f.get("m")), safe(f.get("g")));
		if (!cacheKey(f).empty()) { s.put(cacheKey(f), r.body); return; }
		if (k == "awardachievement")
		{
			// the kept session learns the unlock: an offline start later doesn't pop it up again
			uint32_t g = gameOf(s, f.get("m"));
			if (!g) return;
			std::string key = "startsession-" + safe(f.get("u")) + "-" + std::to_string(g);
			JPtr j = parseJson(s.get(key));
			if (!j) return;
			std::vector<std::pair<uint32_t, long long>> soft, hard;
			unlocksOf(j.get(), "Unlocks", soft);
			unlocksOf(j.get(), "HardcoreUnlocks", hard);
			uint32_t a = (uint32_t)strtoul(f.get("a").c_str(), nullptr, 10);
			long long now = (long long)time(nullptr);
			auto has = [a](const std::vector<std::pair<uint32_t, long long>>& v) { for (auto& x : v) if (x.first == a) return true; return false; };
			if (!has(soft)) soft.push_back({ a, now });
			if (f.get("h") == "1" && !has(hard)) hard.push_back({ a, now });
			s.put(key, "{\"Success\":true,\"Unlocks\":" + unlockArray(soft) + ",\"HardcoreUnlocks\":" + unlockArray(hard) +
				",\"ServerNow\":" + std::to_string((long long)j->num("ServerNow")) + "}");
		}
	}

	// ---- back online -------------------------------------------------------------------------------------------
	FlushResult flush(Store& s, const Post& post, const std::string& user, const std::string& token, long long now,
		const std::string& ua)
	{
		FlushResult res;
		// one flush at a time (the menu's and the server's): the other one has it in hand
		int lk = open((s.path() + "/flush.lock").c_str(), O_RDWR | O_CREAT, 0600);
		if (lk < 0 || flock(lk, LOCK_EX | LOCK_NB) != 0) { if (lk >= 0) close(lk); res.error = "busy"; res.kept = (int)s.pending(); return res; }
		struct Unlock { int fd; ~Unlock() { flock(fd, LOCK_UN); close(fd); } } unlock{ lk };
		bool ok = true;
		std::vector<Entry> q = s.queue(&ok);
		if (!ok) { res.tampered = true; res.error = "the queue was changed outside BananaOS: not sent"; s.log("not sent: " + res.error); return res; }
		std::set<size_t> done;	// sent or dropped, by place in q
		for (size_t i = 0; i < q.size(); i++)
		{
			const Entry& e = q[i];
			if (now - e.when > MAX_AGE)
			{
				done.insert(i); res.dropped++;
				s.log("dropped " + std::to_string(e.ach) + ": unlocked more than 7 days ago");
				continue;
			}
			if (e.user != user || token.empty()) { res.kept++; continue; }	// (another account's: when it's back)
			uint32_t since = (uint32_t)std::max<long long>(1, now - e.when);
			Form f;
			f.set("r", "awardachievement"); f.set("u", user); f.set("t", token);
			f.set("a", std::to_string(e.ach)); f.set("h", "0");
			if (!e.hash.empty()) f.set("m", e.hash);
			f.set("o", std::to_string(since));
			f.set("v", awardSignature(e.ach, user, false, since));
			Reply r = post(f.encode(), ua);
			JPtr j = parseJson(r.body);
			bool success = r.status == 200 && j && j->flag("Success");
			std::string err = j ? j->str("Error") : "";
			if (success || err.compare(0, 16, "User already has") == 0)
			{
				done.insert(i); res.sent++;
				s.log("sent " + std::to_string(e.ach) + " (unlocked " + std::to_string(since) + " s before)");
				keepAnswer(s, f, { 200, "{\"Success\":true}" });
				continue;
			}
			if (r.status == 200 && j && !err.empty() && err.find("oken") == std::string::npos)
			{
				// the site said no for this one (not the account's token): it won't say yes later either
				done.insert(i); res.dropped++;
				s.log("refused " + std::to_string(e.ach) + ": " + err);
				continue;
			}
			// not reached, a server error or the token: this one and the rest wait for the next time
			res.error = r.status == 0 ? "no connection" : !err.empty() ? err : "HTTP " + std::to_string(r.status);
			break;
		}
		// the queue without what went (under the lock: an unlock queued meanwhile stays)
		{
			Lock l(s.path());
			std::vector<Entry> now2 = s.queue(), left;
			for (auto& e : now2)
			{
				bool gone = false;
				for (size_t i : done) if (q[i].user == e.user && q[i].ach == e.ach && q[i].when == e.when) gone = true;
				if (!gone) left.push_back(e);
			}
			if (!done.empty()) s.rewrite(left);
			res.kept = (int)left.size();
		}
		return res;
	}

	Account account(const std::string& accountsConf)
	{
		Account a;
		std::ifstream in(accountsConf);
		for (std::string ln; std::getline(in, ln);)
		{
			if (ln.compare(0, 8, "ra_user=") == 0 && a.user.empty()) a.user = ln.substr(8);
			else if (ln.compare(0, 19, "ra_retroarch_token=") == 0 && a.token.empty()) a.token = ln.substr(19);
		}
		return a;
	}

	bool haveRoute(const std::string& routeFile)
	{
		std::ifstream in(routeFile);
		std::string ln;
		std::getline(in, ln);	// (the header)
		while (std::getline(in, ln))
		{
			std::istringstream ss(ln);
			std::string ifc, dest;
			ss >> ifc >> dest;
			if (dest == "00000000" && ifc != "lo") return true;
		}
		return false;
	}
}
