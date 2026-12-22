/*
	PSSwanStation - the title's own files on a network share: copies of the
	memory cards, covers, and everything when the files are kept there.

	SPDX-FileCopyrightText: 2026 Press5elect
	SPDX-License-Identifier: GPL-3.0-or-later

	network.cfg's "files" line names a folder on an SMB or NFS share (smb.cpp,
	nfs.cpp). Three things can use it:

	  memory cards   <files>/memory cards holds a copy of each card of
	                 data/saves, both ways: a card played on another console
	                 is brought here before a game starts, and one played here
	                 goes there when the game closes. Several consoles at home
	                 then share their saves.
	  covers         <files>/covers, both ways: a cover put there from a PC,
	                 downloaded or chosen on any console, reaches every console.
	  card backups   the copies kept of each card (data/saves/backups) are sent
	                 to <files>/card backups/<this console's name>/, whenever
	                 the cards are kept there: a copy of them off the console,
	                 one folder for each console (data/console-name.txt), which
	                 follows what is kept here (the oldest left out here goes
	                 there too). Nothing is brought back from it.
	  everything     with Settings, Saving, "Data Location" ("Where my files are
	                 kept" on the network share, every folder of the user's
	                 (bios, covers, cheats, data, textures, music, borders,
	                 layouts, memcards) is kept there, both ways. The console
	                 keeps a working copy, so that the title starts, plays and
	                 saves when the share is off; it is brought up to date at
	                 the start and sent there when a game closes.

	How a folder is kept the same in two places. Each side's files are named
	by a digest of their bytes (XXH64): the share keeps one list of them,
	<folder>/.psswanstation-sync, written by whichever console sent files
	last; this console keeps another, data/sync/<name>.state, of what both
	sides had the last time they were the same. A file that changed on one
	side only goes to the other. A file that changed on both (two consoles
	played the same game, each on its own copy of the card) is a conflict:
	the copy changed last is kept, and the other is kept beside it as
	<name>.conflict-<date>-<time>, on this console, and said on the screen. A
	file removed on one side is removed on the other; one removed here goes
	to data/sync/removed/ first, not away. A file put on the share by hand
	(covers copied there from a PC) is in no list: it is brought here when
	this console has none, or one of another size.

	Nothing is sent or brought while a game runs: when the title starts (on a
	thread of its own; a game cannot start until it is done), when a game
	closes, and when asked (Settings, Saving, "Sync Now" ("Bring my files up to
	date now"). A share that does not answer leaves everything as it is.

	Closing the title while a sync runs waits for it, a bar along the bottom
	saying what it is doing (ui.cpp), as OGBox does: the sync is asked to stop
	(askStop) and stops before its next file. The file it is copying is
	finished, and what it did is written down (the share's list and this
	console's), so the next sync, at the next start, takes up what is left:
	it compares every file again, and those done are found the same on both
	sides.
*/
#include "fe.h"
#include "folders.h"
#include "tuning.h"
#include "syncstore.h"
#include "cloud.h"

#include <xxhash.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <map>
#include <mutex>
#include <set>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>

