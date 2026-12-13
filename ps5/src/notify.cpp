// PSSwanStation - the console's own notifications (notify.h).
// SPDX-FileCopyrightText: 2026 Press5elect
// SPDX-License-Identifier: GPL-3.0-or-later
//
// From Crux2 (frontend/ps5_notify.cpp, "Crux2 by Press5elect",
// GPL-3.0-or-later), from Porpoise 1679c95 (src/porpoise_notify.cpp). The rich
// notification's JSON, the sounds, the channels, the pacing and the relay
// through the payload loader follow PS5SX2 (ps5/coreorbis/orbis-shims/
// ProsperoNotify.cpp, GPL-3.0-or-later), whose notes record what was seen on a
// console: only notifications kept in the list show; "psfx_trophy_toast" and
// "psfx_platinum_trophy_toast" play the trophy sounds; one sent in a game's
// first seconds loses its picture; the icon may be an https address. The
// JSON's layout is the payload SDK's notify sample.
//
// libSceNotification is not imported (a title that imports what the console
// does not give it does not start): it is loaded while the title runs, as
// sinden_ps5.cpp loads libSceUsbd.
#include "notify.h"
#include "fe.h"

#include <arpa/inet.h>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <deque>
#include <fcntl.h>
#include <mutex>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>

#if defined(SWANSTATION_PS5)
extern "C" {
int sceKernelLoadStartModule(const char *path, size_t args, const void *argp, uint32_t flags, void *opt, int *res);
int sceKernelDlsym(int handle, const char *symbol, void **addrp);
}
#endif

