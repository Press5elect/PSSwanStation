/*
	PSSwanStation - where the files are: the user's folders, the move outside
	the title's folder, the start marker, the display mode in param.json.

	SPDX-FileCopyrightText: 2026 Press5elect
	SPDX-License-Identifier: GPL-3.0-or-later

	The title's folder holds the program and, unless told otherwise, everything
	the user has: games, BIOS, covers, cheats, memory cards, states, settings.
	Replacing that folder with a new build then replaces those too. With "keep
	my files outside the title folder" on they live in /data/psswanstation
	instead, which the console's sandbox hides from a title: it can only be
	used on a start that left the sandbox (ps5/platform_ps5.cpp). The first
	start in a new place copies there what the last place holds and the new
	one does not (files-last.txt in the title's folder names the last); the
	copies in the old place stay, untouched from then on, and nothing that is
	in the new place already is written over.

	The start marker is a file written when a start begins and removed once
	the library has been on the screen for a while. Finding it at a start
	means the last one did not get that far, and this one is made without
	leaving the sandbox and at 59.94 Hz, whatever the settings say.

	The display mode a title gets is what its sce_sys/param.json declares
	(attribute3), read by the console and by the graphics driver when the
	title starts. The setting is kept there: changing it rewrites that one
	number, and the next start has the mode.
*/
#include "fe.h"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <mutex>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

