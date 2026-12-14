/*
	PSSwanStation - cheats from GameHacking.org: the asking (gamehacking.h has
	what is read and sent).

	SPDX-FileCopyrightText: 2026 Press5elect
	SPDX-License-Identifier: GPL-3.0-or-later

	From Crux2 (ps5/frontend/ps5_gamehacking.cpp, "Crux2 by Press5elect",
	GPL-3.0-or-later): one game, on its player's word; three seconds between
	two requests; the site's cookies kept between them (the export wants those
	the game page set); a game the site has nothing for remembered for a week
	(<root>data/cache/gamehacking/<serial>.none), and only when every answer
	was the site's own. The requests go through the title's own TLS
	(tls_client.cpp), as the cloud's do.
*/
#include "fe.h"
#include "folders.h"
#include "gamehacking.h"
#include "tls_client.h"
#include "tuning.h"

#include <atomic>
#include <ctime>
#include <mutex>
#include <thread>
#include <sys/stat.h>
#include <unistd.h>

namespace fe::cheats
{
namespace
{
constexpr unsigned PauseSeconds = 3;					// between two requests
constexpr time_t NothingKeptSeconds = 7 * 24 * 60 * 60;
constexpr size_t MostBytes = 4u << 20;				// a page or an export
constexpr unsigned RequestSeconds = 40;

std::mutex statusMutex;
std::string statusText;
std::atomic<bool> busy{false};
std::atomic<unsigned> savedCount{0};

void say(const std::string& text, bool notice = true)
{
	{
		std::lock_guard<std::mutex> lock(statusMutex);
		statusText = text;
	}
	diag::mark("cheats: gamehacking.org: %s", text.c_str());
	if (notice)
		host::addMessage(text, 4.0);
}

std::string nothingFile(const std::string& serial)
{
	return rootDir + "data/cache/gamehacking/" + serial + ".none";
}

struct Answer
{
	int status = -1;			// -1: no answer
	std::string body, server, why;
};

// One visit: its cookies, and a pause before each request but the first.
class Session
{
public:
	Answer ask(const std::string& url, const std::string *form = nullptr, const std::string& referer = std::string())
	{
		if (asked++ > 0)
			sleep(PauseSeconds);
		std::vector<std::pair<std::string, std::string>> headers;
		if (!jar.empty())
			headers.emplace_back("Cookie", gamehacking::cookieHeader(jar));
		if (!referer.empty())
		{
			headers.emplace_back("Referer", referer);
			headers.emplace_back("Origin", gamehacking::base());
		}
		if (form != nullptr)
			headers.emplace_back("Content-Type", "application/x-www-form-urlencoded");
		std::vector<uint8_t> out;
		std::vector<std::pair<std::string, std::string>> received;
		Answer a;
		a.status = tls::send(form != nullptr ? "POST" : "GET", url, headers, form != nullptr ? *form : std::string(), out,
				RequestSeconds, MostBytes, &a.why, &received);
		a.body.assign(out.begin(), out.end());
		for (const auto& [name, value] : received)
			if (name == "server")
				a.server = value;
		gamehacking::keepCookies(received, jar);
		return a;
	}

private:
	std::vector<std::pair<std::string, std::string>> jar;
	unsigned asked = 0;
};

// What came of it, for the player.
std::string fetch(const std::string& serial, const std::vector<std::string>& titles, unsigned& count)
{
	struct stat st;
	if (stat(nothingFile(serial).c_str(), &st) == 0 && time(nullptr) - st.st_mtime < NothingKeptSeconds)
		return "GameHacking.org had no codes for " + serial + " when it was asked this week.";
	const auto blockedText = [](const Answer& a) {
		return format("GameHacking.org answered with Cloudflare's browser check (HTTP %d) instead of its page: "
				"it can be tried again later.", a.status);
	};
	const auto noAnswer = [](const Answer& a) {
		return "GameHacking.org could not be reached" + (a.why.empty() ? std::string(".") : ": " + a.why + ".");
	};

	Session session;
	std::vector<std::string> pages;
	bool sure = true;
	for (const std::string& title : gamehacking::searches(titles))
	{
		say("GameHacking.org: looking for \"" + title + "\" (" + serial + ")\xe2\x80\xa6");
		const Answer a = session.ask(gamehacking::searchUrl(title));
		if (a.status < 0)
			return noAnswer(a);
		if (gamehacking::blocked(a.status, a.server, a.body))
			return blockedText(a);
		sure &= a.status == 200 || a.status == 404;
		const std::vector<gamehacking::Row> rows = a.status == 200 ? gamehacking::parseRows(a.body)
				: std::vector<gamehacking::Row>();
		pages = gamehacking::pagesFor(rows, serial);
		diag::mark("cheats: gamehacking.org: \"%s\": HTTP %d, %d rows, %d of %s", title.c_str(), a.status,
				(int)rows.size(), (int)pages.size(), serial.c_str());
		if (!pages.empty())
			break;
	}

	std::string text;
	unsigned left = 0;
	bool anyCodes = false;
	for (const std::string& id : pages)
	{
		say("GameHacking.org: the game found, reading its page\xe2\x80\xa6");
		const Answer page = session.ask(gamehacking::gameUrl(id));
		if (page.status < 0)
			return noAnswer(page);
		if (gamehacking::blocked(page.status, page.server, page.body))
			return blockedText(page);
		if (page.status != 200)
		{
			sure = false;
			continue;
		}
		const std::vector<std::string> ids = gamehacking::codeIds(page.body);
		const std::string system = gamehacking::systemId(page.body);
		if (ids.empty() || system.empty())
		{
			diag::mark("cheats: gamehacking.org: game %s: %d codes on its page, system %s", id.c_str(), (int)ids.size(),
					system.empty() ? "not given" : system.c_str());
			sure &= !ids.empty() || !system.empty();
			continue;
		}
		anyCodes = true;
		say(format("GameHacking.org: %d codes, exporting them\xe2\x80\xa6", (int)ids.size()));
		const std::string form = gamehacking::exportForm(ids, serial, system, id);
		const Answer out = session.ask(gamehacking::exportUrl(), &form, gamehacking::gameUrl(id));
		if (out.status < 0)
			return noAnswer(out);
		if (gamehacking::blocked(out.status, out.server, out.body))
			return blockedText(out);
		unsigned kept = 0;
		const std::string converted = out.status == 200 ? gamehacking::toCheats(out.body, id, kept, left) : std::string();
		diag::mark("cheats: gamehacking.org: game %s: %d codes asked, HTTP %d, %d bytes, %u kept, %u left out",
				id.c_str(), (int)ids.size(), out.status, (int)out.body.size(), kept, left);
		sure &= out.status == 200;
		if (kept > 0)
		{
			text += (text.empty() ? "" : "\n") + converted;
			count += kept;
		}
	}

	if (count > 0)
	{
		const std::string path = gameHackingFile(serial);
		makeDir(folders::folder(folders::Cheats));
		if (!writeFile(path + ".tmp", text.data(), text.size()) || rename((path + ".tmp").c_str(), path.c_str()) != 0)
		{
			unlink((path + ".tmp").c_str());
			count = 0;
			return "GameHacking.org's codes could not be saved in " + folders::folder(folders::Cheats) + ".";
		}
		return format("GameHacking.org: %u cheats for %s saved", count, serial.c_str())
				+ (left > 0 ? format(" (%u it has in other formats left out).", left) : std::string("."));
	}
	const std::string why = pages.empty() ? "GameHacking.org has no game of serial " + serial + " in its list."
			: anyCodes ? "GameHacking.org's codes for " + serial + " are none this emulator can run (encrypted, or "
					"with a value to fill in)."
			: "GameHacking.org's page for " + serial + " has no codes.";
	// (Remembered only when every answer was the site's: an error page says
	// nothing of the game.)
	if (sure)
	{
		makeDir(rootDir + "data/cache/gamehacking");
		writeFile(nothingFile(serial), why.data(), why.size());
	}
	return why;
}
}

std::string gameHackingFile(const std::string& serial)
{
	return folders::folder(folders::Cheats) + serial + ".gamehacking.cht";
}

void downloadGameHacking(const std::string& gameSerial, const std::vector<std::string>& titles)
{
	const std::string serial = gamehacking::normalSerial(gameSerial);
	if (serial.empty())
	{
		say("GameHacking.org is asked by a disc's serial, and this disc has none.");
		return;
	}
	if (busy.exchange(true))
		return;
	say("GameHacking.org: asking for " + serial + "\xe2\x80\xa6");
	std::thread([serial, titles] {
		tuning::setThread(tuning::Role::Background);
		unsigned count = 0;
		const std::string result = fetch(serial, titles, count);
		// The interface loads the list again (gameHackingSaved), on its thread.
		if (count > 0)
			savedCount++;
		say(result);
		busy = false;
	}).detach();
}

bool gameHackingBusy()
{
	return busy;
}

std::string gameHackingStatus()
{
	std::lock_guard<std::mutex> lock(statusMutex);
	return statusText;
}

unsigned gameHackingSaved()
{
	return savedCount;
}

bool removeGameHacking(const std::string& serial)
{
	const bool removed = unlink(gameHackingFile(serial).c_str()) == 0;
	unlink(nothingFile(serial).c_str());
	if (removed && cheats::serial() == serial)
	{
		cheats::loadFor(serial);
		cheats::apply();
	}
	diag::mark("cheats: gamehacking.org: %s: %s", serial.c_str(), removed ? "its codes deleted" : "no codes to delete");
	return removed;
}
}
