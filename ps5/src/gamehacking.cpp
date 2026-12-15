/*
	PSSwanStation - cheats from GameHacking.org: the asking (gamehacking.h has
	what is read and sent, retroarch_cht.h how its file is read).

	SPDX-FileCopyrightText: 2026 Press5elect
	SPDX-License-Identifier: GPL-3.0-or-later

	From Crux2 (ps5/frontend/ps5_gamehacking.cpp, "Crux2 by Press5elect",
	GPL-3.0-or-later): one game at a time, on its player's word; three seconds
	between two requests (across games too, when every downloaded game is
	brought up to date); the site's cookies kept between them (the export
	wants those the game page set); 40 seconds and 4 MB at most an answer; a
	game the site has nothing for remembered for a week
	(<root>data/cache/gamehacking/<serial>.none), and only when every answer
	was the site's own. The requests go through the title's own TLS
	(tls_client.cpp: redirects followed, cookies handed back), as the cloud's
	and RetroAchievements' do, where Crux2 has libcurl.

	What the site's export writes is kept as it is, a RetroArch cheat file:
	<cheats folder>/<serial>.gamehacking.cht (and .gamehacking.2.cht for a
	second release of the same serial). Where it came from is noted beside it
	(<root>data/cache/gamehacking/<serial>.source). A new download replaces
	them only when every export of it was a cheat file, through temporary
	files renamed into place; a file changed by hand since it was downloaded
	is kept (renamed .edited) and said, not overwritten unseen.
*/
#include "fe.h"
#include "folders.h"
#include "gamehacking.h"
#include "retroarch_cht.h"
#include "tls_client.h"
#include "tuning.h"

#include <atomic>
#include <chrono>
#include <ctime>
#include <dirent.h>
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
constexpr unsigned MostGamesAtOnce = 200;			// "bring every downloaded game up to date"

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

std::string cacheDir()
{
	return rootDir + "data/cache/gamehacking/";
}

std::string nothingFile(const std::string& serial)
{
	return cacheDir() + serial + ".none";
}

std::string sourceFile(const std::string& serial)
{
	return cacheDir() + serial + ".source";
}

// The n-th file of a serial's download (0: <serial>.gamehacking.cht).
std::string fileOf(const std::string& serial, unsigned n)
{
	return folders::folder(folders::Cheats) + serial + (n == 0 ? std::string(".gamehacking.cht")
			: ".gamehacking." + std::to_string(n + 1) + ".cht");
}

// A file's contents' fingerprint (FNV-1a, 64 bits), to see a hand's change.
std::string fingerprint(const std::vector<uint8_t>& data)
{
	uint64_t h = 1469598103934665603ull;
	for (uint8_t b : data)
		h = (h ^ b) * 1099511628211ull;
	return format("%016llx", (unsigned long long)h);
}

std::string fingerprintOf(const std::string& path)
{
	std::vector<uint8_t> data;
	return readFile(path, data) ? fingerprint(data) : std::string();
}

// "file<TAB>fingerprint" lines of the source note.
std::vector<std::string> notedFingerprints(const std::string& serial)
{
	std::vector<uint8_t> data;
	std::vector<std::string> out;
	if (!readFile(sourceFile(serial), data))
		return out;
	const std::string text(data.begin(), data.end());
	size_t at = 0;
	while (at < text.size())
	{
		size_t end = text.find('\n', at);
		if (end == std::string::npos)
			end = text.size();
		const std::string line = text.substr(at, end - at);
		at = end + 1;
		if (line.compare(0, 12, "fingerprint ") == 0)
			out.push_back(line.substr(12));
	}
	return out;
}

bool writeAtomically(const std::string& path, const std::string& text)
{
	const std::string tmp = path + ".tmp";
	if (!writeFile(tmp, text.data(), text.size()) || rename(tmp.c_str(), path.c_str()) != 0)
	{
		unlink(tmp.c_str());
		return false;
	}
	return true;
}

struct Answer
{
	int status = -1;			// -1: no answer
	std::string body, server, why;
};

std::mutex pacingMutex;
std::chrono::steady_clock::time_point lastRequest{};
bool askedBefore = false;