namespace fe::notify
{
namespace
{
struct Toast
{
	bool rich = false;
	std::string message, sub, icon;
	Sound sound = Sound::Default;
	bool trophy = false;
};

struct Shared
{
	std::mutex lock;
	std::condition_variable wake, idle;
	std::deque<Toast> queue;
	bool started = false, sending = false, closing = false;
	std::chrono::steady_clock::time_point holdUntil{};
};
Shared& shared()
{
	static Shared *const s = new Shared();	// never freed: its thread waits on it for good
	return *s;
}
constexpr size_t MostQueued = 24;
std::atomic<int> richNow{-1};
// When the last rich notification did not reach the console (worker thread).
std::atomic<std::chrono::steady_clock::time_point> failedAt{};

#if defined(SWANSTATION_HOST)
// The PC tests: where the relay is, the stand-in loader's port, the gap.
const char *testValue(const char *name)
{
	return getenv(name);
}
#endif

// Between two rich notifications, so that each is shown with its picture.
std::chrono::milliseconds gap()
{
#if defined(SWANSTATION_HOST)
	if (const char *ms = testValue("SWANSTATION_NOTIFY_GAP_MS"))
		return std::chrono::milliseconds(atoi(ms));
#endif
	return std::chrono::milliseconds(6500);
}

// The relay's room for the JSON: its marker, then zeros (g_payload in
// ps5/notify-relay/notify_relay.c).
constexpr char RelayMarker[] = "PSSWANSTATION-NOTIFY-RELAY-JSON-V1";
constexpr size_t RelayRoom = 16384;

// The length of the valid UTF-8 sequence at `at`, 0 when it is not one.
size_t utf8Length(const std::string& s, size_t at)
{
	const unsigned char c = (unsigned char)s[at];
	size_t length = c < 0x80 ? 1 : c >= 0xc2 && c <= 0xdf ? 2 : c >= 0xe0 && c <= 0xef ? 3 : c >= 0xf0 && c <= 0xf4 ? 4 : 0;
	if (length == 0 || at + length > s.size())
		return 0;
	for (size_t i = 1; i < length; i++)
		if (((unsigned char)s[at + i] & 0xc0) != 0x80)
			return 0;
	const unsigned char second = (unsigned char)s[at + 1];
	// No over-long forms, no surrogates, nothing past U+10FFFF.
	if ((c == 0xe0 && second < 0xa0) || (c == 0xed && second > 0x9f) || (c == 0xf0 && second < 0x90)
			|| (c == 0xf4 && second > 0x8f))
		return 0;
	return length;
}

// A JSON string. Text from the server is not trusted: a byte that is not
// valid UTF-8 becomes U+FFFD, so the console's parser never refuses the
// notification for it.
std::string quote(const std::string& s)
{
	std::string out = "\"";
	for (size_t at = 0; at < s.size();)
	{
		const size_t length = utf8Length(s, at);
		if (length == 0)
		{
			out += "\xef\xbf\xbd";
			at++;
			continue;
		}
		if (length > 1)
		{
			out.append(s, at, length);
			at += length;
			continue;
		}
		const unsigned char c = (unsigned char)s[at++];
		if (c == '"' || c == '\\')
		{
			out += '\\';
			out += (char)c;
		}
		else if (c == '\n')
			out += "\\n";
		else if (c < 0x20)
		{
			char escaped[8];
			snprintf(escaped, sizeof(escaped), "\\u%04x", c);
			out += escaped;
		}
		else
			out += (char)c;
	}
	return out + "\"";
}

// libSceNotification's sceNotificationSend in the title's own process, when
// the system lets it.
using SendFunction = int (*)(int user, bool logged, const char *payload);
SendFunction ownSender()
{
#if defined(SWANSTATION_PS5)
	static std::once_flag once;
	static SendFunction send = nullptr;
	std::call_once(once, [] {
		for (const char *dir : { "/system/common/lib/", "/system/priv/lib/", "/system_ex/common_ex/lib/",
				"/system_ex/priv_ex/lib/" })
		{
			const std::string path = std::string(dir) + "libSceNotification.sprx";
			struct stat st;
			if (stat(path.c_str(), &st) != 0)
				continue;
			int result = 0;
			const int module = sceKernelLoadStartModule(path.c_str(), 0, nullptr, 0, nullptr, &result);
			diag::mark("notify: %s loaded: %#x", path.c_str(), (unsigned)module);
			if (module < 0)
				continue;
			void *address = nullptr;
			if (sceKernelDlsym(module, "sceNotificationSend", &address) == 0 && address != nullptr)
				send = (SendFunction)address;
			break;
		}
		if (send == nullptr)
			diag::mark("notify: libSceNotification is not given to the title; rich notifications go through the "
					"payload loader");
	});
	return send;
#else
	return nullptr;
#endif
}

// The relay payload as built (notify-relay.elf in the title folder), read once.
const std::string& relay()
{
	// Never freed: the worker may still read it while the process ends.
	static const std::string& data = *new std::string([] {
		std::string path = appDir + "notify-relay.elf";
#if defined(SWANSTATION_HOST)
		if (const char *given = testValue("SWANSTATION_NOTIFY_RELAY"))
			path = given;
#endif
		std::string bytes;
		if (FILE *const f = fopen(path.c_str(), "rb"))
		{
			char block[16384];
			size_t got;
			while ((got = fread(block, 1, sizeof(block), f)) > 0)
				bytes.append(block, got);
			fclose(f);
		}
		if (bytes.empty())
			diag::mark("notify: %s is not there: no rich notifications through the payload loader", path.c_str());
		return bytes;
	}());
	return data;
}

int relayPort()
{
#if defined(SWANSTATION_HOST)
	if (const char *port = testValue("SWANSTATION_NOTIFY_PORT"))
		return atoi(port);
#endif
	return 9021;
}

// The relay with this JSON to the payload loader; true once it ran.
bool sendRelay(const std::string& json)
{
	const std::string image = relayImage(relay(), json);
	if (image.empty())
		return false;
	const int fd = socket(AF_INET, SOCK_STREAM, 0);
	if (fd < 0)
		return false;
	sockaddr_in address{};
	address.sin_family = AF_INET;
	address.sin_port = htons((uint16_t)relayPort());
	address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	const int flags = fcntl(fd, F_GETFL, 0);
	bool ok = flags >= 0 && fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
	if (ok && connect(fd, (sockaddr *)&address, sizeof(address)) != 0 && errno != EINPROGRESS)
		ok = false;	// nothing listening: no payload loader on this console
	if (ok)
	{
		pollfd p{ fd, POLLOUT, 0 };
		int error = 0;
		socklen_t length = sizeof(error);
		ok = poll(&p, 1, 500) == 1 && getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &length) == 0 && error == 0;
	}
	if (ok)
	{
		fcntl(fd, F_SETFL, flags);
		// A listener that takes the connection and stops reading does not
		// hold the notifications for good.
		timeval limit{ 3, 0 };
		setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof(limit));
		for (size_t sent = 0; ok && sent < image.size();)
		{
			const ssize_t n = send(fd, image.data() + sent, image.size() - sent, MSG_NOSIGNAL);
			ok = n > 0;
			if (ok)
				sent += (size_t)n;
		}
	}
	if (ok)
	{
		shutdown(fd, SHUT_WR);
		// The loader closes the connection when the payload has ended, which
		// keeps the notifications in order (5 s at most).
		const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
		for (;;)
		{
			const int left = (int)std::chrono::duration_cast<std::chrono::milliseconds>(
					deadline - std::chrono::steady_clock::now()).count();
			pollfd q{ fd, POLLIN, 0 };
			char buffer[256];
			if (left <= 0 || poll(&q, 1, left) != 1 || recv(fd, buffer, sizeof(buffer), 0) <= 0)
				break;
		}
	}
	close(fd);
	return ok;
}

