#pragma once
// Offline RetroAchievements (Settings > RetroAchievements > Offline achievements): banana-raproxy, a server on
// 127.0.0.1 that RetroArch and BananaFront talk to instead of retroachievements.org (cheevos_custom_host).
// - Online: every request goes on to the site as it came; the answers a game's start needs are kept on the card
//   (login2, achievementsets / gameid / patch, startsession), and an unlock the site accepts goes into the kept session.
// - Offline (no default route, or the site can't be reached): those answers come from the card, so the emulator loads
//   the game's achievements and shows its usual pop-ups. An unlock goes into the queue (softcore: hardcore needs the
//   site), the queue's unlocks are in the next offline session's list, and the emulator is told it was accepted.
// - Back online: the queue goes to the site oldest first, each unlock with its age (awardachievement's o, the
//   seconds since it happened, signed as rcheevos signs it). Unlocks older than MAX_AGE are dropped.
// - The queue is a chain: each line's HMAC covers the line before it, with a key only this program reads. A queue
//   changed by hand isn't sent.
// - Leaderboards and rich presence need the site: offline, a score isn't kept and the ping is answered with nothing.
// All of it in one folder (DIR, BANANA_RA_OFFLINE_DIR for the tests); pending.tsv there is the queue for the menu
// (game, achievement, when, account a line), which has no HMAC to read the queue itself.
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace banana::raoff
{
	extern const char* const DIR;	// /data/banana/ra-offline
	constexpr long long MAX_AGE = 7 * 24 * 3600;	// queued unlocks older than this are dropped, not sent
	constexpr int PORT = 47695;

	// the folder (BANANA_RA_OFFLINE_DIR or DIR)
	std::string dir();

	// a request's form (application/x-www-form-urlencoded), decoded; its r= is kind()
	struct Form
	{
		std::vector<std::pair<std::string, std::string>> fields;
		std::string get(const std::string& k) const;
		std::string kind() const { return get("r"); }
		std::string encode() const;
		void set(const std::string& k, const std::string& v);
	};
	Form parseForm(const std::string& body);
	std::string urlDecode(const std::string& s);
	std::string urlEncode(const std::string& s);

	// the name a kept answer has on the card ("" when the request's answer isn't kept): its kind and what it's for
	// (the account for login2, the game's id or hash for the others), never the token
	std::string cacheKey(const Form& f);

	// awardachievement's v, as rcheevos computes it: md5(id user hardcore[ id seconds]) in hex
	std::string awardSignature(uint32_t ach, const std::string& user, bool hardcore, uint32_t secondsSince);

	// a queued unlock
	struct Entry
	{
		std::string user, hash;
		uint32_t ach = 0, game = 0, points = 0;
		long long when = 0;
	};

	// what the server's site answered: its HTTP status (0: not reached) and body
	struct Reply { int status = 0; std::string body; };
	// POST body (form) to the site; ua: the emulator's User-Agent
	typedef std::function<Reply(const std::string& body, const std::string& ua)> Post;

	class Store
	{
	public:
		explicit Store(const std::string& dir);
		std::string get(const std::string& key) const;	// "" when not kept
		void put(const std::string& key, const std::string& body);
		// the queue, oldest first; ok false when the chain doesn't hold (changed by hand): nothing is sent then
		std::vector<Entry> queue(bool* ok = nullptr) const;
		bool append(const Entry& e);
		bool rewrite(const std::vector<Entry>& es);	// the queue as es (after a flush)
		size_t pending() const;					// how many wait (0 when the chain is broken)
		void log(const std::string& line) const;	// <dir>/sent.log, a line with the time
		const std::string& path() const { return d; }
	private:
		std::string d;
		std::string key() const;	// the HMAC key, made once (mode 600)
		std::string mac(const std::string& prev, const std::string& line) const;
	};

	// the answer for a request the site couldn't take, from what the card keeps; status 0: none (the emulator is told
	// the site is down, 503)
	Reply offlineAnswer(Store& s, const Form& f, long long now);
	// the answer the site gave, kept when it's one a start needs; an accepted unlock goes into the kept session
	void keepAnswer(Store& s, const Form& f, const Reply& r);
	// a startsession answer with the queued unlocks of that game (and account) in its Unlocks, ServerNow = now
	std::string withPending(const std::string& session, const std::vector<Entry>& pending, const std::string& user,
		uint32_t game, const std::string& hash, long long now);

	struct FlushResult { int sent = 0, kept = 0, dropped = 0; bool tampered = false; std::string error; };
	// the queue to the site, oldest first; stops at the first unlock the site couldn't be reached for (kept with the
	// rest). token: the account's (accounts.conf's ra_retroarch_token)
	FlushResult flush(Store& s, const Post& post, const std::string& user, const std::string& token, long long now,
		const std::string& ua);

	// the account RetroArch uses (accounts.conf: ra_user, ra_retroarch_token)
	struct Account { std::string user, token; };
	Account account(const std::string& accountsConf = "/data/banana/accounts.conf");

	// a default route that isn't the loopback's (/proc/net/route): false is offline for sure, without asking the site
	bool haveRoute(const std::string& routeFile = "/proc/net/route");
}
