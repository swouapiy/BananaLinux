// banana-raproxy: offline RetroAchievements (ra_offline.h)
//   banana-raproxy serve [port [pid]]  the server on 127.0.0.1 (47695) the emulators are pointed at (run-retroarch,
//                                 run-bananafront), until SIGTERM or <pid> is gone; it sends the queue as soon as the
//                                 site answers
//   banana-raproxy flush          the queue to the site (banana-ui, once Wi-Fi is on): "sent N kept N dropped N"
//   banana-raproxy status         how many unlocks wait
// BANANA_RA_URL: the site's dorequest.php (the tests' stand-in); BANANA_RA_OFFLINE_DIR: the folder;
// BANANA_ACCOUNTS: accounts.conf; BANANA_ROUTE: /proc/net/route (the tests' "offline")
#include "ra_offline.h"
#include "settings_curl.h"
#include <arpa/inet.h>
#include <atomic>
#include <csignal>
#include <cerrno>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <mutex>
#include <netinet/in.h>
#include <poll.h>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

using namespace banana;
using namespace banana::raoff;

static const char* SITE = "https://retroachievements.org/dorequest.php";

static std::string siteUrl()
{
	const char* u = getenv("BANANA_RA_URL");
	return u && *u ? u : SITE;
}

static std::string env(const char* k, const char* def)
{
	const char* v = getenv(k);
	return v && *v ? v : def;
}

// the site can be asked: a default route (a stand-in on this machine always can)
static bool routeUp()
{
	std::string u = siteUrl();
	if (u.find("://127.0.0.1") != std::string::npos || u.find("://localhost") != std::string::npos)
		return env("BANANA_ROUTE", "") != "none";
	return haveRoute(env("BANANA_ROUTE", "/proc/net/route"));
}

static void logf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
static void logf(const char* fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	fprintf(stderr, "banana-raproxy: ");
	vfprintf(stderr, fmt, ap);
	fprintf(stderr, "\n");
	va_end(ap);
}

// POST to the site: its status (0: not reached) and body
static Reply sitePost(const std::string& body, const std::string& ua)
{
	if (!routeUp()) return {};
	static Curl cu;
	static bool loaded = cu.load();
	if (!loaded) return {};
	void* h = cu.init();
	if (!h) return {};
	enum { WRITEDATA = 10001, URL = 10002, POSTFIELDS = 10015, USERAGENT = 10018, WRITEFUNCTION = 20011, TIMEOUT = 13,
		CONNECTTIMEOUT = 78, NOSIGNAL = 99, RESPONSE_CODE = 0x200002 };
	Reply r;
	std::string url = siteUrl();
	cu.setopt(h, URL, url.c_str());
	cu.setopt(h, POSTFIELDS, body.c_str());
	cu.setopt(h, USERAGENT, ua.empty() ? "BananaOS rcheevos" : ua.c_str());
	cu.setopt(h, NOSIGNAL, 1L);
	cu.setopt(h, CONNECTTIMEOUT, 5L);
	cu.setopt(h, TIMEOUT, 20L);
	cu.setopt(h, WRITEFUNCTION, onBody);
	cu.setopt(h, WRITEDATA, &r.body);
	long status = 0;
	if (cu.perform(h) == 0) cu.getinfo(h, RESPONSE_CODE, &status);
	cu.cleanup(h);
	r.status = (int)status;
	return r;
}

static FlushResult doFlush(Store& s, const std::string& ua)
{
	Account a = account(env("BANANA_ACCOUNTS", "/data/banana/accounts.conf"));
	// (sent from the menu: as the emulator that unlocked them, the User-Agent the server saw last)
	std::string u = ua.empty() ? s.get("user-agent") : ua;
	return flush(s, sitePost, a.user, a.token, (long long)time(nullptr), u.empty() ? "BananaOS rcheevos" : u);
}

// ---- the server ----------------------------------------------------------------------------------------------------
static std::mutex flushing;
static std::atomic<bool> stop{ false };

static void respond(int fd, int status, const std::string& body)
{
	const char* why = status == 200 ? "OK" : status == 404 ? "Not Found" : status == 400 ? "Bad Request" : "Service Unavailable";
	std::string h = "HTTP/1.1 " + std::to_string(status) + " " + why + "\r\nContent-Type: application/json\r\nContent-Length: " +
		std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n";
	std::string all = h + body;
	size_t at = 0;
	while (at < all.size())
	{
		ssize_t n = send(fd, all.data() + at, all.size() - at, MSG_NOSIGNAL);
		if (n <= 0) break;
		at += (size_t)n;
	}
}

// a request: its headers up to the blank line, then Content-Length bytes (10 s at most, 1 MB at most)
static bool readRequest(int fd, std::string& head, std::string& body)
{
	std::string buf;
	char b[4096];
	size_t end = std::string::npos, want = 0;
	time_t until = time(nullptr) + 10;
	while (time(nullptr) < until && buf.size() < (1 << 20))
	{
		pollfd p = { fd, POLLIN, 0 };
		if (poll(&p, 1, 1000) <= 0) continue;
		ssize_t n = recv(fd, b, sizeof b, 0);
		if (n <= 0) break;
		buf.append(b, (size_t)n);
		if (end == std::string::npos && (end = buf.find("\r\n\r\n")) != std::string::npos)
		{
			head = buf.substr(0, end);
			std::string low = head;
			for (auto& c : low) c = (char)tolower((unsigned char)c);
			size_t cl = low.find("\r\ncontent-length:");
			want = cl == std::string::npos ? 0 : strtoul(low.c_str() + cl + 17, nullptr, 10);
		}
		if (end != std::string::npos && buf.size() >= end + 4 + want) { body = buf.substr(end + 4, want); return true; }
	}
	return false;
}