// One visit: its cookies; and PauseSeconds between any two requests to the
// site, whichever visit makes them.
class Session
{
public:
	Answer ask(const std::string& url, const std::string *form = nullptr, const std::string& referer = std::string())
	{
		{
			std::lock_guard<std::mutex> lock(pacingMutex);
			if (askedBefore)
			{
				const auto due = lastRequest + std::chrono::seconds(PauseSeconds);
				const auto now = std::chrono::steady_clock::now();
				if (now < due)
					std::this_thread::sleep_for(due - now);
			}
			askedBefore = true;
			lastRequest = std::chrono::steady_clock::now();
		}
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
};

// The start of an answer, one line, for the log.
std::string glimpse(const std::string& body)
{
	std::string out;
	for (char c : body.substr(0, 80))
		out.push_back(c == '\n' || c == '\r' || c == '\t' ? ' ' : (unsigned char)c < 32 ? '.' : c);
	return out;
}

struct Fetched
{
	bool saved = false;
	unsigned cheats = 0, runnable = 0;
	std::string text;			// for the player
};

Fetched fetch(const std::string& serial, const std::vector<std::string>& titles, const std::string& discName, bool refresh)
{
	Fetched f;
	struct stat st;
	if (!refresh && stat(nothingFile(serial).c_str(), &st) == 0 && time(nullptr) - st.st_mtime < NothingKeptSeconds)
	{
		// (With the reason it gave then: no codes, or no release that is this disc's.)
		std::vector<uint8_t> then;
		std::string why = readFile(nothingFile(serial), then) ? std::string(then.begin(), then.end()) : std::string();
		if (why.size() > 300)
			why.resize(300);
		f.text = "GameHacking.org had no codes for " + serial + " when it was asked this week"
				+ (why.empty() ? std::string(".") : " (" + why + ")");
		return f;
	}
	const auto blockedText = [](const Answer& a) {
		return format("GameHacking.org answered with Cloudflare's browser check (HTTP %d) instead of its page: "
				"it can be tried again later.", a.status);
	};
	const auto noAnswer = [](const Answer& a) {
		return "GameHacking.org could not be reached" + (a.why.empty() ? std::string(".") : ": " + a.why + ".");
	};

	Session session;
	gamehacking::Match found;
	bool sure = true;
	for (const std::string& title : gamehacking::searches(titles))
	{
		say("GameHacking.org: looking for \"" + title + "\" (" + serial + ")\xe2\x80\xa6");
		const Answer a = session.ask(gamehacking::searchUrl(title));
		if (a.status < 0)
			return f.text = noAnswer(a), f;
		if (gamehacking::blocked(a.status, a.server, a.body))
			return f.text = blockedText(a), f;
		sure &= a.status == 200 || a.status == 404;
		const std::vector<gamehacking::Row> rows = a.status == 200 ? gamehacking::parseRows(a.body)
				: std::vector<gamehacking::Row>();
		found = gamehacking::match(rows, serial, discName, titles);
		diag::mark("cheats: gamehacking.org: \"%s\": HTTP %d, %d releases listed, %d of %s%s%s", title.c_str(), a.status,
				(int)rows.size(), (int)found.rows.size(), serial.c_str(), found.rows.empty() ? ": " : " by ",
				(found.rows.empty() ? found.why : found.how).c_str());
		if (!found.rows.empty())
			break;
	}
	if (found.rows.empty())
	{
		const std::string why = "GameHacking.org: " + (found.why.empty() ? "no game of serial " + serial + " in its list"
				: found.why) + ".";
		if (sure && !titles.empty())
		{
			makeDir(cacheDir());
			writeFile(nothingFile(serial), why.data(), why.size());
		}
		return f.text = why, f;
	}

	// Every release's export, kept in memory until all of them are in.
	struct Got
	{
		gamehacking::Row row;
		std::string format, body;
		unsigned cheats = 0, runnable = 0;
	};
	std::vector<Got> got;
	std::string problem;
	bool pageWithoutCodes = false;
	for (const gamehacking::Row& row : found.rows)
	{
		say("GameHacking.org: " + serial + " found (" + row.version + "), reading its page\xe2\x80\xa6");
		const Answer page = session.ask(gamehacking::gameUrl(row.id));
		if (page.status < 0)
			return f.text = noAnswer(page), f;
		if (gamehacking::blocked(page.status, page.server, page.body))
			return f.text = blockedText(page), f;
		gamehacking::ExportForm form;
		if (page.status != 200 || !gamehacking::parseExportForm(page.body, form))
		{
			diag::mark("cheats: gamehacking.org: game %s: HTTP %d, %s", row.id.c_str(), page.status,
					page.status == 200 ? "no export form on its page" : "no page");
			problem = page.status == 200 ? "its game page has no export form" : format("its game page answered HTTP %d", page.status);
			sure = false;
			continue;
		}
		const std::string fmt = gamehacking::retroArchFormat(form);
		diag::mark("cheats: gamehacking.org: game %s: %d codes, sysID %s, gamID %s, formats %s, %d modifiers", row.id.c_str(),
				(int)form.codes.size(), form.system.c_str(), form.game.c_str(), gamehacking::formatsOffered(form).c_str(),
				(int)form.modifiers.size());
		if (form.codes.empty())
		{
			pageWithoutCodes = true;
			continue;
		}
		if (fmt.empty() || form.system.empty() || form.game.empty())
		{
			problem = fmt.empty() ? "its export offers no RetroArch format (it offers: " + gamehacking::formatsOffered(form) + ")"
					: "its export form has no sysID or gamID";
			sure = false;
			continue;
		}
		say(format("GameHacking.org: %d codes, exporting them\xe2\x80\xa6", (int)form.codes.size()));
		const std::string body = gamehacking::exportBody(form, fmt, serial);
		const Answer out = session.ask(gamehacking::exportUrl(form), &body, gamehacking::gameUrl(row.id));
		if (out.status < 0)
			return f.text = noAnswer(out), f;
		if (gamehacking::blocked(out.status, out.server, out.body))
			return f.text = blockedText(out), f;
		const std::vector<retroarch::Entry> entries = out.status == 200 ? retroarch::read(out.body)
				: std::vector<retroarch::Entry>();
		const bool cheatFile = out.status == 200 && retroarch::isCheatFile(out.body);
		unsigned runnable = 0;
		for (const retroarch::Entry& e : entries)
			runnable += !e.lines.empty();
		diag::mark("cheats: gamehacking.org: game %s: export as \"%s\": HTTP %d, %d bytes, %s (%d entries, %u GameShark)%s%s",
				row.id.c_str(), fmt.c_str(), out.status, (int)out.body.size(), cheatFile ? "a cheat file" : "not a cheat file",
				(int)entries.size(), runnable, cheatFile ? "" : ", starts: ", cheatFile ? "" : glimpse(out.body).c_str());
		if (!cheatFile)
		{
			problem = out.status == 200 ? "its export answered with something that is not a cheat file"
					: format("its export answered HTTP %d", out.status);
			sure = false;
			continue;
		}
		got.push_back({ row, fmt, out.body, (unsigned)entries.size(), runnable });
	}

	if (got.empty())
	{
		const std::string why = !problem.empty() ? "GameHacking.org: " + serial + " found, but " + problem + "."
				: pageWithoutCodes ? "GameHacking.org's page for " + serial + " has no codes." : "GameHacking.org gave no codes for " + serial + ".";
		// (Remembered only when every answer was the site's own and plain: an
		// error page or a form not understood says nothing of the game.)
		if (sure && pageWithoutCodes)
		{
			makeDir(cacheDir());
			writeFile(nothingFile(serial), why.data(), why.size());
		}
		return f.text = why, f;
	}

	// Every file written beside its place, then renamed into it.
	makeDir(folders::folder(folders::Cheats));
	makeDir(cacheDir());
	std::vector<std::string> temps;
	bool written = true;
	for (unsigned n = 0; n < got.size() && written; n++)
	{
		const std::string tmp = fileOf(serial, n) + ".tmp";
		written = writeFile(tmp, got[n].body.data(), got[n].body.size());
		temps.push_back(tmp);
	}
	if (!written)
	{
		for (const std::string& t : temps)
			unlink(t.c_str());
		return f.text = "GameHacking.org's codes could not be saved in " + folders::folder(folders::Cheats) + ".", f;
	}

	// A file changed by hand since its download is kept, renamed (only now
	// that the new one is written: a download that could not be saved leaves
	// it in place), under a name no earlier kept change has.
	const std::vector<std::string> noted = notedFingerprints(serial);
	std::string kept;
	for (unsigned n = 0; n < gamehacking::MostPages; n++)
	{
		const std::string path = fileOf(serial, n);
		const std::string now = fingerprintOf(path);
		if (now.empty() || std::find(noted.begin(), noted.end(), now) != noted.end())
			continue;
		std::string keep = path + ".edited";
		for (unsigned k = 2; fileExists(keep) && k < 1000; k++)
			keep = path + ".edited." + std::to_string(k);
		if (fileExists(keep) || rename(path.c_str(), keep.c_str()) != 0)
		{
			// (Never overwritten unseen: nothing replaced at all.)
			for (const std::string& t : temps)
				unlink(t.c_str());
			return f.text = "GameHacking.org's codes were not saved: your changed " + path.substr(path.rfind('/') + 1)
					+ " could not be kept aside.", f;
		}
		kept += (kept.empty() ? "" : ", ") + keep.substr(keep.rfind('/') + 1);
	}

	char when[32] = "";
	const time_t now = time(nullptr);
	struct tm utc;
	if (gmtime_r(&now, &utc) != nullptr)
		strftime(when, sizeof(when), "%Y-%m-%d %H:%M UTC", &utc);
	std::string note = "From GameHacking.org, " + std::string(when) + ", for " + serial
			+ (discName.empty() ? std::string() : " (" + discName + ")") + ", matched by " + found.how + ".\n";
	unsigned placed = 0;
	for (unsigned n = 0; n < got.size(); n++)
	{
		const std::string path = fileOf(serial, n);
		// (A file not put in its place is not noted as the download's.)
		if (rename(temps[n].c_str(), path.c_str()) != 0)
		{
			unlink(temps[n].c_str());
			diag::mark("cheats: gamehacking.org: %s could not be put in place", path.c_str());
			continue;
		}
		placed++;
		const gamehacking::Row& r = got[n].row;
		std::string serials;
		for (const std::string& s : r.serials)
			serials += (serials.empty() ? "" : ", ") + s;
		note += "file " + path.substr(path.rfind('/') + 1) + "\n"
				+ "page " + gamehacking::gameUrl(r.id) + "\n"
				+ "release " + r.title + " " + r.version + "\n"
				+ "serials " + (serials.empty() ? std::string("none listed") : serials) + "\n"
				+ "crc32 " + (r.crc.empty() ? std::string("not listed") : r.crc) + " (the site's dump; not compared with the disc)\n"
				+ "format " + got[n].format + "\n"
				+ format("entries %u, %u of them GameShark codes\n", got[n].cheats, got[n].runnable)
				+ "fingerprint " + fingerprint(std::vector<uint8_t>(got[n].body.begin(), got[n].body.end())) + "\n";
		f.cheats += got[n].cheats;
		f.runnable += got[n].runnable;
	}
	if (placed == 0)
		return f.text = "GameHacking.org's codes could not be saved in " + folders::folder(folders::Cheats) + ".", f;
	// A second release's file from an earlier download that this one has not.
	for (unsigned n = (unsigned)got.size(); n < gamehacking::MostPages; n++)
		unlink(fileOf(serial, n).c_str());
	writeAtomically(sourceFile(serial), note);
	unlink(nothingFile(serial).c_str());
	f.saved = true;
	f.text = format("GameHacking.org: %u cheats for %s saved", f.cheats, serial.c_str())
			+ (f.runnable < f.cheats ? format(" (%u in a format this emulator does not run are listed, greyed)",
					f.cheats - f.runnable) : std::string())
			+ (kept.empty() ? std::string(".") : ". Your changed file was kept as " + kept + ".");
	return f;
}

struct Job
{
	std::string serial, discName;
	std::vector<std::string> titles;
};

void startJobs(std::vector<Job> jobs, bool refresh)
{
	if (busy.exchange(true))
		return;
	std::thread([jobs = std::move(jobs), refresh] {
		tuning::setThread(tuning::Role::Background);
		unsigned savedGames = 0, failed = 0;
		std::string last;
		for (size_t i = 0; i < jobs.size(); i++)
		{
			if (jobs.size() > 1)
				say(format("GameHacking.org: bringing %d of %d up to date (%s)\xe2\x80\xa6", (int)i + 1, (int)jobs.size(),
						jobs[i].serial.c_str()), false);
			const Fetched got = fetch(jobs[i].serial, jobs[i].titles, jobs[i].discName, refresh);
			// The interface loads the list again (gameHackingSaved), on its thread.
			if (got.saved)
				savedCount++, savedGames++;
			else
				failed++;
			last = got.text;
			if (jobs.size() > 1)
				diag::mark("cheats: gamehacking.org: %s: %s", jobs[i].serial.c_str(), got.text.c_str());
		}
		if (jobs.size() == 1)
			say(last);
		else
			say(format("GameHacking.org: %u of %d games brought up to date", savedGames, (int)jobs.size())
					+ (failed > 0 ? format("; %u not (the log's \"cheats: gamehacking.org\" lines say why).", failed) : std::string(".")));
		busy = false;
	}).detach();
}
}