void sendNow(const Toast& t)
{
	if (!t.rich)
	{
		diag::popup(t.message.c_str());
		return;
	}
	timespec ts{};
	clock_gettime(CLOCK_REALTIME, &ts);
	struct tm when{};
	gmtime_r(&ts.tv_sec, &when);
	char created[48];
	snprintf(created, sizeof(created), "%04d-%02d-%02dT%02d:%02d:%02d.%03dZ", when.tm_year + 1900, when.tm_mon + 1,
			when.tm_mday, when.tm_hour, when.tm_min, when.tm_sec, (int)(ts.tv_nsec / 1000000));
	static unsigned count = 0;
	char id[16];
	snprintf(id, sizeof(id), "%u", 100000000u + ((unsigned)ts.tv_sec % 800000u) * 1000u + (count++ % 1000u));
	const std::string json = payload(t.message, t.sub, t.icon, t.sound, t.trophy, created, id);

	if (const SendFunction own = ownSender())
	{
		const int result = own(0xFE, true, json.c_str());
		if (result == 0)
		{
			if (richNow.exchange(1) != 1)
				diag::mark("notify: rich notifications through libSceNotification");
			return;
		}
		diag::mark("notify: sceNotificationSend answered %#x", (unsigned)result);
	}
	if (sendRelay(json))
	{
		if (richNow.exchange(1) != 1)
			diag::mark("notify: rich notifications through the payload loader (notify-relay.elf)");
		return;
	}
	failedAt = std::chrono::steady_clock::now();
	if (richNow.exchange(0) != 0)
		diag::mark("notify: no rich notification reached the console (no libSceNotification, no payload loader on "
				"port %d): the title's own notices", relayPort());
	diag::popup((t.message + (t.sub.empty() ? "" : "\n" + t.sub)).c_str());
}

void worker()
{
	Shared& s = shared();
	std::chrono::steady_clock::time_point lastRich{};
	for (;;)
	{
		Toast t;
		std::chrono::steady_clock::time_point holdUntil{};
		{
			std::unique_lock<std::mutex> lock(s.lock);
			s.sending = false;
			s.idle.notify_all();
			s.wake.wait(lock, [&s] { return !s.queue.empty(); });
			t = std::move(s.queue.front());
			s.queue.pop_front();
			s.sending = true;
			holdUntil = s.holdUntil;
		}
		if (t.rich)
		{
			auto when = holdUntil;
			if (lastRich.time_since_epoch().count() != 0 && lastRich + gap() > when)
				when = lastRich + gap();
			std::unique_lock<std::mutex> lock(s.lock);
			s.wake.wait_until(lock, when, [&s] { return s.closing; });
			// The title closing: no time left to wait for its turn.
			if (s.closing)
				t.rich = false;
		}
		if (!t.rich && !t.sub.empty())
		{
			t.message += "\n" + t.sub;
			t.sub.clear();
		}
		sendNow(t);
		if (t.rich)
			lastRich = std::chrono::steady_clock::now();
	}
}

// Under s.lock.
void startWorker(Shared& s)
{
	if (!s.started)
	{
		std::thread(worker).detach();
		s.started = true;
	}
}

// False when it is not taken (the queue full, or the title closing): the
// caller tells the player itself.
bool queue(Toast t)
{
	Shared& s = shared();
	std::lock_guard<std::mutex> lock(s.lock);
	if (s.queue.size() >= MostQueued || s.closing)
		return false;
	startWorker(s);
	s.queue.push_back(std::move(t));
	s.wake.notify_one();
	return true;
}

// Whether a rich notification has a way to the console at all: without
// libSceNotification and the relay, the title's own notices are used from the
// first unlock on (not one lost to a plain notification first).
bool reachable()
{
	if (richNow.load() == -1 && ownSender() == nullptr && relay().empty())
		richNow = 0;
	if (richNow.load() != 0)
		return true;
	// One that did not get through (the loader busy a moment) is tried again a
	// minute later; with no way at all, never.
	const auto failed = failedAt.load();
	return failed.time_since_epoch().count() != 0 && std::chrono::steady_clock::now() - failed > std::chrono::seconds(60)
			&& (ownSender() != nullptr || !relay().empty());
}
}