namespace fe::netfiles
{
namespace
{
constexpr const char *ManifestName = ".psswanstation-sync";
constexpr const char *FolderMarkName = ".psswanstation-folder";
constexpr int Depth = 8;

// The user's folders kept on the share when everything is.
const char *const everyFolder[] = { "bios", "covers", "cheats", "data", "textures", "music", "borders", "layouts",
		"memcards", "mods" };

std::mutex runMutex;			// one sync at a time
std::mutex statusMutex;
std::string statusText, lastText;
std::atomic<bool> busy{false};
std::atomic<int> conflictsSeen{0};
std::thread worker;
// The title closes (askStop): no file is begun after the one being copied.
// Never cleared: closing is not taken back.
std::atomic<bool> stopAsked{false};
// What the bar a close waits with shows (progress()); under statusMutex.
Progress current;

void say(const std::string& text)
{
	std::lock_guard<std::mutex> lock(statusMutex);
	statusText = text;
	current = Progress();
	current.part = text;
}

// The file being copied now and its size, for the bar ("" once it is done).
void copying(const std::string& rel, uint64_t bytes)
{
	std::lock_guard<std::mutex> lock(statusMutex);
	current.file = rel;
	current.bytes = bytes;
}

std::string hex(uint64_t value)
{
	char text[17];
	snprintf(text, sizeof(text), "%016llx", (unsigned long long)value);
	return text;
}

uint64_t digest(const std::vector<uint8_t>& bytes)
{
	return XXH64(bytes.data(), bytes.size(), 0);
}

// This console's name among those that keep their files on the share: in
// data/console-name.txt (letters, digits, - and _), made once as
// "console-" and six letters of chance, and never sent to the share.
std::string consoleName()
{
	const std::string path = rootDir + "data/console-name.txt";
	std::vector<uint8_t> bytes;
	std::string name;
	if (readFile(path, bytes))
		for (uint8_t c : bytes)
			if (isalnum(c) || c == '-' || c == '_')
				name += (char)c;
			else if (c == '\n' || c == '\r')
				break;
	if (name.empty() || name.size() > 40)
	{
		static const char letters[] = "abcdefghijkmnpqrstuvwxyz23456789";
		uint64_t seed = (uint64_t)time(nullptr) ^ ((uint64_t)getpid() << 20) ^ (uint64_t)(uintptr_t)&name;
		name = "console-";
		for (int i = 0; i < 6; i++)
		{
			seed = seed * 6364136223846793005ull + 1442695040888963407ull;
			name += letters[(seed >> 33) % (sizeof(letters) - 1)];
		}
		writeFile(path, name.data(), name.size());
	}
	return name;
}

// A file that is not the user's: half written, a mark, the lists themselves.
bool skipped(const std::string& name)
{
	const auto endsWith = [&](const char *tail) {
		const size_t n = strlen(tail);
		return name.size() >= n && name.compare(name.size() - n, n, tail) == 0;
	};
	return name.empty() || name[0] == '.' || endsWith(".tmp") || endsWith(".part") || name == ManifestName;
}

// What a folder pair leaves out, by its path relative to the pair's folder:
// for the user's data folder, what the title keeps for itself (its caches,
// these lists, the cards' own backups, which stay on each console).
bool leftOut(const std::string& rel, bool dataFolder)
{
	if (!dataFolder)
		return false;
	for (const char *prefix : { "cache/", "sync/", "saves/backups/", "safe-param.json", "console-name.txt" })
		if (rel.compare(0, strlen(prefix), prefix) == 0)
			return true;
	return false;
}

struct LocalFile
{
	uint64_t size = 0;
	int64_t mtime = 0;
	std::string hash;
};

// What this console remembers of a pair: for each file, the digest both sides
// had the last time they were the same, and its own file's size, time and
// digest (so that an unchanged file is not read again to know it).
struct Remembered
{
	std::string base;
	uint64_t size = 0;
	int64_t mtime = 0;
	std::string hash;
};

// The first line, "#where <tab> <place>", says which share or account the
// rest is about (older builds wrote none, and pass over it: it has too few
// tabs for a file's line).
constexpr const char *WhereTag = "#where\t";

std::map<std::string, Remembered> readState(const std::string& path, std::string *where = nullptr)
{
	std::map<std::string, Remembered> out;
	std::vector<uint8_t> bytes;
	if (!readFile(path, bytes))
		return out;
	if (where != nullptr && bytes.size() > strlen(WhereTag) && memcmp(bytes.data(), WhereTag, strlen(WhereTag)) == 0)
	{
		const auto end = std::find(bytes.begin(), bytes.end(), (uint8_t)'\n');
		*where = std::string(bytes.begin() + strlen(WhereTag), end);
	}
	std::string text(bytes.begin(), bytes.end());
	size_t at = 0;
	while (at < text.size())
	{
		const size_t end = std::min(text.find('\n', at), text.size());
		const std::string line = text.substr(at, end - at);
		at = end + 1;
		// base \t size \t mtime \t hash \t rel
		std::vector<std::string> parts;
		size_t from = 0;
		for (int i = 0; i < 4; i++)
		{
			const size_t tab = line.find('\t', from);
			if (tab == std::string::npos)
				break;
			parts.push_back(line.substr(from, tab - from));
			from = tab + 1;
		}
		if (parts.size() != 4 || from >= line.size())
			continue;
		Remembered r;
		r.base = parts[0];
		r.size = strtoull(parts[1].c_str(), nullptr, 10);
		r.mtime = strtol(parts[2].c_str(), nullptr, 10);
		r.hash = parts[3];
		out[line.substr(from)] = r;
	}
	return out;
}

void writeState(const std::string& path, const std::map<std::string, Remembered>& state, const std::string& where)
{
	std::string text = WhereTag + where + "\n";
	for (const auto& [rel, r] : state)
		text += r.base + "\t" + std::to_string(r.size) + "\t" + std::to_string(r.mtime) + "\t" + r.hash + "\t" + rel + "\n";
	const size_t slash = path.find_last_of('/');
	makeDir(path.substr(0, slash));
	writeFile(path, text.data(), text.size());
}

// The share's list: digest, size and the time it was sent, by relative path.
struct Listed
{
	std::string hash;
	uint64_t size = 0;
	int64_t time = 0;
};

std::map<std::string, Listed> parseManifest(const std::vector<uint8_t>& bytes)
{
	std::map<std::string, Listed> out;
	std::string text(bytes.begin(), bytes.end());
	size_t at = 0;
	while (at < text.size())
	{
		const size_t end = std::min(text.find('\n', at), text.size());
		const std::string line = text.substr(at, end - at);
		at = end + 1;
		const size_t a = line.find('\t'), b = a == std::string::npos ? a : line.find('\t', a + 1),
				c = b == std::string::npos ? b : line.find('\t', b + 1);
		if (c == std::string::npos)
			continue;
		Listed l;
		l.hash = line.substr(0, a);
		l.size = strtoull(line.substr(a + 1, b - a - 1).c_str(), nullptr, 10);
		l.time = strtol(line.substr(b + 1, c - b - 1).c_str(), nullptr, 10);
		out[line.substr(c + 1)] = l;
	}
	return out;
}

std::string manifestText(const std::map<std::string, Listed>& listed)
{
	std::string text;
	for (const auto& [rel, l] : listed)
		text += l.hash + "\t" + std::to_string(l.size) + "\t" + std::to_string(l.time) + "\t" + rel + "\n";
	return text;
}

// A file's time to the nanosecond, so that one written twice in a second is
// still seen to have changed.
int64_t nanoTime(const struct stat& st)
{
	return (int64_t)st.st_mtim.tv_sec * 1000000000ll + st.st_mtim.tv_nsec;
}

// Every file below `dir` on this console, by path relative to `top`. False
// when a folder or a file could not be looked at (a drive that fails): what
// is missing then says nothing.
bool walkLocal(const std::string& top, const std::string& rel, int depth, bool recurse, bool everything,
		std::map<std::string, std::pair<uint64_t, int64_t>>& out)
{
	DIR *dir = opendir((top + rel).c_str());
	if (dir == nullptr)
		return errno == ENOENT;
	std::vector<std::string> names;
	errno = 0;
	while (const dirent *entry = readdir(dir))
	{
		if (!skipped(entry->d_name))
			names.push_back(entry->d_name);
		errno = 0;
	}
	const bool whole = errno == 0;
	closedir(dir);
	if (!whole)
		return false;
	for (const std::string& name : names)
	{
		const std::string child = rel + name;
		struct stat st;
		if (stat((top + child).c_str(), &st) != 0)
		{
			if (errno != ENOENT)
				return false;
			continue;
		}
		if (S_ISDIR(st.st_mode))
		{
			if (recurse && depth < Depth && !leftOut(child + "/", everything)
					&& !walkLocal(top, child + "/", depth + 1, recurse, everything, out))
				return false;
		}
		else if (S_ISREG(st.st_mode) && !leftOut(child, everything) && name.find(".conflict-") == std::string::npos)
			out[child] = { (uint64_t)st.st_size, nanoTime(st) };
	}
	return true;
}

// A file put elsewhere on this console, on another drive too (a rename does
// not go from one to the other).
bool moveFile(const std::string& from, const std::string& to)
{
	if (rename(from.c_str(), to.c_str()) == 0)
		return true;
	std::vector<uint8_t> bytes;
	return readFile(from, bytes) && writeFile(to, bytes.data(), bytes.size()) && unlink(from.c_str()) == 0;
}

// Every file below `dir` on the share. False when a folder could not be
// listed (then nothing is decided from what is missing), and when the title
// closes meanwhile: a listing only reads, and a large folder over a slow
// share takes a request for each of its folders.
bool walkRemote(const std::string& top, const std::string& rel, int depth, bool recurse, bool everything,
		std::map<std::string, uint64_t>& out)
{
	if (stopAsked)
		return false;
	const unsigned before = smb::failures(), refusedBefore = smb::listRefusals();
	const std::vector<smb::Entry> entries = smb::list(top + rel);
	if (smb::failures() != before || smb::listRefusals() != refusedBefore)
		return false;
	for (const smb::Entry& entry : entries)
	{
		if (skipped(entry.name))
			continue;
		const std::string child = rel + entry.name;
		if (entry.directory)
		{
			if (recurse && depth < Depth && !leftOut(child + "/", everything)
					&& !walkRemote(top, child + "/", depth + 1, recurse, everything, out))
				return false;
		}
		else if (!leftOut(child, everything))
			out[child] = entry.size;
	}
	return true;
}

std::string stamp()
{
	const time_t now = time(nullptr);
	struct tm tm;
	localtime_r(&now, &tm);
	char text[32];
	strftime(text, sizeof(text), "%Y%m%d-%H%M", &tm);
	return text;
}

// Whether a folder is in the data folder, which holds what is remembered of it too.
bool inside(const std::string& folder)
{
	return folder.compare(0, rootDir.size(), rootDir) == 0;
}

// A folder elsewhere may be on a drive. With the drive out, the same path is
// an empty folder made anew on the console: a mark in the folder tells them
// apart (it is written once, with letters by chance, and synced nowhere).
std::string folderMark(const std::string& folder)
{
	if (inside(folder))
		return "";
	std::vector<uint8_t> bytes;
	if (readFile(folder + FolderMarkName, bytes) && !bytes.empty())
		return "\t" + hex(digest(bytes));
	struct timespec now;
	clock_gettime(CLOCK_REALTIME, &now);
	const std::string text = "PSSwanStation: which folder this is, for keeping it with a share or a cloud.\n"
			+ consoleName() + " " + hex((uint64_t)now.tv_sec * 1000000000ull + (uint64_t)now.tv_nsec) + "\n";
	bytes.assign(text.begin(), text.end());
	return writeFile(folder + FolderMarkName, text.data(), text.size()) ? "\t" + hex(digest(bytes)) : "\t-";
}

struct Report
{
	int pulled = 0, pushed = 0, removed = 0, conflicts = 0;
	bool failed = false;
	bool stopped = false;	// the title closed (askStop): the rest waits for the next sync
	std::string error;
};

// Both: kept the same both ways. Bring: the share's to here only. Send: this
// console's to the share only (the share follows it: what this console sent
// and has since removed goes; what it never sent is left).
enum class Way { Both, Bring, Send };

struct ShareStore : Store
{
	bool walk(const std::string& top, bool recurse, bool dataFolder, std::map<std::string, uint64_t>& out) override
	{
		return walkRemote(top + "/", "", 0, recurse, dataFolder, out);
	}
	bool walkUnder(const std::string& top, const std::string& under, bool recurse, bool dataFolder,
			std::map<std::string, uint64_t>& out) override
	{
		// Only that folder is listed: first whether it is there at all.
		const std::string name = under.substr(0, under.size() - 1);
		const unsigned before = smb::failures(), refusedBefore = smb::listRefusals();
		const std::vector<smb::Entry> entries = smb::list(top + "/");
		if (smb::failures() != before || smb::listRefusals() != refusedBefore)
			return false;
		if (std::none_of(entries.begin(), entries.end(), [&](const smb::Entry& e) { return e.directory && e.name == name; }))
			return true;
		return walkRemote(top + "/", under, 1, recurse, dataFolder, out);
	}
	bool read(const std::string& path, std::vector<uint8_t>& out) override { return smb::readWhole(path, out); }
	bool write(const std::string& path, const void *data, size_t size, std::string& error) override
	{
		return smb::writeFile(path, data, size, error);
	}
	bool remove(const std::string& path) override { return smb::remove(path); }
	std::string error() override { return smb::lastError(); }
	std::string name() override { return "the share"; }
};

// Keeps the folder `local` (a path on this console, ending in '/') and
// `remote` (a share's folder, without the trailing '/') the same.
// With `only`, just the files below those of its folders ("saves/"): the rest
// of the pair, its list and what this console remembers of it, stay as they are.
void syncPair(Store& store, const std::string& name, const std::string& local, const std::string& remote, Way way,
		bool recurse, bool dataFolder, Report& report, const std::vector<std::string>& only = {})
{
	if (stopAsked)
	{
		report.stopped = true;
		return;
	}
	const bool localThere = dirExists(local);
	makeDir(local);
	const std::string statePath = rootDir + "data/sync/" + name + ".state";
	// What this console remembers is of one share folder or one account: of
	// another (the share or its folder changed, another account signed in
	// to), every file here unchanged since looked removed there, and went to
	// data/sync/removed. Then it starts again, as a first sync does: nothing
	// is removed on either side, what differs is a conflict, both kept.
	// So too for another folder of this console's (one chosen anew, or in the
	// place of a USB drive that is not plugged in), or one that is not there
	// any more: it is empty, and every card went from the share with it.
	// (Up to build 32's first tests the console's folder was not written.)
	const std::string whereBefore = store.where() + "\t" + remote;
	const std::string where = whereBefore + "\t" + local + folderMark(local);
	std::string rememberedWhere;
	std::map<std::string, Remembered> state = readState(statePath, &rememberedWhere);
	const bool elsewhere = !rememberedWhere.empty() && rememberedWhere != where
			&& (rememberedWhere != whereBefore || !inside(local));
	if ((elsewhere || !localThere) && !state.empty())
	{
		diag::mark("files: %s: %s; started again (nothing removed)", name.c_str(),
				elsewhere ? "synced before with another place" : "its folder on this console was not there");
		state.clear();
	}
	const auto inScope = [&only](const std::string& rel) {
		return only.empty() || std::any_of(only.begin(), only.end(),
				[&rel](const std::string& under) { return rel.compare(0, under.size(), under) == 0; });
	};
	// The share.
	std::map<std::string, uint64_t> remoteFiles;
	bool listedAll = true;
	if (only.empty())
		listedAll = store.walk(remote, recurse, dataFolder, remoteFiles);
	else
		for (const std::string& under : only)
			listedAll = listedAll && store.walkUnder(remote, under, recurse, dataFolder, remoteFiles);
	if (!listedAll && stopAsked)
	{
		// Nothing was changed yet: this pair is left as it was.
		report.stopped = true;
		return;
	}
	if (!listedAll)
	{
		report.failed = true;
		report.error = store.name() + " could not be listed (" + store.error() + ")";
		return;
	}
	// What is not the user's (the list itself, a half-written file), whatever the storage listed.
	for (auto it = remoteFiles.begin(); it != remoteFiles.end();)
	{
		const size_t slash = it->first.find_last_of('/');
		const std::string fileName = slash == std::string::npos ? it->first : it->first.substr(slash + 1);
		if (skipped(fileName) || leftOut(it->first, dataFolder) || (!recurse && slash != std::string::npos))
			it = remoteFiles.erase(it);
		else
			++it;
	}
	std::map<std::string, Listed> listed;
	bool listThere = false;
	{
		std::vector<uint8_t> bytes;
		listThere = store.read(remote + "/" + ManifestName, bytes);
		if (listThere)
			listed = parseManifest(bytes);
	}
	// A share that has neither files nor the list this console left there is
	// not one everything was removed from: its folder was emptied, or another
	// disk is in its place. Started again, or every card here would follow it.
	if (remoteFiles.empty() && !listThere && std::any_of(state.begin(), state.end(),
			[&](const auto& entry) { return inScope(entry.first) && !entry.second.base.empty(); }))
	{
		diag::mark("files: %s: %s has nothing of it any more; started again (nothing removed)", name.c_str(),
				store.name().c_str());
		for (auto it = state.begin(); it != state.end();)
			it = inScope(it->first) ? state.erase(it) : std::next(it);
	}
	// The list as this console found it, and as it is there now by what this
	// one wrote. Another console may write it meanwhile: it is read again
	// before each writing, and only what this one changed is changed in it.
	const std::map<std::string, Listed> found = listed;
	std::map<std::string, Listed> written = listed;
	const auto writeList = [&](const std::map<std::string, Listed>& wanted, std::string& error) -> bool {
		const auto same = [](const std::map<std::string, Listed>& a, const std::map<std::string, Listed>& b,
				const std::string& rel) {
			const auto x = a.find(rel), y = b.find(rel);
			if (x == a.end() || y == b.end())
				return x == a.end() && y == b.end();
			return x->second.hash == y->second.hash && x->second.size == y->second.size && x->second.time == y->second.time;
		};
		std::map<std::string, Listed> list = wanted;
		std::vector<uint8_t> bytes;
		if (store.read(remote + "/" + ManifestName, bytes))
		{
			list = parseManifest(bytes);
			std::set<std::string> all;
			for (const auto& [rel, info] : written)
				all.insert(rel);
			for (const auto& [rel, info] : wanted)
				all.insert(rel);
			for (const std::string& rel : all)
			{
				if (same(written, wanted, rel))
					continue;
				const auto want = wanted.find(rel);
				// Taken off before a file was to be replaced, which it then was
				// not: back on, unless another console has put its own there.
				if (want != wanted.end() && written.count(rel) == 0 && same(found, wanted, rel) && list.count(rel) != 0)
					continue;
				if (want == wanted.end())
					list.erase(rel);
				else
					list[rel] = want->second;
			}
		}
		const std::string text = manifestText(list);
		if (!store.write(remote + "/" + ManifestName, text.data(), text.size(), error))
			return false;
		written = wanted;
		return true;
	};
	// This console.
	std::map<std::string, std::pair<uint64_t, int64_t>> localFiles;
	bool lookedAtAll = true;
	if (only.empty())
		lookedAtAll = walkLocal(local, "", 0, recurse, dataFolder, localFiles);
	else
		for (const std::string& under : only)
			lookedAtAll = lookedAtAll && walkLocal(local, under, 1, recurse, dataFolder, localFiles);
	if (!lookedAtAll)
	{
		report.failed = true;
		report.error = local + " could not be read on this console";
		return;
	}
	const auto localHash = [&](const std::string& rel) -> std::string {
		const auto it = localFiles.find(rel);
		if (it == localFiles.end())
			return "";
		Remembered& r = state[rel];
		if (!r.hash.empty() && r.size == it->second.first && r.mtime == it->second.second)
			return r.hash;
		std::vector<uint8_t> bytes;
		if (!readFile(local + rel, bytes))
			return "";
		r.size = it->second.first;
		r.mtime = it->second.second;
		r.hash = hex(digest(bytes));
		return r.hash;
	};
	std::set<std::string> names;
	for (const auto& [rel, size] : remoteFiles)
		names.insert(rel);
	for (const auto& [rel, info] : localFiles)
		names.insert(rel);
	for (const auto& [rel, r] : state)
		if (inScope(rel))
			names.insert(rel);
	bool manifestChanged = false;
	// Before the first file is replaced over there, the list is written
	// without those that will be: a sync that ends before its last list is
	// written (the network, a power cut) else leaves the old digest beside a
	// new card of the same size, and another console takes its own old card
	// for the current one and sends it over the new. A file the list does not
	// know is read to be known.
	bool unsettled = false;
	const auto unsettle = [&]() -> bool {
		if (unsettled)
			return true;
		std::map<std::string, Listed> sure = listed;
		for (const auto& [rel, info] : localFiles)
		{
			const auto l = sure.find(rel);
			if (l != sure.end() && localHash(rel) != l->second.hash)
				sure.erase(l);
		}
		if (sure.size() != listed.size())
		{
			std::string error;
			if (!writeList(sure, error))
			{
				report.failed = true;
				report.error = "the list of " + store.name() + " could not be written: " + error;
				return false;
			}
			manifestChanged = true;
		}
		unsettled = true;
		return true;
	};
	int done = 0;
	const int total = (int)names.size();
	for (const std::string& rel : names)
	{
		// The title closes: stopped between two files, never in one. What was
		// done so far is written down below, as at the end.
		if (stopAsked)
		{
			report.stopped = true;
			break;
		}
		done++;
		{
			std::lock_guard<std::mutex> lock(statusMutex);
			current.done = done;
			current.total = total;
			current.file.clear();
			current.bytes = 0;
			if (done % 16 == 0)
				statusText = format("%d of %d files", done, total);
		}
		const std::string lh = localHash(rel);
		if (lh.empty() && localFiles.count(rel) != 0)
		{
			// There, but it cannot be read: not a file that was removed.
			report.failed = true;
			report.error = local + rel + " could not be read on this console";
			break;
		}
		const auto onShare = remoteFiles.find(rel);
		std::string rh;
		bool unknown = false;
		if (onShare != remoteFiles.end())
		{
			const auto l = listed.find(rel);
			if (l != listed.end() && l->second.size == onShare->second)
				rh = l->second.hash;
			else
				unknown = true;		// put there by hand, or a sync that did not end
			if (unknown && !lh.empty() && way != Way::Send)
			{
				copying(rel, onShare->second);
				std::vector<uint8_t> theirs;
				if (!store.read(remote + "/" + rel, theirs))
				{
					report.failed = true;
					report.error = rel + " could not be read from " + store.name();
					break;
				}
				rh = hex(digest(theirs));
				listed[rel] = { rh, theirs.size(), (int64_t)time(nullptr) };
				manifestChanged = manifestChanged || way == Way::Both;
			}
		}
		const std::string base = state.count(rel) != 0 ? state[rel].base : "";
		const auto pull = [&]() -> bool {
			copying(rel, onShare != remoteFiles.end() ? onShare->second : 0);
			std::vector<uint8_t> bytes;
			if (!store.read(remote + "/" + rel, bytes))
			{
				report.failed = true;
				report.error = rel + " could not be read from " + store.name();
				return false;
			}
			const size_t slash = rel.find_last_of('/');
			if (slash != std::string::npos)
				makeDir(local + rel.substr(0, slash));
			if (!writeFile(local + rel, bytes.data(), bytes.size()))
			{
				report.failed = true;
				report.error = local + rel + " could not be written";
				return false;
			}
			struct stat st;
			stat((local + rel).c_str(), &st);
			Remembered& r = state[rel];
			r.hash = r.base = hex(digest(bytes));
			r.size = bytes.size();
			r.mtime = nanoTime(st);
			if (unknown || rh != r.hash)
			{
				// Not known to the list, or it said something else.
				listed[rel] = { r.hash, r.size, (int64_t)time(nullptr) };
				manifestChanged = manifestChanged || way == Way::Both;
			}
			report.pulled++;
			return true;
		};
		const auto push = [&]() -> bool {
			if (!unsettle())
				return false;
			copying(rel, localFiles[rel].first);
			std::vector<uint8_t> bytes;
			std::string error;
			if (!readFile(local + rel, bytes) || !store.write(remote + "/" + rel, bytes.data(), bytes.size(), error))
			{
				report.failed = true;
				report.error = rel + ": " + (error.empty() ? std::string("could not be read here") : error);
				return false;
			}
			state[rel].base = lh;
			// The time the file was changed here, which a conflict is decided by.
			listed[rel] = { lh, bytes.size(), localFiles[rel].second / 1000000000ll };
			manifestChanged = true;
			report.pushed++;
			return true;
		};
		bool ok = true;
		if (way == Way::Send)
		{
			if (!lh.empty())
			{
				if (onShare == remoteFiles.end() || unknown || lh != rh)
					ok = push();
				else
					state[rel].base = lh;
			}
			else if (onShare != remoteFiles.end() && !base.empty() && !unknown && rh == base)
			{
				// Sent from here once, and gone here since.
				if (store.remove(remote + "/" + rel))
				{
					listed.erase(rel);
					manifestChanged = true;
					report.removed++;
				}
				state.erase(rel);
			}
			else if (onShare == remoteFiles.end())
			{
				state.erase(rel);
				if (listed.erase(rel) != 0)
					manifestChanged = true;
			}
		}
		else if (!lh.empty() && onShare != remoteFiles.end())
		{
			if (lh == rh)
				state[rel].base = lh;
			else if (lh == base)
				ok = pull();
			else if (rh == base || way == Way::Bring)
				ok = way == Way::Both ? push() : pull();
			else
			{
				// Changed on both sides: the one changed last is kept, the other beside it.
				const int64_t localTime = localFiles[rel].second / 1000000000ll, remoteTime = listed[rel].time;
				const std::string aside = local + rel + ".conflict-" + stamp();
				report.conflicts++;
				copying(rel, onShare->second);
				if (localTime >= remoteTime)
				{
					// The other copy is kept first: when it cannot be, the
					// share's stays as it is (a push would lose it).
					std::vector<uint8_t> theirs;
					if (!store.read(remote + "/" + rel, theirs))
					{
						report.failed = true;
						report.error = rel + " could not be read from " + store.name() + " to keep it beside this one";
						ok = false;
					}
					else if (!writeFile(aside, theirs.data(), theirs.size()))
					{
						report.failed = true;
						report.error = aside + " could not be written";
						ok = false;
					}
					else
						ok = push();
				}
				else
				{
					if (rename((local + rel).c_str(), aside.c_str()) != 0)
					{
						report.failed = true;
						report.error = local + rel + " could not be kept beside the share's copy";
						ok = false;
					}
					else if (!(ok = pull()))
						rename(aside.c_str(), (local + rel).c_str());	// this one stays in use
				}
				if (ok)
					diag::mark("files: %s changed here and on the share: the newer kept, the other as %s", rel.c_str(),
							aside.c_str());
			}
		}
		else if (!lh.empty())
		{
			// Here only.
			if (!base.empty() && lh == base && way == Way::Both)
			{
				// Removed from the share since: removed here too, into data/sync/removed.
				const std::string away = rootDir + "data/sync/removed/" + name + "/" + rel;
				makeDir(away.substr(0, away.find_last_of('/')));
				if (moveFile(local + rel, away))
				{
					state.erase(rel);
					report.removed++;
				}
				else
				{
					report.failed = true;
					report.error = local + rel + " could not be moved to " + away;
					ok = false;
				}
			}
			else if (way == Way::Both)
				ok = push();
		}
		else if (onShare != remoteFiles.end())
		{
			// On the share only.
			if (!base.empty() && !unknown && rh == base && way == Way::Both)
			{
				if (store.remove(remote + "/" + rel))
				{
					listed.erase(rel);
					manifestChanged = true;
					state.erase(rel);
					report.removed++;
				}
			}
			else
				ok = pull();
		}
		else
		{
			// Neither has it any more.
			state.erase(rel);
			if (listed.erase(rel) != 0)
				manifestChanged = true;
		}
		if (!ok)
			break;
	}
	copying("", 0);
	if (manifestChanged && way != Way::Bring)
	{
		std::string error;
		if (!writeList(listed, error) && !report.failed)
		{
			report.failed = true;
			report.error = "the share's list could not be written: " + error;
		}
	}
	writeState(statePath, state, where);
}

// What to keep the same, as it is set now.
bool shareWanted()
{
	const options::Frontend& f = options::frontend();
	return !smb::filesFolder().empty() && (f.filesAt == 3 || f.cardsOnShare || f.coversFromShare);
}

// The cloud's part (cloud.cpp): the memory cards, and the save states when
// asked, in folders of those names in the app's own folder there.
std::string runCloud()
{
	std::unique_ptr<Store> store = cloud::openStore();
	if (!store)
		return "";
	Report report;
	say("Memory cards, " + store->name());
	syncPair(*store, "cloud-memory-cards", host::cardsFolder(), "memory cards", Way::Both, false, false, report);
	if (options::frontend().cloudStates && !report.failed && !report.stopped)
	{
		say("Save states, " + store->name());
		syncPair(*store, "cloud-save-states", host::statesFolder(), "save states", Way::Both, false, false, report);
	}
	std::string summary;
	if (report.failed)
		summary = store->name() + ": not brought up to date: " + report.error + ".";
	else if (report.stopped)
		summary = store->name() + format(": stopped as PSSwanStation closed (%d brought here, %d sent); the rest at the "
				"next start.", report.pulled, report.pushed);
	else if (report.pulled + report.pushed + report.removed == 0)
		summary = store->name() + ": up to date.";
	else
		summary = store->name() + format(": %d brought here, %d sent%s.", report.pulled, report.pushed,
				report.removed > 0 ? format(", %d removed", report.removed).c_str() : "");
	if (report.conflicts > 0)
	{
		summary += format(" %d file(s) had changed here and there: the newer is in use, the other kept beside it as "
				".conflict-<date>.", report.conflicts);
		conflictsSeen += report.conflicts;
	}
	return summary;
}

// `quick`: after a game, only what a game changes, its memory card and save
// states; everything else (covers, the other folders, the cards' backups)
// waits for the next start or "Bring my files up to date now".
void runOnce(const char *why, bool quick)
{
	std::lock_guard<std::mutex> lock(runMutex);
	const std::string files = smb::filesFolder();
	const options::Frontend& f = options::frontend();
	const bool toShare = shareWanted(), toCloud = cloud::service() != cloud::None;
	if (!toShare && !toCloud)
		return;
	busy = true;
	std::string cloudSummary;
	if (toCloud)
	{
		cloudSummary = runCloud();
		diag::mark("files: %s (%s)", cloudSummary.c_str(), why);
	}
	if (!toShare)
	{
		std::lock_guard<std::mutex> l(statusMutex);
		lastText = cloudSummary;
		statusText.clear();
		busy = false;
		return;
	}
	say("Asking the share");
	Report report;
	ShareStore share;
	if (quick)
	{
		say("Memory cards and states");
		if (f.filesAt == 3)
			syncPair(share, "all-data", rootDir + "data/", files + "/data", Way::Both, true, true, report,
					{ "saves/", "states/" });
		else if (f.cardsOnShare)
			syncPair(share, "memory-cards", host::cardsFolder(), files + "/memory cards", Way::Both, false, false, report);
	}
	else if (f.filesAt == 3)
		for (const char *folder : everyFolder)
		{
			say(std::string("Your ") + folder);
			syncPair(share, std::string("all-") + folder, rootDir + folder + "/", files + "/" + folder, Way::Both, true,
					strcmp(folder, "data") == 0, report);
			if (report.failed || report.stopped)
				break;
		}
	else
	{
		if (f.cardsOnShare)
		{
			say("Memory cards");
			syncPair(share, "memory-cards", host::cardsFolder(), files + "/memory cards", Way::Both, false, false, report);
		}
		if (f.coversFromShare && !report.failed && !report.stopped)
		{
			say("Covers");
			syncPair(share, "covers", folders::folder(folders::Covers), files + "/covers", Way::Both, true, false, report);
		}
	}
	// The cards' backups, from wherever the cards are kept on the share.
	if (!quick && (f.filesAt == 3 || f.cardsOnShare) && !report.failed && !report.stopped)
	{
		say("Card backups");
		syncPair(share, "card-backups", host::cardsFolder() + "backups/", files + "/card backups/" + consoleName(), Way::Send,
				true, false, report);
	}
	std::string summary;
	if (report.failed)
		summary = "Not brought up to date: " + report.error + ".";
	else if (report.stopped)
		summary = format("Stopped as PSSwanStation closed: %d brought here, %d sent to the share%s; the rest at the next "
				"start.", report.pulled, report.pushed, report.removed > 0 ? format(", %d removed", report.removed).c_str() : "");
	else if (report.pulled + report.pushed + report.removed == 0)
		summary = "Up to date: nothing had changed.";
	else
		summary = format("Up to date: %d brought here, %d sent to the share%s.", report.pulled, report.pushed,
				report.removed > 0 ? format(", %d removed", report.removed).c_str() : "");
	if (report.conflicts > 0)
	{
		summary += format(" %d file(s) had changed here and on the share: the newer is in use, the other kept beside "
				"it as .conflict-<date>.", report.conflicts);
		conflictsSeen += report.conflicts;
	}
	diag::mark("files: %s (%s)", summary.c_str(), why);
	if (!cloudSummary.empty())
		summary += " " + cloudSummary;
	{
		std::lock_guard<std::mutex> l(statusMutex);
		lastText = summary;
		statusText.clear();
	}
	busy = false;
}

void runAsync(const char *why, bool quick = false)
{
	if (busy.exchange(true))
		return;
	if (worker.joinable())
		worker.join();
	worker = std::thread([why, quick] {
		tuning::setThread(tuning::Role::Background);
		runOnce(why, quick);
		busy = false;
	});
}

} // namespace

bool wanted()
{
	return shareWanted() || cloud::service() != cloud::None;
}

void startUp()
{
	if (wanted())
		runAsync("start");
}

// Sync Now asked for while a game ran: everything when it closes, not only
// what a game changes.
std::atomic<bool> askedInGame{false};

void gameClosed()
{
	const bool asked = askedInGame.exchange(false);
	if (wanted())
		runAsync(asked ? "asked for while the game ran" : "a game closed", !asked);
}

void now()
{
	// Nothing is sent or brought while a game runs (its memory card is open):
	// Sync Now in the menu over a game, or a sign-in finished there, waits for
	// the sync when the game closes.
	if (host::running())
	{
		std::lock_guard<std::mutex> lock(statusMutex);
		lastText = "Waits for the game to close: the files are brought up to date then.";
		diag::mark("files: asked for while a game runs: done when it closes");
		askedInGame = true;
		return;
	}
	runAsync("asked for");
}

bool working()
{
	return busy;
}

void finish()
{
	if (worker.joinable())
		worker.join();
}

void askStop()
{
	if (busy && !stopAsked.exchange(true))
		diag::mark("files: the title closes: the sync stops after the file it is copying (%s)", status().c_str());
}

Progress progress()
{
	std::lock_guard<std::mutex> lock(statusMutex);
	return current;
}

std::string status()
{
	std::lock_guard<std::mutex> lock(statusMutex);
	if (busy)
		return statusText.empty() ? std::string("Working") : statusText;
	return lastText;
}

int conflicts()
{
	return conflictsSeen;
}

}