static std::string header(const std::string& head, const char* name)
{
	std::string low = head, n = std::string("\r\n") + name + ":";
	for (auto& c : low) c = (char)tolower((unsigned char)c);
	size_t at = low.find(n);
	if (at == std::string::npos) return "";
	at += n.size();
	size_t e = head.find("\r\n", at);
	std::string v = head.substr(at, e == std::string::npos ? std::string::npos : e - at);
	while (!v.empty() && v[0] == ' ') v.erase(0, 1);
	return v;
}

static void serveOne(int fd, Store* s)
{
	std::string head, body;
	if (!readRequest(fd, head, body)) { close(fd); return; }
	std::string line = head.substr(0, head.find("\r\n")), ua = header(head, "user-agent");
	// (rcheevos posts its form to /dorequest.php; a GET's form is in its query)
	if (line.compare(0, 4, "GET ") == 0)
	{
		size_t q = line.find('?'), sp = line.rfind(' ');
		if (q != std::string::npos && sp != std::string::npos && sp > q) body = line.substr(q + 1, sp - q - 1);
	}
	if (line.find("/dorequest.php") == std::string::npos) { respond(fd, 404, "{\"Success\":false,\"Error\":\"Not here\"}"); close(fd); return; }
	Form f = parseForm(body);
	const std::string r = f.kind();
	if (!ua.empty() && ua != s->get("user-agent")) s->put("user-agent", ua);
	Reply rep = sitePost(body, ua);
	bool online = rep.status != 0 && rep.status < 500;
	if (online)
	{
		keepAnswer(*s, f, rep);
		respond(fd, rep.status, rep.body);
		logf("%s: the site's answer (%d)", r.c_str(), rep.status);
	}
	else
	{
		Reply off = offlineAnswer(*s, f, (long long)time(nullptr));
		if (off.status) respond(fd, off.status, off.body);
		else respond(fd, 503, "{\"Success\":false,\"Error\":\"Offline, and nothing kept for this\"}");
		logf("%s: offline, %s", r.c_str(), off.status ? "answered from the card" : "nothing kept (503)");
	}
	close(fd);
	// the site answers: what waits goes now (one flush at a time, after the emulator has its answer)
	if (online && s->pending() && flushing.try_lock())
	{
		FlushResult fr = doFlush(*s, ua);
		flushing.unlock();
		logf("queue: sent %d kept %d dropped %d%s%s", fr.sent, fr.kept, fr.dropped, fr.error.empty() ? "" : ": ", fr.error.c_str());
	}
}

// watch: the launcher's process (or the emulator it became): the server leaves with it, whatever ended the game
static int serve(int port, pid_t watch)
{
	int ls = socket(AF_INET, SOCK_STREAM, 0);
	int one = 1;
	setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
	sockaddr_in a = {};
	a.sin_family = AF_INET;
	a.sin_port = htons((uint16_t)port);
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	// (the last game's server may still be leaving: a second to let go of the port)
	bool bound = false;
	for (int i = 0; i < 20 && !(bound = bind(ls, (sockaddr*)&a, sizeof a) == 0); i++) usleep(50000);
	if (!bound || listen(ls, 16) != 0) { logf("can't listen on 127.0.0.1:%d: %s", port, strerror(errno)); return 1; }
	signal(SIGPIPE, SIG_IGN);
	struct sigaction sa = {};
	sa.sa_handler = [](int) { stop = true; };
	sigaction(SIGTERM, &sa, nullptr);
	sigaction(SIGINT, &sa, nullptr);
	static Store s(dir());
	logf("on 127.0.0.1:%d (%zu waiting)", port, s.pending());
	printf("ready\n");
	fflush(stdout);
	while (!stop)
	{
		if (watch > 0 && kill(watch, 0) != 0 && errno == ESRCH) { logf("the game is over (%d gone)", (int)watch); break; }
		pollfd p = { ls, POLLIN, 0 };
		if (poll(&p, 1, 500) <= 0) continue;
		int fd = accept(ls, nullptr, nullptr);
		if (fd < 0) continue;
		std::thread(serveOne, fd, &s).detach();
	}
	close(ls);
	return 0;
}

int main(int argc, char** argv)
{
	std::string cmd = argc > 1 ? argv[1] : "";
	if (cmd == "serve") return serve(argc > 2 ? atoi(argv[2]) : PORT, argc > 3 ? (pid_t)atoi(argv[3]) : 0);
	if (cmd == "status") { Store s(dir()); bool ok = true; size_t n = s.queue(&ok).size(); printf("%zu%s\n", n, ok ? "" : " tampered"); return 0; }
	if (cmd == "flush")
	{
		Store s(dir());
		if (!s.pending()) { printf("sent 0 kept 0 dropped 0\n"); return 0; }
		FlushResult r = doFlush(s, "");
		printf("sent %d kept %d dropped %d%s%s\n", r.sent, r.kept, r.dropped, r.error.empty() ? "" : " error ", r.error.c_str());
		return r.error.empty() && !r.tampered ? 0 : 1;
	}
	fprintf(stderr, "usage: banana-raproxy serve [port [pid]] | flush | status\n");
	return 2;
}
