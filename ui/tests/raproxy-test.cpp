// offline RetroAchievements (ra_offline.h): what is kept, answered offline, queued and sent, with the site a stand-in
//   tests/raproxy-test <out dir>
#include "ra_offline.h"
#include "json.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace banana;
using namespace banana::raoff;

static int fails = 0;
#define CHECK(c, what) do { if (c) fprintf(stderr, "PASS %s\n", what); else { fprintf(stderr, "FAIL %s (line %d)\n", what, __LINE__); fails++; } } while (0)

static std::string slurp(const std::string& p) { std::ifstream in(p); std::stringstream ss; ss << in.rdbuf(); return ss.str(); }
static void spit(const std::string& p, const std::string& s) { std::ofstream(p) << s; }

static Form form(const std::string& s) { return parseForm(s); }

int main(int argc, char** argv)
{
	std::string out = argc > 1 ? argv[1] : "/tmp";
	std::string d = out + "/raproxy";
	if (system(("rm -rf '" + d + "'").c_str())) {}
	Store s(d);
	const long long T0 = 1766300000;	// (a time: 2025-12-21)

	// ---- the form and the signature ----
	Form f = form("r=login2&u=banana&t=TOK%2B1&x=a+b");
	CHECK(f.kind() == "login2" && f.get("t") == "TOK+1" && f.get("x") == "a b", "a form decoded (%2B, +)");
	CHECK(parseForm(f.encode()).get("t") == "TOK+1", "a form encoded and decoded back");
	CHECK(awardSignature(12345, "banana", false, 0) == "ec96ed45720013eb6a40d45d7804feea", "awardachievement's v as rcheevos signs it");
	CHECK(awardSignature(12345, "banana", false, 3600) == "8ee2470be9c54a7e43148260139fc097", "v with the unlock's age (o)");
	CHECK(cacheKey(form("r=login2&u=banana&t=SECRET")) == "login2-banana", "a login kept by account, not by token");
	CHECK(cacheKey(form("r=achievementsets&u=banana&t=x&m=abcdef")) == "achievementsets-mabcdef", "a set kept by its hash");
	CHECK(cacheKey(form("r=startsession&u=banana&t=x&g=42&h=0&m=abcdef")) == "startsession-banana-42", "a session kept by account and game");
	CHECK(cacheKey(form("r=awardachievement&u=banana&a=1")).empty(), "an unlock isn't an answer kept");
	CHECK(cacheKey(form("r=login2&u=../../etc&t=x")) == "login2-______etc", "an account's name can't leave the folder");

	// ---- online: the answers a start needs are kept ----
	keepAnswer(s, form("r=login2&u=banana&t=TOK"), { 200, "{\"Success\":true,\"User\":\"banana\",\"Token\":\"TOK\",\"Score\":100,\"SoftcoreScore\":50,\"Messages\":0,\"AvatarUrl\":\"https://x/UserPic/banana.png\"}" });
	keepAnswer(s, form("r=achievementsets&u=banana&t=TOK&m=abcdef"), { 200,
		"{\"Success\":true,\"GameId\":42,\"Title\":\"Test\",\"Sets\":[{\"Achievements\":[{\"ID\":1001,\"Points\":5},{\"ID\":1002,\"Points\":10},{\"ID\":1003,\"Points\":25}]}]}" });
	keepAnswer(s, form("r=startsession&u=banana&t=TOK&g=42&h=0&m=abcdef"), { 200, "{\"Success\":true,\"Unlocks\":[{\"ID\":1001,\"When\":1700000000}],\"HardcoreUnlocks\":[],\"ServerNow\":1766000000}" });
	keepAnswer(s, form("r=gameid&m=zzz"), { 200, "{\"Success\":false,\"Error\":\"no\"}" });
	CHECK(!s.get("login2-banana").empty() && !s.get("achievementsets-mabcdef").empty() && !s.get("startsession-banana-42").empty(), "login, set and session kept online");
	CHECK(s.get("gameid-zzz").empty(), "a failed answer isn't kept");
	CHECK(slurp(d + "/cache/login2-banana.json").find("TOK") != std::string::npos, "(the login's own answer, its token as the site gave it)");

	// an unlock the site accepted: the kept session has it (an offline start won't pop it up again)
	keepAnswer(s, form("r=awardachievement&u=banana&t=TOK&a=1002&h=0&m=abcdef"), { 200, "{\"Success\":true,\"AchievementID\":1002}" });
	CHECK(slurp(d + "/cache/startsession-banana-42.json").find("\"ID\":1002") != std::string::npos, "an online unlock goes into the kept session");

	// ---- offline ----
	Reply r = offlineAnswer(s, form("r=login2&u=banana&t=TOK"), T0);
	JPtr j = parseJson(r.body);
	CHECK(r.status == 200 && j && j->flag("Success") && j->str("Token") == "TOK" && j->num("Score") == 100, "offline login: the kept one");
	r = offlineAnswer(s, form("r=login2&u=other&t=TOK2"), T0);
	j = parseJson(r.body);
	CHECK(r.status == 200 && j && j->str("User") == "other" && j->str("Token") == "TOK2", "offline login never made online: the account as given");
	CHECK(offlineAnswer(s, form("r=login2&u=other&p=password"), T0).status == 0, "offline login with a password and nothing kept: no answer");
	r = offlineAnswer(s, form("r=achievementsets&u=banana&t=TOK&m=abcdef"), T0);
	CHECK(r.status == 200 && r.body.find("\"GameId\":42") != std::string::npos, "offline: the kept set");
	CHECK(offlineAnswer(s, form("r=achievementsets&u=banana&t=TOK&m=unknown"), T0).status == 0, "offline: a game never opened online has no set");

	r = offlineAnswer(s, form("r=startsession&u=banana&t=TOK&g=42&h=0&m=abcdef"), T0);
	j = parseJson(r.body);
	CHECK(r.status == 200 && j && j->get("Unlocks") && j->get("Unlocks")->arr.size() == 2 && (long long)j->num("ServerNow") == T0, "offline session: the kept unlocks, ServerNow now");

	r = offlineAnswer(s, form("r=awardachievement&u=banana&t=TOK&a=1003&h=1&m=abcdef&v=x"), T0 + 10);
	j = parseJson(r.body);
	CHECK(r.status == 200 && j && j->flag("Success") && j->num("AchievementID") == 1003, "offline unlock: accepted");
	CHECK(j && j->num("SoftcoreScore") == 75 && j->num("Score") == 100, "offline unlock: its points on the softcore score (50 + 25)");
	std::vector<Entry> q = s.queue();
	CHECK(q.size() == 1 && q[0].ach == 1003 && q[0].game == 42 && q[0].when == T0 + 10 && q[0].points == 25, "offline unlock: queued with its game, time and points");
	offlineAnswer(s, form("r=awardachievement&u=banana&t=TOK&a=1003&h=0&m=abcdef"), T0 + 20);
	CHECK(s.queue().size() == 1, "the same unlock twice: queued once");
	CHECK(slurp(d + "/pending.tsv") == "42\t1003\t" + std::to_string(T0 + 10) + "\tbanana\n", "pending.tsv for the menu");

	r = offlineAnswer(s, form("r=startsession&u=banana&t=TOK&g=42&h=0&m=abcdef"), T0 + 30);
	CHECK(r.body.find("{\"ID\":1003,\"When\":" + std::to_string(T0 + 10) + "}") != std::string::npos, "the next offline session has the queued unlock");
	r = offlineAnswer(s, form("r=login2&u=banana&t=TOK"), T0);
	CHECK(parseJson(r.body)->num("SoftcoreScore") == 75, "the offline login's score counts the queue");
	r = offlineAnswer(s, form("r=startsession&u=banana&t=TOK&g=77&h=0&m=new"), T0);
	j = parseJson(r.body);
	CHECK(r.status == 200 && j && j->get("Unlocks")->arr.empty(), "offline session never made online: none unlocked");
	CHECK(offlineAnswer(s, form("r=ping&u=banana&g=42"), T0).body == "{\"Success\":true}", "offline ping: answered");
	r = offlineAnswer(s, form("r=submitlbentry&u=banana&i=5&s=100"), T0);
	CHECK(r.status == 200 && r.body.find("\"Success\":false") != std::string::npos, "offline leaderboard score: refused (not kept)");
	CHECK(offlineAnswer(s, form("r=somethingelse"), T0).status == 0, "an unknown request offline: no answer");

	// ---- back online ----
	// another unlock, then one 8 days old
	offlineAnswer(s, form("r=awardachievement&u=banana&t=TOK&a=1001&h=0&m=abcdef"), T0 + 40);
	s.rewrite([&] { auto v = s.queue(); Entry old = v[0]; old.ach = 999; old.when = T0 - 8 * 24 * 3600; v.insert(v.begin(), old); return v; }());
	CHECK(s.queue().size() == 3, "three queued (one 8 days old)");
	std::vector<Form> sent;
	auto site = [&](const std::string& body, const std::string& ua) -> Reply
	{
		(void)ua;
		Form x = parseForm(body);
		sent.push_back(x);
		if (x.get("a") == "1001") return { 200, "{\"Success\":false,\"Error\":\"User already has this achievement unlocked.\"}" };
		return { 200, "{\"Success\":true,\"AchievementID\":" + x.get("a") + "}" };
	};
	FlushResult fr = flush(s, site, "banana", "TOK", T0 + 3610, "RetroArch/1.22.2");
	CHECK(fr.sent == 2 && fr.dropped == 1 && fr.kept == 0 && fr.error.empty(), "flush: two sent (one the site had), the 8-day-old one dropped");
	CHECK(sent.size() == 2 && sent[0].get("a") == "1003" && sent[0].get("o") == "3600" && sent[0].get("h") == "0" && sent[0].get("m") == "abcdef"
		&& sent[0].get("t") == "TOK", "flush: oldest first, its age in o, softcore, the game's hash");
	CHECK(!sent.empty() && sent[0].get("v") == awardSignature(1003, "banana", false, 3600), "flush: signed with its age");
	CHECK(s.queue().empty() && slurp(d + "/pending.tsv").empty(), "flush: the queue empty after");
	CHECK(slurp(d + "/sent.log").find("dropped 999") != std::string::npos, "sent.log says what was dropped");

	// not reached: kept for the next time
	offlineAnswer(s, form("r=awardachievement&u=banana&t=TOK&a=1002&h=0&m=abcdef"), T0 + 50);
	offlineAnswer(s, form("r=awardachievement&u=banana&t=TOK&a=1005&h=0&m=abcdef"), T0 + 60);
	fr = flush(s, [](const std::string&, const std::string&) { return Reply{}; }, "banana", "TOK", T0 + 100, "");
	CHECK(fr.sent == 0 && fr.kept == 2 && fr.error == "no connection", "flush offline: all kept");
	fr = flush(s, [](const std::string&, const std::string&) { return Reply{ 200, "{\"Success\":false,\"Error\":\"Invalid token\"}" }; }, "banana", "TOK", T0 + 100, "");
	CHECK(fr.sent == 0 && fr.kept == 2 && !fr.error.empty(), "flush with a token the site refuses: all kept");
	fr = flush(s, site, "someoneelse", "TOK", T0 + 100, "");
	CHECK(fr.sent == 0 && fr.kept == 2, "flush for another account: this one's kept");

	// ---- a queue changed by hand ----
	std::string qt = slurp(d + "/queue.tsv");
	size_t at = qt.find("\t1005\t");
	qt.replace(at, 6, "\t1006\t");
	spit(d + "/queue.tsv", qt);
	bool ok = true;
	s.queue(&ok);
	CHECK(!ok && s.pending() == 0, "a queue changed by hand: the chain doesn't hold");
	sent.clear();
	fr = flush(s, site, "banana", "TOK", T0 + 100, "");
	CHECK(fr.tampered && sent.empty(), "a queue changed by hand isn't sent");
	CHECK(!s.append(Entry{ "banana", "abcdef", 1007, 42, 0, T0 }), "nothing more goes into a queue changed by hand");

	// ---- the account, the route ----
	spit(d + "/accounts.conf", "ra_user=banana\nra_password=x\nra_retroarch_token=TOK\n");
	Account a = account(d + "/accounts.conf");
	CHECK(a.user == "banana" && a.token == "TOK", "the account from accounts.conf");
	spit(d + "/route-up", "Iface\tDestination\tGateway\nwlan0\t00000000\t0101A8C0\nwlan0\t0001A8C0\t00000000\n");
	spit(d + "/route-down", "Iface\tDestination\tGateway\nusb0\t0002A8C0\t00000000\n");
	CHECK(haveRoute(d + "/route-up") && !haveRoute(d + "/route-down") && !haveRoute(d + "/none"), "a default route says online");

	fprintf(stderr, "%s\n", fails ? "raproxy-test: FAILED" : "raproxy-test: all checks passed");
	return fails ? 1 : 0;
}