std::string gameHackingFile(const std::string& serial)
{
	return fileOf(serial, 0);
}

std::vector<std::string> gameHackingFiles(const std::string& serial)
{
	std::vector<std::string> out;
	for (unsigned n = 0; n < gamehacking::MostPages; n++)
		if (fileExists(fileOf(serial, n)))
			out.push_back(fileOf(serial, n));
	return out;
}

std::string gameHackingSource(const std::string& serial)
{
	std::vector<uint8_t> data;
	return readFile(sourceFile(serial), data) ? std::string(data.begin(), data.end()) : std::string();
}

void downloadGameHacking(const std::string& gameSerial, const std::vector<std::string>& titles, const std::string& discName,
		bool refresh)
{
	const std::string serial = gamehacking::normalSerial(gameSerial);
	if (serial.empty())
	{
		say("GameHacking.org is asked by a disc's serial, and this disc has none.");
		return;
	}
	if (busy)
		return;
	say("GameHacking.org: asking for " + serial + "\xe2\x80\xa6");
	startJobs({ { serial, discName, titles } }, refresh);
}

std::vector<std::string> gameHackingDownloaded()
{
	std::vector<std::string> out;
	DIR *dir = opendir(folders::folder(folders::Cheats).c_str());
	if (dir == nullptr)
		return out;
	const std::string tail = ".gamehacking.cht";
	while (dirent *e = readdir(dir))
	{
		const std::string name = e->d_name;
		if (name.size() > tail.size() && name.compare(name.size() - tail.size(), tail.size(), tail) == 0)
		{
			const std::string serial = gamehacking::normalSerial(name.substr(0, name.size() - tail.size()));
			if (!serial.empty() && std::find(out.begin(), out.end(), serial) == out.end())
				out.push_back(serial);
		}
	}
	closedir(dir);
	std::sort(out.begin(), out.end());
	return out;
}

void updateAllGameHacking(const std::vector<GameHackingGame>& games)
{
	if (busy || games.empty())
		return;
	std::vector<Job> jobs;
	for (const GameHackingGame& g : games)
		if (jobs.size() < MostGamesAtOnce)
			jobs.push_back({ g.serial, g.discName, g.titles });
	say(format("GameHacking.org: bringing the cheats of %d games up to date\xe2\x80\xa6", (int)jobs.size()));
	startJobs(std::move(jobs), true);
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
	bool removed = false;
	for (unsigned n = 0; n < gamehacking::MostPages; n++)
		removed |= unlink(fileOf(serial, n).c_str()) == 0;
	unlink(nothingFile(serial).c_str());
	unlink(sourceFile(serial).c_str());
	if (removed && cheats::serial() == serial)
	{
		cheats::loadFor(serial);
		cheats::apply();
	}
	diag::mark("cheats: gamehacking.org: %s: %s", serial.c_str(), removed ? "its codes deleted" : "no codes to delete");
	return removed;
}
}