std::string payload(const std::string& message, const std::string& sub, const std::string& icon, Sound sound,
		bool trophy, const char *created, const char *id)
{
	const char *const effect = sound == Sound::Trophy ? "psfx_trophy_toast"
			: sound == Sound::Platinum ? "psfx_platinum_trophy_toast"
			: sound == Sound::Silent ? "none" : nullptr;
	std::string j = "{\"rawData\":{\"viewTemplateType\":\"InteractiveToastTemplateB\",\"channelType\":"
			+ quote(trophy ? "Trophies" : "ServiceFeedback") + ",\"useCaseId\":\"IDC\",";
	if (effect != nullptr)
		j += "\"soundEffect\":" + quote(effect) + ",";
	j += "\"toastOverwriteType\":\"No\",\"isImmediate\":true,\"priority\":100,\"viewData\":{";
	if (!icon.empty())
		j += "\"icon\":{\"type\":\"Url\",\"parameters\":{\"url\":" + quote(icon) + "}},";
	j += "\"message\":{\"body\":" + quote(message) + "}";
	if (!sub.empty())
		j += ",\"subMessage\":{\"body\":" + quote(sub) + "}";
	j += "}},\"createdDateTime\":" + quote(created) + ",\"localNotificationId\":" + quote(id) + "}";
	return j;
}

std::string relayImage(const std::string& relayBytes, const std::string& json)
{
	// The marker followed by the whole room, empty.
	const size_t marker = sizeof(RelayMarker) - 1;
	if (json.size() >= RelayRoom || relayBytes.size() < RelayRoom)
		return {};
	for (size_t at = relayBytes.find(RelayMarker); at != std::string::npos; at = relayBytes.find(RelayMarker, at + 1))
	{
		if (at + RelayRoom > relayBytes.size())
			break;
		size_t j = at + marker;
		while (j < at + RelayRoom && relayBytes[j] == '\0')
			++j;
		if (j != at + RelayRoom)
			continue;
		std::string image = relayBytes;
		memcpy(&image[at], json.data(), json.size());
		memset(&image[at + json.size()], 0, RelayRoom - json.size());
		return image;
	}
	return {};
}

bool rich(const std::string& message, const std::string& sub, const std::string& icon, Sound sound, bool trophy)
{
	Toast t;
	t.rich = true;
	t.message = message;
	t.sub = sub;
	t.icon = icon.rfind("https://", 0) == 0 || icon.rfind("/data/", 0) == 0 ? icon : std::string();
	t.sound = sound;
	t.trophy = trophy;
	return queue(std::move(t));
}

void plain(const std::string& text)
{
	Toast t;
	t.message = text;
	queue(std::move(t));
}

void hold(int seconds)
{
	Shared& s = shared();
	std::lock_guard<std::mutex> lock(s.lock);
	startWorker(s);
	s.holdUntil = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
}

int richState()
{
	return richNow.load();
}

bool achievementUnlocked(const std::string& title, const std::string& description, const std::string& badgeUrl)
{
	if (!reachable())
		return false;
	return rich(title, description, badgeUrl, Sound::Trophy, true);
}

bool achievementsMastered(const std::string& title, const std::string& text, const std::string& iconUrl)
{
	if (!reachable())
		return false;
	return rich(title, text, iconUrl, Sound::Platinum, true);
}

void gameLoaded()
{
	hold(8);
}

void flush(int ms)
{
	Shared& s = shared();
	std::unique_lock<std::mutex> lock(s.lock);
	s.idle.wait_for(lock, std::chrono::milliseconds(ms), [&s] { return s.queue.empty() && !s.sending; });
}

void closing(int ms)
{
	Shared& s = shared();
	std::deque<Toast> left;
	{
		std::unique_lock<std::mutex> lock(s.lock);
		s.closing = true;
		s.wake.notify_all();
		left.swap(s.queue);
	}
	// What waited for its turn is shown now, plainly: never lost at the close.
	for (const Toast& t : left)
		diag::popup((t.message + (t.sub.empty() ? "" : "\n" + t.sub)).c_str());
	// One being sent is let finish (the relay ends within a few seconds).
	std::unique_lock<std::mutex> lock(s.lock);
	s.idle.wait_for(lock, std::chrono::milliseconds(ms), [&s] { return !s.sending; });
}
}
