// PSSwanStation - the console's own notifications (src/notify.cpp) on the PC: the rich
// notification's JSON, the relay payload filled in, a stand-in payload loader that receives it,
// and the plain notification when nothing listens.
// SPDX-FileCopyrightText: 2026 Press5elect
// SPDX-License-Identifier: GPL-3.0-or-later
// From Crux2's ps5/tests/notify/notify_test.cpp (Crux2 by Press5elect; additional term
// (GPL-3.0 section 7(b)): keep the attribution "Crux2 by Press5elect").
//
//   notify_test <work folder>

#include "fe.h"
#include "notify.h"

#include <arpa/inet.h>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <netinet/in.h>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <vector>

static std::mutex s_mutex;
static std::vector<std::string> s_plain;

namespace fe
{
std::string appDir = "/nowhere/";
namespace diag
{
void mark(const char *format, ...)
{
	va_list args;
	va_start(args, format);
	std::fprintf(stderr, "  log: ");
	std::vfprintf(stderr, format, args);
	std::fprintf(stderr, "\n");
	va_end(args);
}
void popup(const char *text)
{
	const std::lock_guard lock(s_mutex);
	s_plain.emplace_back(text);
}
}
}

static int s_failures = 0;
#define CHECK(condition) \
	do \
	{ \
		if (!(condition)) \
		{ \
			s_failures++; \
			std::fprintf(stderr, "FAILED %s:%d: %s\n", __FILE__, __LINE__, #condition); \
		} \
	} while (0)

static bool has(const std::string& text, const char *part)
{
	return text.find(part) != std::string::npos;
}

int main(int argc, char **argv)
{
	if (argc < 2)
		return 2;
	const std::string work = argv[1];
	namespace notify = fe::notify;
	using notify::Sound;

	// The JSON: the channel, the sound, the picture, the two lines, quoted.
	const std::string trophy = notify::payload("Got \"it\"", "Line\\two\nthree", "https://media.example/Badge/1.png",
			Sound::Trophy, true, "2026-11-15T10:00:00.000Z", "100000001");
	CHECK(has(trophy, "\"channelType\":\"Trophies\""));
	CHECK(has(trophy, "\"soundEffect\":\"psfx_trophy_toast\""));
	CHECK(has(trophy, "\"icon\":{\"type\":\"Url\",\"parameters\":{\"url\":\"https://media.example/Badge/1.png\"}}"));
	CHECK(has(trophy, "\"message\":{\"body\":\"Got \\\"it\\\"\"}"));
	CHECK(has(trophy, "\"subMessage\":{\"body\":\"Line\\\\two\\nthree\"}"));
	CHECK(has(trophy, "\"localNotificationId\":\"100000001\""));
	const std::string plainer = notify::payload("A", "", "", Sound::Default, false, "x", "1");
	CHECK(has(plainer, "\"channelType\":\"ServiceFeedback\""));
	CHECK(!has(plainer, "soundEffect"));
	CHECK(!has(plainer, "icon"));
	CHECK(!has(plainer, "subMessage"));
	CHECK(has(notify::payload("A", "", "", Sound::Platinum, true, "x", "1"), "psfx_platinum_trophy_toast"));
	CHECK(has(notify::payload("A", "", "", Sound::Silent, true, "x", "1"), "\"soundEffect\":\"none\""));

	// The relay: the marker and its empty room filled in, the rest as it was.
	const std::string marker = "PSSWANSTATION-NOTIFY-RELAY-JSON-V1";
	const std::string relay = std::string(100, 'E') + marker + std::string(16384 - marker.size(), '\0')
			+ std::string(50, 'T');
	const std::string image = notify::relayImage(relay, trophy);
	CHECK(image.size() == relay.size());
	CHECK(image.compare(100, trophy.size(), trophy) == 0);
	CHECK(image[100 + trophy.size()] == '\0');
	CHECK(image.compare(0, 100, relay, 0, 100) == 0);
	CHECK(image.compare(image.size() - 50, 50, relay, relay.size() - 50, 50) == 0);
	CHECK(notify::relayImage(relay, std::string(16384, '{')).empty());	// too long
	CHECK(notify::relayImage(std::string(20000, 'x'), trophy).empty());	// no room
	std::string filled = relay;
	filled[100 + marker.size() + 10] = 'x';	// the room not empty: not the room
	CHECK(notify::relayImage(filled, trophy).empty());

	// A stand-in payload loader on a port of the PC's: it reads what is sent until the sender stops
	// writing, keeps it, and closes, as the loader does when the payload has ended.
	const int listener = socket(AF_INET, SOCK_STREAM, 0);
	sockaddr_in address{};
	address.sin_family = AF_INET;
	address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	CHECK(bind(listener, reinterpret_cast<sockaddr *>(&address), sizeof(address)) == 0);
	socklen_t length = sizeof(address);
	CHECK(getsockname(listener, reinterpret_cast<sockaddr *>(&address), &length) == 0);
	CHECK(listen(listener, 4) == 0);
	std::vector<std::string> received;
	std::thread loader([&] {
		for (int i = 0; i < 2; i++)
		{
			const int client = accept(listener, nullptr, nullptr);
			if (client < 0)
				return;
			std::string data;
			char block[4096];
			ssize_t got;
			while ((got = recv(client, block, sizeof(block), 0)) > 0)
				data.append(block, static_cast<size_t>(got));
			close(client);
			const std::lock_guard lock(s_mutex);
			received.push_back(std::move(data));
		}
	});

	const std::string relayPath = work + "/notify-relay.elf";
	if (FILE *const fp = std::fopen(relayPath.c_str(), "wb"))
	{
		std::fwrite(relay.data(), 1, relay.size(), fp);
		std::fclose(fp);
	}
	setenv("SWANSTATION_NOTIFY_RELAY", relayPath.c_str(), 1);
	setenv("SWANSTATION_NOTIFY_PORT", std::to_string(ntohs(address.sin_port)).c_str(), 1);
	setenv("SWANSTATION_NOTIFY_GAP_MS", "50", 1);

	CHECK(notify::richState() == -1);
	CHECK(notify::achievementUnlocked("First steps", "Finish the first stage", "https://media.example/Badge/2.png"));
	CHECK(notify::achievementsMastered("Mastered A Game", "10 achievements, 100 points", "ftp://dropped/icon.png"));
	notify::flush(10000);
	loader.join();
	close(listener);
	CHECK(notify::richState() == 1);
	CHECK(received.size() == 2);
	if (received.size() == 2)
	{
		CHECK(received[0].size() == relay.size());
		CHECK(has(received[0], "\"body\":\"First steps\""));
		CHECK(has(received[0], "psfx_trophy_toast"));
		CHECK(has(received[0], "https://media.example/Badge/2.png"));
		CHECK(has(received[1], "psfx_platinum_trophy_toast"));
		CHECK(!has(received[1], "ftp://"));	// an address of another kind is no picture
	}
	CHECK(s_plain.empty());

	// Nothing listens any more: the text goes out plain, and from then on the title draws its own.
	notify::rich("Second", "Its line", "", Sound::Trophy, true);
	notify::flush(10000);
	CHECK(notify::richState() == 0);
	CHECK(s_plain.size() == 1 && s_plain[0] == "Second\nIts line");
	CHECK(!notify::achievementUnlocked("Third", "", ""));

	// Text from the server that is not valid UTF-8: U+FFFD in its place, the rest as it was.
	const std::string odd = notify::payload("bad\xff\xc3 \xc3\xa9\xe2\x82\xac \xed\xa0\x80", "", "", Sound::Default, false, "x", "1");
	CHECK(has(odd, "\"body\":\"bad\xef\xbf\xbd\xef\xbf\xbd \xc3\xa9\xe2\x82\xac \xef\xbf\xbd\xef\xbf\xbd\xef\xbf\xbd\""));

	// A listener that takes the connection and never reads: the worker is not held for good, and
	// a full queue is refused (the caller shows the title's own notice), not dropped in silence.
	const int stuck = socket(AF_INET, SOCK_STREAM, 0);
	sockaddr_in stuckAddress{};
	stuckAddress.sin_family = AF_INET;
	stuckAddress.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	CHECK(bind(stuck, reinterpret_cast<sockaddr *>(&stuckAddress), sizeof(stuckAddress)) == 0);
	length = sizeof(stuckAddress);
	CHECK(getsockname(stuck, reinterpret_cast<sockaddr *>(&stuckAddress), &length) == 0);
	CHECK(listen(stuck, 4) == 0);
	int stuckRcv = 1024;
	setsockopt(stuck, SOL_SOCKET, SO_RCVBUF, &stuckRcv, sizeof(stuckRcv));
	setenv("SWANSTATION_NOTIFY_PORT", std::to_string(ntohs(stuckAddress.sin_port)).c_str(), 1);
	setenv("SWANSTATION_NOTIFY_GAP_MS", "100000", 1);	// nothing leaves the queue in this part
	notify::hold(1000);
	int taken = 0;
	for (int i = 0; i < 40; i++)
		taken += notify::rich("Queued " + std::to_string(i), "", "", Sound::Trophy, true) ? 1 : 0;
	CHECK(taken >= 24 && taken <= 25);	// 24 waiting, perhaps one already taken by the worker

	// The title closing: what waits is shown at once, plainly; nothing is taken after it.
	const size_t plainBefore = s_plain.size();
	notify::closing(8000);
	CHECK(s_plain.size() - plainBefore >= 24);
	CHECK(!s_plain.empty() && s_plain[plainBefore].rfind("Queued ", 0) == 0);
	CHECK(!notify::rich("After", "", "", Sound::Trophy, true));
	close(stuck);

	if (s_failures == 0)
		std::printf("notifications: all checks passed\n");
	return s_failures == 0 ? 0 : 1;
}