namespace fe::storage
{
namespace
{

// What a user keeps, of the title folder's own folders and files.
const char *const userFolders[] = { "bios", "covers", "cheats", "data", "textures", "music", "borders", "layouts",
		"memcards", "mods", "themes", "media" };
const char *const userFiles[] = { "network.cfg" };

bool copyFile(const std::string& from, const std::string& to)
{
	FILE *in = fopen(from.c_str(), "rb");
	if (in == nullptr)
		return false;
	const std::string temporary = to + ".tmp";
	FILE *out = fopen(temporary.c_str(), "wb");
	if (out == nullptr)
	{
		fclose(in);
		return false;
	}
	struct stat st = {};
	const bool dated = fstat(fileno(in), &st) == 0;
	static char block[1 << 20];
	bool ok = true;
	size_t got;
	while ((got = fread(block, 1, sizeof(block), in)) > 0)
		if (fwrite(block, 1, got, out) != got)
		{
			ok = false;
			break;
		}
	ok = ferror(in) == 0 && ok;
	fclose(in);
	ok = fclose(out) == 0 && ok;
	if (!ok || rename(temporary.c_str(), to.c_str()) != 0)
	{
		unlink(temporary.c_str());
		return false;
	}
	chmod(to.c_str(), 0666);
	// The file's own time: the newest state is the quick slot, and a card kept
	// with a cloud or a share is compared by it.
	if (dated)
	{
		struct timeval times[2] = {};
		times[0].tv_sec = times[1].tv_sec = st.st_mtime;
		utimes(to.c_str(), times);
	}
	return true;
}

// Copies what `to` does not have yet. Counts the files copied and the ones
// that could not be.
void copyTree(const std::string& from, const std::string& to, int depth, int& copied, int& failed)
{
	DIR *dir = opendir(from.c_str());
	if (dir == nullptr)
	{
		if (errno != ENOENT)
			failed++;
		return;
	}
	makeDir(to);
	std::vector<std::string> names;
	while (const dirent *entry = readdir(dir))
	{
		const std::string name = entry->d_name;
		if (name != "." && name != ".." && name.size() < 240)
			names.push_back(name);
	}
	closedir(dir);
	for (const std::string& name : names)
	{
		const std::string source = from + "/" + name, target = to + "/" + name;
		struct stat st;
		if (stat(source.c_str(), &st) != 0)
			continue;
		if (S_ISDIR(st.st_mode))
		{
			if (depth < 6)
				copyTree(source, target, depth + 1, copied, failed);
		}
		else if (S_ISREG(st.st_mode) && !fileExists(target))
		{
			// A file left half written by something else is not a user's file,
			// and neither is the mark of a start under way.
			if ((name.size() > 4 && name.compare(name.size() - 4, 4, ".tmp") == 0) || name == ".starting")
				continue;
			(copyFile(source, target) ? copied : failed)++;
		}
	}
}

// files-last.txt's word for the title's folder, whose path is another in and
// outside the sandbox.
constexpr const char *TitleFolder = "title";

std::string markerPath(const std::string& app)
{
	return app + "data/.starting";
}

// Where the number after `key` ("attribute3" unless named) is in the file's
// text: its first character and the one after its last. False when the key is
// not there.
bool findAttribute(const std::string& text, size_t& first, size_t& end, const char *key = "\"attribute3\"")
{
	size_t at = text.find(key);
	if (at == std::string::npos)
		return false;
	at = text.find(':', at);
	if (at == std::string::npos)
		return false;
	at++;
	while (at < text.size() && (text[at] == ' ' || text[at] == '\t'))
		at++;
	first = at;
	while (at < text.size() && ((text[at] >= '0' && text[at] <= '9') || text[at] == 'x' || text[at] == 'X'
			|| (text[at] >= 'a' && text[at] <= 'f') || (text[at] >= 'A' && text[at] <= 'F')))
		at++;
	end = at;
	return end > first;
}

}

// attribute3 for each display mode: nothing; the 120 Hz bit as the titles
// proven at 119.88 Hz declare it (0x80040); the 120 Hz bit with the one
// titles that take a variable refresh rate declare (0x40040), which the
// graphics driver's notes name and no title on this foundation has run yet.
constexpr unsigned long attributes[3] = { 0, 0x80040, 0x40040 };

void makeFolders(const std::string& root)
{
	for (const char *sub : { "", "bios", "games", "covers", "cheats", "data", "logs", "data/saves", "data/states",
			"data/game-options", "data/cheats", "data/cache", "textures", "music", "borders", "layouts", "memcards",
			"memcards/import", "memcards/export", "mods", "themes", "media" })
		makeDir(root + sub);
}

bool keptElsewhere(const std::string& appDir)
{
	std::vector<uint8_t> bytes;
	if (!readFile(appDir + "files-last.txt", bytes))
		return false;
	const std::string last = trim(std::string(bytes.begin(), bytes.end()));
	return !last.empty() && last != TitleFolder;
}

int migrate(const std::string& appDir, const std::string& legacy, const std::string& to)
{
	const std::string done = to + ".migrated", lastFile = appDir + "files-last.txt";
	std::vector<uint8_t> bytes;
	const std::string last = readFile(lastFile, bytes) ? trim(std::string(bytes.begin(), bytes.end())) : std::string();
	const std::string here = to == appDir ? TitleFolder : to;
	if (last == here)
		return 0;
	const std::string from = last.empty() ? legacy : last == TitleFolder ? appDir : last;
	const auto remember = [&] {
		const std::string line = here + "\n";
		writeFile(lastFile, line.data(), line.size());
	};
	// A place in use before this file was kept: it has what there was then.
	if (from == to || (last.empty() && fileExists(done)))
	{
		remember();
		return 0;
	}
	if (!dirExists(from))
	{
		diag::mark("storage: the files were kept in %s, which is not there now: nothing was copied from it", from.c_str());
		remember();
		return 0;
	}
	makeDir(to);
	int copied = 0, failed = 0;
	for (const char *folder : userFolders)
		copyTree(from + folder, to + folder, 0, copied, failed);
	for (const char *file : userFiles)
		if (fileExists(from + file) && !fileExists(to + file))
			(copyFile(from + file, to + file) ? copied : failed)++;
	diag::mark("storage: %d file(s) copied from %s to %s, %d could not be", copied, from.c_str(), to.c_str(), failed);
	// Only a copy that was whole is not made again.
	if (failed == 0)
	{
		remember();
		if (to == appDir)
			return copied;
		const std::string note = "The files of " + from + " were copied here.\n";
		writeFile(done, note.data(), note.size());
	}
	return copied;
}

namespace
{
// chosenFolder()'s answer, read once per title folder: the settings page asks
// for it on every frame it shows. setChosenFolder() keeps it up to date.
std::mutex chosenMutex;
std::string chosenFor, chosenCached;
bool chosenRead;

std::string readChosen(const std::string& appDir)
{
	std::vector<uint8_t> bytes;
	if (!readFile(appDir + "files-folder.txt", bytes))
		return std::string();
	std::string folder(bytes.begin(), bytes.end());
	const size_t end = folder.find_first_of("\r\n");
	if (end != std::string::npos)
		folder.resize(end);
	while (!folder.empty() && (folder.back() == ' ' || folder.back() == '\t'))
		folder.pop_back();
	if (folder.empty() || folder[0] != '/')
		return std::string();
	if (folder.back() != '/')
		folder += '/';
	return folder;
}

void rememberChosen(const std::string& appDir, const std::string& folder)
{
	std::lock_guard<std::mutex> lock(chosenMutex);
	chosenFor = appDir;
	chosenCached = folder;
	chosenRead = true;
}
}

std::string chosenFolder(const std::string& appDir)
{
	{
		std::lock_guard<std::mutex> lock(chosenMutex);
		if (chosenRead && chosenFor == appDir)
			return chosenCached;
	}
	const std::string folder = readChosen(appDir);
	rememberChosen(appDir, folder);
	return folder;
}

bool setChosenFolder(const std::string& appDir, const std::string& folderGiven, std::string& why)
{
	const std::string file = appDir + "files-folder.txt";
	if (folderGiven.empty())
	{
		unlink(file.c_str());
		rememberChosen(appDir, std::string());
		return true;
	}
	std::string folder = folderGiven;
	if (folder.back() != '/')
		folder += '/';
	const auto within = [&folder](const std::string& other) {
		return !other.empty() && folder.compare(0, other.size(), other) == 0;
	};
	if (folder[0] != '/')
		why = "it is not a whole path";
	else if (within(appDir))
		why = "it is in the title's folder (for that, choose The title's folder)";
	else if (within(OutsideDir))
		why = std::string("it is in ") + OutsideDir + " (for that folder, choose On the console, outside it)";
	else
	{
		// Written to, as the files will be.
		const std::string probe = folder + ".psswanstation-write-test";
		if (!writeFile(probe, "1", 1))
			why = "it cannot be written to";
		unlink(probe.c_str());
	}
	if (!why.empty())
		return false;
	const std::string line = folder + "\n";
	if (!writeFile(file, line.data(), line.size()))
	{
		why = "the title's folder cannot be written to";
		return false;
	}
	rememberChosen(appDir, folder);
	return true;
}

int displayModeIn(const std::string& paramJson)
{
	std::vector<uint8_t> bytes;
	if (!readFile(paramJson, bytes))
		return -1;
	const std::string text(bytes.begin(), bytes.end());
	size_t first = 0, end = 0;
	if (!findAttribute(text, first, end))
		return -1;
	const unsigned long value = strtoul(text.substr(first, end - first).c_str(), nullptr, 0);
	for (int mode = 0; mode < 3; mode++)
		if (value == attributes[mode])
			return mode;
	return -1;
}

bool syncDisplayMode(const std::string& paramJson, int displayMode)
{
	if (displayMode < 0 || displayMode > 2)
		return false;
	std::vector<uint8_t> bytes;
	if (!readFile(paramJson, bytes))
		return false;
	std::string text(bytes.begin(), bytes.end());
	size_t first = 0, end = 0;
	if (!findAttribute(text, first, end))
		return false;
	if (strtoul(text.substr(first, end - first).c_str(), nullptr, 0) == attributes[displayMode])
		return false;
	text.replace(first, end - first, std::to_string(attributes[displayMode]));
	if (!writeFile(paramJson, text.data(), text.size()))
	{
		diag::mark("storage: %s could not be written", paramJson.c_str());
		return false;
	}
	// As the console wants a title's files: readable and runnable by all.
	chmod(paramJson.c_str(), 0777);
	diag::mark("storage: the display mode in %s is now %d (attribute3 %#lx), from the next start", paramJson.c_str(),
			displayMode, attributes[displayMode]);
	return true;
}

// HDR output's bit of param.json's "attribute" (as OGBox 0.0.9 declares it):
// VideoOut takes HDR10 framebuffers only from a title that carries it
// (0x80290003 without it), and the console then puts the TV into HDR while the
// title runs, so it is declared only while HDR output is on.
constexpr unsigned long HdrAttribute = 0x20000000;

bool hdrIn(const std::string& paramJson)
{
	std::vector<uint8_t> bytes;
	if (!readFile(paramJson, bytes))
		return false;
	const std::string text(bytes.begin(), bytes.end());
	size_t first = 0, end = 0;
	if (!findAttribute(text, first, end, "\"attribute\""))
		return false;
	return (strtoul(text.substr(first, end - first).c_str(), nullptr, 0) & HdrAttribute) != 0;
}

bool syncHdr(const std::string& paramJson, bool hdr)
{
	std::vector<uint8_t> bytes;
	if (!readFile(paramJson, bytes))
		return false;
	std::string text(bytes.begin(), bytes.end());
	size_t first = 0, end = 0;
	if (!findAttribute(text, first, end, "\"attribute\""))
		return false;
	const unsigned long was = strtoul(text.substr(first, end - first).c_str(), nullptr, 0);
	const unsigned long now = hdr ? (was | HdrAttribute) : (was & ~HdrAttribute);
	if (now == was)
		return false;
	text.replace(first, end - first, std::to_string(now));
	if (!writeFile(paramJson, text.data(), text.size()))
	{
		diag::mark("storage: %s could not be written", paramJson.c_str());
		return false;
	}
	chmod(paramJson.c_str(), 0777);
	diag::mark("storage: HDR output %s in %s (attribute %#lx), from the next start", hdr ? "declared" : "no longer declared",
			paramJson.c_str(), now);
	return true;
}

bool startBegan(const std::string& app)
{
	const std::string marker = markerPath(app);
	const bool unfinished = fileExists(marker);
	makeDir(app + "data");
	const char note[] = "A start of PSSwanStation is under way. Left behind, it means that start did not finish.\n";
	FILE *f = fopen(marker.c_str(), "w");
	if (f != nullptr)
	{
		fwrite(note, 1, sizeof(note) - 1, f);
		fclose(f);
		chmod(marker.c_str(), 0666);
	}
	return unfinished;
}

void startCompleted(const std::string& app)
{
	unlink(markerPath(app).c_str());
}

}
