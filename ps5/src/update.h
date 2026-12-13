/*
	PSSwanStation - the updater: a newer build from the releases page, put in
	place of this one.

	SPDX-FileCopyrightText: 2026 Press5elect
	SPDX-License-Identifier: GPL-3.0-or-later

	The releases are GitHub's, of the repository this title's source is in:
	each has the title's folder as a ZIP (PSSwanStation-PS5-PPSA99248-buildN.zip,
	the folder PPSA99248 inside), and may have that file's SHA-256 beside it
	(<the ZIP's name>.sha256).

	The way it is done is PS5_RetroArch's, which was proven on a console: the
	ZIP is downloaded into <title folder>/.update, checked, and the program's
	files unpacked beside it; installing renames each old file into
	.update/backup and the new one into its place (a rename works on a file
	that is running), keeps a journal so that a start after a power cut puts
	the old files back, and then the title closes. The user's own files (games,
	BIOS, covers, cheats, data, network.cfg, frontend.cfg) are never in the set
	that is replaced.

	Build 30 (after OGBox (OGBox by Press5elect) 4bd791d, 7f8268c, 4564298; the
	keeping idea after ProsperoEden): the old files an install replaced are
	kept in <title folder>/.previous/ (one build: the next update replaces
	them), with a manifest of their sizes and SHA-256 digests, when the drive
	has room for them. goBack() puts them back through the same journaled
	install and takes away what the update added; it refuses a kept copy that
	is incomplete or damaged. skip() remembers that the offered build is not
	wanted (Setup::skipFile): a check then says `skipped` for it, and a newer
	release is not skipped.
*/
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace fe::update
{

enum class State
{
	Idle,
	Checking,
	UpToDate,		// the newest release is this build, or older
	Available,		// a newer one: build, name, notes
	NoRelease,		// the repository has no release with a build in it
	Downloading,	// done of total bytes
	Verifying,		// the checksum, the ZIP, unpacking
	Ready,			// unpacked beside the title: install() puts it in place
	Installed,		// in place: the title must close now
	Failed,			// error says why; nothing was changed
};

struct Status
{
	State state = State::Idle;
	int build = 0;				// the release's build number
	std::string name;			// "Build 10"
	std::string notes;			// the release's text, plain
	std::string error;
	uint64_t done = 0, total = 0;
	double speed = 0;			// bytes a second while downloading
	bool reinstall = false;		// UpToDate: the newest release can be put in place again
	bool skipped = false;		// Available: this build was skipped (skip()); a newer one is not
	bool rollback = false;		// Verifying, Installed, Failed: goBack()'s, not an update's
	// The build kept from before the last update (goBack() puts it back), and
	// its files' bytes. 0: none, one that is incomplete, or one kept by an
	// update to another build than the one that runs.
	int previous = 0;
	uint64_t previousBytes = 0;
};

struct Setup
{
	std::string appDir;			// the title's folder, with a trailing '/'
	int build = 0;				// the running build
	std::string titleId;		// "PPSA99248"
	// "https://api.github.com/repos/<owner>/<repository>/releases/latest"
	std::string latestUrl;
	// One HTTP(S) GET into memory (platform::httpGet).
	std::function<int(const std::string& url, std::vector<uint8_t>& out, unsigned seconds)> httpGet;
	// One HTTP(S) GET into a file, telling how far it is; false stops it.
	// Returns the status code or -1.
	std::function<int(const std::string& url, const std::string& path, uint64_t limit,
			const std::function<bool(uint64_t done, uint64_t total)>& progress)> httpDownload;
	// Where skip() remembers the build skipped; empty: not remembered.
	std::string skipFile;
	// The bytes free on the drive of a folder, -1 when not known; empty:
	// statvfs() is asked.
	std::function<int64_t(const std::string& folder)> freeBytes;
};

// Once at start-up, before anything else looks at the title's files: an
// install that a power cut interrupted is undone, and what an earlier update
// left in .update is removed. True when something was put back.
bool recover(const std::string& appDir);
void init(const Setup& setup);
// Asks the releases page, on a thread of its own. Does nothing while a
// download or an install is going on.
void check();
// Downloads, checks and unpacks the release that check() found.
void download();
// Up to date: downloads the newest release all the same, to put it in place
// again.
void reinstall();
// Stops a download (the state goes back to Available).
void cancel();
// Puts the new files in place. True: done, close the title. False: the old
// files are back and status().error says why.
bool install();
Status status();
// Available: this build is not wanted. Remembered (Setup::skipFile); a newer
// one is offered.
void skip();
// Puts the build kept from before the last update back (Status::previous), on
// the worker's thread: its files are checked against their digests
// (Verifying, rollback), then put in place as install() puts an update's,
// with the same journal. Installed: done, close the title. Failed: error says
// why, and the title's files are as they were. Does nothing while a check, a
// download or an install is going on or waits.
void goBack();

// The build number in a release's tag or file name ("build10", "v10",
// "PSSwanStation-PS5-PPSA99248-build10.zip"): the last run of digits after
// "build", else the last run of digits. 0 when there is none.
int buildNumberIn(const std::string& text);

}
