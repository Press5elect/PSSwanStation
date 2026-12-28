/*
	PSSwanStation - the console: folders, the sandbox, the log, the end.

	SPDX-FileCopyrightText: 2026 Press5elect
	SPDX-License-Identifier: GPL-3.0-or-later

	Start-up, in the order PSFlyCast's shell/ps5/ps5_main.cpp found to work:
	  1. The crash report and the first marks.
	  2. The frontend's options, read from the title's folder as the sandbox
	     shows it (/app0), and the start marker (storage.cpp): after a start
	     that did not finish, this one is made as plainly as can be.
	  3. With "USB drives" or "keep my files outside the title folder" on, the
	     title asks to be let out of its sandbox, so that /mnt/usb0-7 and /data
	     can be reached. The title's own helper does it (sandbox-elevator.elf,
	     ps5/elevator, as Crux2 and OGBox have it), sent to the ELF loader on
	     port 9021: the console's root, with its references traded so that
	     the title's exit leaves the root's counts right. It has to happen
	     before any other thread exists. (Before build 28 a resident Lapy
	     service was asked first, then Lapy's one-shot helper; an older Lapy
	     service leaves the sandbox without counting the root, which in time
	     takes the console down, and the title cannot tell which answered.)
	  4. The title's folder as this process now sees it, and the root folder
	     the user's files are in: the title's folder, or /data/psswanstation.
	  5. The boot log, the folders (0777, so the console's FTP server can reach
	     them), the modes of what earlier runs left, RADV's shader cache
	     folder, the display mode in param.json, and stdout/stderr in
	     logs/psswanstation.log.
	A title must not exit(): the shell is asked to close it.
*/
#include "fe.h"
#include "sinden.h"
#include "folders.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <mutex>
#include <ps5platform/exec.h>
#if __has_include(<ps5platform/heap.h>)
#include <ps5platform/heap.h>
#endif
#include <ps5platform/kernel.h>
#include <string>
#include <sys/stat.h>
#include <thread>
#include <time.h>
#include <unistd.h>
#include <vector>

extern "C"
{
int sceSystemServiceHideSplashScreen(void);
int sceSystemServiceLoadExec(const char *path, const char *const *argv);
// SceSystemServiceStatus: an int (events waiting), then whether the system's
// menu is over the title, whether it runs in the background, and room.
int sceSystemServiceGetStatus(void *status);
int sceKernelAvailableFlexibleMemorySize(size_t *size);
int sceKernelAvailableDirectMemorySize(int64_t searchStart, int64_t searchEnd, size_t alignment, int64_t *physAddrOut,
		size_t *sizeOut);
}

#include "elevation/elevation.hpp"

extern "C"
{
int sceKernelConvertUtcToLocaltime(int64_t utc, int64_t *local, void *zone, uint64_t *summerTime);
int sceKernelGetModuleList(int32_t *handles, size_t capacity, size_t *count);
int sceKernelGetModuleInfo(int32_t handle, void *info);
extern const char __executable_start[];		// the title's first byte (the linker's)
}

namespace fe::diag
{
void setNotifications(bool show);
}

namespace fe::platform
{
void padOpen();

namespace
{
bool elevated;
std::string logDir;		// where the logs are written (the title's folder, or a USB drive's)
bool safeStart;
bool outsideUsed;
std::string outsideWhy;
std::string drivesWhy;		// drivesProblem()

bool hasFile(const std::string& path)
{
	struct stat st;
	return stat(path.c_str(), &st) == 0;
}

// Whether /dev shows an optical drive (cd0, cd1...).
// cd0 alone does not count: on a console with a drive of its own that is
// its drive, which reads no CD, and a /dev that shows it may still not show
// a USB drive plugged in later. The elevator is sent then too.
bool devHasDrives()
{
	bool found = false;
	if (DIR *dir = opendir("/dev"))
	{
		while (const dirent *entry = readdir(dir))
			if (std::strncmp(entry->d_name, "cd", 2) == 0 && std::strcmp(entry->d_name, "cd0") != 0)
				found = true;
		closedir(dir);
	}
	return found;
}

bool writableDir(const std::string& dir)
{
	mkdir(dir.c_str(), 0777);
	const std::string probe = dir + "/.write-test";
	FILE *f = fopen(probe.c_str(), "w");
	if (f == nullptr)
		return false;
	fclose(f);
	unlink(probe.c_str());
	return true;
}

// Everything the title keeps in its folder stays reachable over FTP, which
// is another process: folders 0777 and files 0666, whatever the umask gave
// them. Only what differs is changed. The games are the user's own files and
// are left alone, as are the title's.
void repairModes(const std::string& dir, int depth)
{
	DIR *list = opendir(dir.c_str());
	if (list == nullptr)
		return;
	std::vector<std::string> names;
	while (const dirent *entry = readdir(list))
	{
		const std::string name = entry->d_name;
		if (name != "." && name != "..")
			names.push_back(name);
	}
	closedir(list);
	for (const std::string& name : names)
	{
		if (depth == 0 && (name == "games" || name == "sce_sys" || name == "sce_module" || name == "eboot.bin"
				|| name == "lapy.elf" || name == "lapy-manifest.json" || name == "sandbox-elevator.elf" || name == "notify-relay.elf" || name == ".update" || name == "licenses"
				|| name == "assets"))
			continue;
		const std::string path = dir + name;
		struct stat st;
		if (stat(path.c_str(), &st) != 0)
			continue;
		if (S_ISDIR(st.st_mode))
		{
			if ((st.st_mode & 0777) != 0777)
				chmod(path.c_str(), 0777);
			if (depth < 4)
				repairModes(path + "/", depth + 1);
		}
		else if (S_ISREG(st.st_mode) && (st.st_mode & 0666) != 0666)
			chmod(path.c_str(), (st.st_mode & 0777) | 0666);
	}
}

// One file, each stream opened on it in append mode, each with a 64 KiB
// buffer a thread of its own writes out every second: a write to the
// console's storage costs about 0.7 ms a call, and a line-buffered stream
// paid it on whichever thread logged (PSFlyCast's finding).
void redirectLogs(const std::string& root)
{
	makeDir(root + "logs");
	const std::string log = root + "logs/psswanstation.log";
	const std::string prev = root + "logs/swanstation.prev.log";
	rename(log.c_str(), prev.c_str());
	if (freopen(log.c_str(), "a", stdout) == nullptr)
		return;
	chmod(log.c_str(), 0666);
	static char outBuffer[64 * 1024];
	static char errBuffer[64 * 1024];
	setvbuf(stdout, outBuffer, _IOFBF, sizeof(outBuffer));
	fflush(stderr);
	if (freopen(log.c_str(), "a", stderr) != nullptr)
		setvbuf(stderr, errBuffer, _IOFBF, sizeof(errBuffer));
	fprintf(stderr, "[stderr] the emulator's log lines and the graphics driver's messages follow in this file\n");
	std::thread([] {
		for (;;)
		{
			sleep(1);
			fflush(stdout);
			fflush(stderr);
		}
	}).detach();
}

// The drives a game folder or a folder of your choice may be on, out of the
// sandbox: the USB drives (/mnt/usb0-7), then the console's other storage,
// as Crux2 (v1.0.23) and OGBox list it: /mnt/ext0, part of the internal
// storage, and /mnt/ext1, the M.2 SSD in the expansion slot.
std::vector<std::string> driveRoots()
{
	std::vector<std::string> roots;
	for (int i = 0; i < 8; i++)
		roots.push_back("/mnt/usb" + std::to_string(i));
	roots.push_back("/mnt/ext0");
	roots.push_back("/mnt/ext1");
	return roots;
}

// Whether the M.2 storage and ext0 are there and can be read, and what /mnt
// holds (where a drive the console has is mounted, when it is not where it
// is looked for): told once a start, out of the sandbox.
void tellStorage()
{
	static bool told;
	if (told)
		return;
	told = true;
	std::string names;
	if (DIR *mnt = opendir("/mnt"))
	{
		while (const dirent *entry = readdir(mnt))
			if (entry->d_name[0] != '.')
				names += std::string(names.empty() ? "" : " ") + entry->d_name;
		closedir(mnt);
	}
	diag::mark("storage: /mnt holds %s", names.empty() ? "nothing" : names.c_str());
	for (const char *ext : { "/mnt/ext0", "/mnt/ext1" })
	{
		struct stat st = {};
		const char *what = strcmp(ext, "/mnt/ext1") == 0 ? "M.2 storage" : "internal storage";
		if (stat(ext, &st) != 0)
			diag::mark("storage: %s %s: not there (%s)", what, ext, strerror(errno));
		else if (DIR *dir = opendir(ext))
		{
			closedir(dir);
			diag::mark("storage: %s %s: there, read", what, ext);
		}
		else
			diag::mark("storage: %s %s: there, but it cannot be read: %s (mode %o, owner %u)", what, ext,
					strerror(errno), (unsigned)(st.st_mode & 07777), (unsigned)st.st_uid);
	}
}

// The game folders on the drives: a folder named psx, ps1, playstation,
// psone or swanstation (any case) at the top of each (driveRoots). Only those
// are scanned, not whole drives.
std::string usbDataFolder()
{
	if (!elevated)
		return "";
	// The first USB drive that has the folder, else the first one that can be written to.
	for (int pass = 0; pass < 2; pass++)
		for (int i = 0; i < 8; i++)
		{
			const std::string mount = "/mnt/usb" + std::to_string(i);
			const std::string kept = mount + "/" + storage::UsbFolder;
			// (writableDir() makes the folder it asks about: only one that is there is asked for first.)
			if (pass == 0 ? dirExists(kept) && writableDir(kept) : writableDir(mount))
			{
				const std::string folder = mount + "/" + storage::UsbFolder;
				makeDir(folder);
				return folder + "/";
			}
		}
	return "";
}

// Asked by the library's reading and by the pages' thread: one at a time, and
// each has a list of its own.
std::vector<std::string> findUsbDirs()
{
	static std::mutex mutex;
	std::lock_guard<std::mutex> lock(mutex);
	std::vector<std::string> usbDirs;
	// Told only when what is found changes: the library and the disc copy's
	// choice page ask for it often (the page every frame), and the boot log
	// once filled with thousands of the same lines.
	static std::string toldBefore;
	std::string told;
	tellStorage();
	for (const std::string& drive : driveRoots())
	{
		DIR *dir = opendir(drive.c_str());
		if (dir == nullptr)
			continue;
		int entries = 0;
		while (const dirent *entry = readdir(dir))
		{
			if (entry->d_name[0] == '.')
				continue;
			entries++;
			const std::string lower = lowercase(entry->d_name);
			for (const char *wanted : { "psx", "ps1", "playstation", "psone", "psswanstation", "swanstation" })
				if (lower == wanted)
					usbDirs.push_back(drive + "/" + entry->d_name);
		}
		closedir(dir);
		told += format("usb: %s has %d entries\n", drive.c_str(), entries);
	}
	told += format("usb: %d game folder(s) on the drives", (int)usbDirs.size());
	if (told != toldBefore)
	{
		toldBefore = told;
		size_t start = 0;
		while (start < told.size())
		{
			const size_t end = told.find('\n', start);
			diag::mark("%s", told.substr(start, end == std::string::npos ? std::string::npos : end - start).c_str());
			if (end == std::string::npos)
				break;
			start = end + 1;
		}
	}
	return usbDirs;
}

} // namespace

std::string usbDataDir()
{
	// Asked for each state the menus show: the drives are looked at again
	// every five seconds at most.
	static std::mutex mutex;
	static std::string folder;
	static time_t lookedAt;
	std::lock_guard<std::mutex> lock(mutex);
	const time_t t = time(nullptr);
	if (lookedAt == 0 || t - lookedAt >= 5)
	{
		lookedAt = t;
		folder = usbDataFolder();
	}
	return folder;
}

// Where libc.prx was loaded: the first segment's address in the console's
// record of the module (its size, 256 bytes of name, then the segments); 0
// when it is not told.
unsigned long long libcAt()
{
	int32_t handles[256] = {};
	size_t count = 0;
	if (sceKernelGetModuleList(handles, std::size(handles), &count) != 0)
		return 0;
	for (size_t i = 0; i < count && i < std::size(handles); i++)
	{
		alignas(8) unsigned char info[0x160] = {};
		const uint64_t size = sizeof(info);
		memcpy(info, &size, sizeof(size));
		if (sceKernelGetModuleInfo(handles[i], info) != 0 || strncmp((const char *)info + 8, "libc.", 5) != 0)
			continue;
		uint64_t address = 0;
		memcpy(&address, info + 8 + 256, sizeof(address));
		return address;
	}
	return 0;
}

// The console's software, as it gives it to a title (homebrew enablers make
// it a version of their own choice), and where the title is. Up to firmware
// 13 that is the same place at every start; from 14.00 on it is another each
// time, unless the enabler prevents it.
void tellConsole()
{
	ps5_kernel_sw_version version = {};
	version.size = sizeof(version);
	const bool told = sceKernelGetSystemSwVersion(&version) == 0;
	diag::mark("console: system software %.*s (as told to the title); the title at %#llx, libc.prx at %#llx",
			told ? (int)sizeof(version.text) : 7, told ? version.text : "unknown",
			(unsigned long long)(uintptr_t)__executable_start, libcAt());
}

bool shadersKept = false;

bool driverKeepsShaders()
{
	return shadersKept;
}

void earlyInit()
{
	diag::installCrashHandler();
	diag::mark("main: %s started (build %d)", AppName, BuildNumber);
	tellConsole();

	// The options decide whether the sandbox is left; they are read from the
	// title's folder, which the sandbox shows as /app0.
	appDir = rootDir = "/app0/";
	options::loadFrontend();
	diag::setNotifications(options::frontend().notifications);
	safeStart = storage::startBegan(appDir);
	if (safeStart)
	{
		diag::mark("main: the last start did not finish: this one stays in the sandbox, at 59.94 Hz");
		drivesWhy = "This start stayed in the sandbox, because the one before did not finish (safe start), so USB "
				"drives cannot be seen. Start PSSwanStation again.";
	}
	const int filesAt = options::frontend().filesAt;
	// The Sinden Lightgun too: its camera, buttons and serial port are read
	// over USB, as USB controllers are.
	// And a folder of your choice outside the title's folder (Settings,
	// Library, Folders): the console's storage, a USB drive or the M.2
	// storage, none of which the sandbox shows.
	const bool foldersOut = folders::outsideSandbox();
	if (foldersOut)
		diag::mark("sandbox: folders.cfg names a folder outside the title's folder");
	const bool comesBack = filesAt == 0 && storage::keptElsewhere(appDir);
	if (comesBack)
		diag::mark("sandbox: the files were kept outside the title's folder until now");
	const bool wantOut = (options::frontend().usb || options::frontend().discDrive || options::frontend().usbPads != 0
			|| options::frontend().sinden != 0 || filesAt != 0 || comesBack || foldersOut) && !safeStart;
	if (wantOut)
	{
		// Before any other thread exists, as the helper's protocol asks: the
		// title's own helper, which gives the console's root (then /dev, /data
		// and the USB drives are the real ones).
		const char *helper = "/app0/sandbox-elevator.elf";
		if (!hasFile(helper))
		{
			diag::mark("sandbox: %s is not there", helper);
			drivesWhy = "The sandbox elevator (sandbox-elevator.elf) is missing from PSSwanStation's folder, so it cannot "
					"leave its sandbox to see USB drives. Copy the whole release folder again.";
		}
		else
		{
			const elevation::Status rooted = elevation::requestHelper(elevation::Capability::filesystem, helper);
			// The old way still gives the root; the boot log says it was taken.
			const bool rootGiven = rooted == elevation::Status::ok || rooted == elevation::Status::ok_unbalanced;
			if (rootGiven)
			{
				elevated = true;
				// The console's HTTPS client refuses every public certificate from now on.
				httpUseOwnTls("the sandbox elevator gave the console's root");
			}
			else
				drivesWhy = "PSSwanStation could not leave its sandbox (status " + std::to_string((unsigned)rooted)
						+ "), which it needs to see USB drives. It needs the ELF loader listening on port 9021; start "
						"that, then start PSSwanStation again."
						+ (rooted == elevation::Status::transport_error ? " If the loader runs: the sandbox elevator "
						"knows firmware up to 14.42, and does not start on a newer one." : "");
			diag::mark("sandbox: the elevator %s (status %u); /dev %s a disc drive",
					rooted == elevation::Status::ok ? "gave the console's root, its references traded"
					: rootGiven ? "gave the console's root the old way (its own root was not the console's: this "
							"title's exit releases two references to the root it never took)"
							: rooted == elevation::Status::transport_error ? "did not answer (no ELF loader on port 9021, or a "
							"firmware it does not know: it knows 1.00 to 14.42)"
							: "did not answer yes",
					(unsigned)rooted, devHasDrives() ? "shows" : "shows no");
		}
	}
	// The title's folder as this process sees it now. Outside the sandbox
	// /app0 may no longer be a path: the folder is where the launcher mounted
	// it from, or where the console mounts the title it runs.
	std::vector<std::string> candidates;
	if (elevated)
	{
		candidates.push_back(std::string("/data/homebrew/") + TitleId);
		candidates.push_back(std::string("/system_ex/app/") + TitleId);
		candidates.push_back(std::string("/mnt/sandbox/") + TitleId + "_000/app0");
	}
	candidates.push_back("/app0");
	appDir.clear();
	for (const std::string& candidate : candidates)
		if (hasFile(candidate + "/eboot.bin") && writableDir(candidate))
		{
			appDir = candidate + "/";
			break;
		}
	if (appDir.empty())
		appDir = "/app0/";
	rootDir = appDir;
	options::loadFrontend();
	diag::setNotifications(options::frontend().notifications);

	// The user's files: where "Where my files are kept" says, when that can
	// be reached. What is copied there the first time comes from wherever
	// they were kept before (the folder outside, else the title's).
	int migrated = 0;
	const std::string outside = storage::OutsideDir;
	const bool outsideUsable = elevated && writableDir(outside.substr(0, outside.size() - 1));
	const std::string before = outsideUsable && hasFile(outside + ".migrated") ? outside : appDir;
	const std::string sandboxWhy = safeStart ? "the last start did not finish, so this one stayed in the sandbox"
			: "the sandbox could not be left (it needs the ELF loader on port 9021)";
	if (filesAt == 1)
	{
		if (!elevated)
			outsideWhy = sandboxWhy;
		else if (!outsideUsable)
			outsideWhy = outside + " cannot be written to";
		else
		{
			migrated = storage::migrate(appDir, appDir, outside);
			rootDir = outside;
			outsideUsed = true;
		}
	}
	else if (filesAt == 2)
	{
		const std::string drive = usbDataDir();
		if (!elevated)
			outsideWhy = sandboxWhy;
		else if (drive.empty())
			outsideWhy = "no USB drive that can be written to is plugged in";
		else
		{
			migrated = storage::migrate(appDir, before, drive);
			rootDir = drive;
			outsideUsed = true;
		}
	}
	else if (filesAt == 4)
	{
		// A folder of my choice (storage::chosenFolder): on the console's
		// storage, a USB drive, /mnt/ext0 or the M.2 storage. Only that folder:
		// when it is not there (its drive not plugged in), the files stay in
		// the title's folder and that is said, never moved elsewhere unasked.
		// It is only looked at, never made here: writableDir() makes what it
		// tries, and a drive's folder made on the console's own storage could
		// stand where the drive is mounted later.
		const std::string folder = storage::chosenFolder(appDir);
		struct stat st = {};
		if (!elevated)
			outsideWhy = sandboxWhy;
		else if (folder.empty())
			outsideWhy = "no folder is named in files-folder.txt";
		else if (stat(folder.c_str(), &st) != 0 || !S_ISDIR(st.st_mode))
			outsideWhy = folder + " is not there (is its drive plugged in?)";
		else if (!writableDir(folder.substr(0, folder.size() - 1)))
			outsideWhy = folder + " cannot be written to";
		else
		{
			migrated = storage::migrate(appDir, before, folder);
			rootDir = folder;
			outsideUsed = true;
		}
	}
	else if (filesAt == 3)
	{
		// The console's copy of what the share keeps: outside where it can be.
		if (outsideUsable)
		{
			migrated = storage::migrate(appDir, appDir, outside);
			rootDir = outside;
		}
		outsideUsed = true;
	}
	// The title's folder again: what was kept elsewhere since, when this start
	// left the sandbox and can see it.
	else if (elevated)
		migrated = storage::migrate(appDir, appDir, appDir);
	else if (comesBack)
		outsideWhy = sandboxWhy;
	// The boot log is in the title's folder, wherever the files are kept:
	// where the manual says it is, the same place in every set-up. Or on a
	// USB drive (Settings, System, Logging), off the console's storage.
	const options::Frontend& settings = options::frontend();
	diag::configure(settings.logMode);
	logDir = appDir;
	std::string logWhy;
	if (settings.logPlace == 1)
	{
		const std::string usb = usbDataDir();
		if (!usb.empty())
			logDir = usb;
		else
			logWhy = elevated ? "no USB drive that can be written to is plugged in" : sandboxWhy;
	}
	diag::open(logDir);
	diag::mark("%s, build %d; title folder: %s; files: %s", AppName, BuildNumber, appDir.c_str(), rootDir.c_str());
	diag::mark("logs: %s, in %s%s%s", settings.logMode == 0 ? "written as they come"
			: settings.logMode == 1 ? "kept in memory, written when something goes wrong" : "off",
			logDir.c_str(), logWhy.empty() ? "" : "; not on a USB drive: ", logWhy.c_str());
	if (migrated > 0)
		diag::mark("storage: first start with the files in this place: %d copied", migrated);
	if (!outsideWhy.empty())
		diag::mark("storage: the files are kept in %s, which this start cannot use: %s",
				filesAt == 0 ? "the place used until now" : filesAt == 4 ? "a folder of the user's choice" : filesAt == 2 ? "a USB drive" : storage::OutsideDir,
				outsideWhy.c_str());
	storage::makeFolders(rootDir);
	if (rootDir != appDir)
		makeDir(appDir + "games");
	repairModes(rootDir, 0);
	// RADV's shader cache, with the user's files (it is theirs to delete).
	setenv("MESA_SHADER_CACHE_DIR", (rootDir + "radv-shader-cache").c_str(), 1);
	// Mesa keeps nothing in a process whose effective user or group is not the
	// real one, and says nothing. Leaving the sandbox leaves the two groups
	// apart, so the effective one is set to the real one (as Crux2 does).
	{
		const unsigned gid = (unsigned)getgid(), egid = (unsigned)getegid();
		const bool set = gid != egid && setegid(getgid()) == 0;
		diag::mark("vulkan: ids: user %u, effective %u, group %u, effective %u%s; the driver's shader cache is %s",
				(unsigned)getuid(), (unsigned)geteuid(), gid, egid,
				gid == egid ? "" : set ? " (set to the real one)" : " (could not be set to the real one)",
				geteuid() == getuid() && getegid() == getgid() ? "allowed" : "off (they differ)");
	}
	// Whether the driver really keeps shaders there: its index, and how many
	// of its 256 folders hold any.
	{
		const std::string kept = rootDir + "radv-shader-cache/mesa_shader_cache/";
		struct stat index;
		const bool indexed = stat((kept + "index").c_str(), &index) == 0;
		int folders = 0;
		if (indexed)
			for (int i = 0; i < 256; i++)
				folders += dirExists(kept + format("%02x", i));
		shadersKept = folders > 0 && geteuid() == getuid() && getegid() == getgid();
		diag::mark("vulkan: the driver's shader cache: %s, %d of 256 folders used",
				indexed ? format("index of %lld bytes", (long long)index.st_size).c_str() : "no index", folders);
	}

	// The display mode: what param.json declares is what the console grants
	// and what the driver asks for, so the setting is kept there. A start
	// after one that failed shows the driver a file that declares nothing.
	const std::string param = appDir + "sce_sys/param.json";
	const int declared = storage::displayModeIn(param);
	if (storage::syncDisplayMode(param, options::frontend().displayMode))
		diag::mark("display: mode %d was declared, %d is set", declared, options::frontend().displayMode);
	// HDR output the same way (OGBox's param.json attribute): what this start
	// declared is what the console takes, and the setting is kept there for
	// the next one.
	hdrDeclared = storage::hdrIn(param);
	if (storage::syncHdr(param, options::frontend().hdr))
		diag::mark("display: HDR output %s declared at this start; %s from the next", hdrDeclared ? "was" : "was not",
				options::frontend().hdr ? "declared" : "not declared");
	std::string driverParam = param;
	if (safeStart)
	{
		driverParam = rootDir + "data/safe-param.json";
		const char plain[] = "{ \"attribute3\": 0 }\n";
		writeFile(driverParam, plain, sizeof(plain) - 1);
	}
	// The driver looks in /app0, which a process outside the sandbox has not.
	setenv("PS5_VIDEOOUT_PARAM_JSON", driverParam.c_str(), 1);

	if (options::frontend().usb)
	{
		if (elevated)
			findUsbDirs();
		else if (!safeStart)
			diag::notify("%s: USB drives need the ELF loader (port 9021). Continuing "
					"without them.", AppName);
	}
	// Whether the console gives the title a folder of its own for downloads,
	// noted for later builds.
	diag::mark("storage: /download0 %s", writableDir("/download0") ? "can be written to" : "cannot be written to");
	// The emulator's log (and the graphics driver's messages): with the boot
	// log written as it comes and "What the logs keep" past the boot log.
	if (settings.logMode == 0 && settings.logDetail >= 1)
	{
		redirectLogs(logDir);
		diag::mark("the emulator's log: %slogs/psswanstation.log", logDir.c_str());
	}
	else
	{
		freopen("/dev/null", "a", stdout);
		freopen("/dev/null", "a", stderr);
		diag::mark("the emulator's log: not written (Settings, System, Logging)");
	}
}

void lateInit()
{
	diag::mark("hide splash screen: %d", sceSystemServiceHideSplashScreen());
	padOpen();
	// Before the USB controllers, so that they leave the gun alone. Its
	// setting (Settings, Controllers, Lightgun), or the test switch
	// (data/sinden.txt: "find", "usbd" or "ugen"), which says how and wins.
	if (!sinden::startIfAsked() && options::frontend().sinden != 0)
		sinden::start();
	usbPadStart(options::frontend().usbPads);
}

[[noreturn]] void quit()
{
	diag::mark("quit");
	storage::startCompleted(appDir);
	for (int i = 0; i < MaxPads; i++)
		padLight(i, 0, 0, 0);
	options::flush();
	fflush(nullptr);
	diag::flush();
	const int result = sceSystemServiceLoadExec("exit", nullptr);
	diag::mark("close request: %d", result);
	for (;;)
		usleep(100000);
}

bool usbAvailable()
{
	return elevated;
}

std::string drivesProblem()
{
	return drivesWhy;
}

bool outsideAvailable()
{
	return outsideUsed;
}

std::string outsideProblem()
{
	return outsideWhy;
}

bool startedSafely()
{
	return safeStart;
}

int localTimeOffset()
{
	// Asked once a minute: summer time begins and ends while a title runs.
	static int offset;
	static double askedAt = -1000;
	if (now() - askedAt < 60)
		return offset;
	askedAt = now();
	const int64_t utc = (int64_t)time(nullptr);
	int64_t local = utc;
	// Room for more than the two answers are documented to take.
	uint64_t zone[8] = {}, summer[2] = {};
	if (sceKernelConvertUtcToLocaltime(utc, &local, zone, summer) == 0 && local - utc > -86400 && local - utc < 86400)
		offset = (int)(local - utc);
	return offset;
}

std::vector<std::string> usbGameDirs()
{
	return elevated ? findUsbDirs() : std::vector<std::string>();
}

std::vector<std::string> usbDrives()
{
	std::vector<std::string> drives;
	if (!elevated)
		return drives;
	for (const std::string& drive : driveRoots())
		if (dirExists(drive))
			drives.push_back(drive);
	return drives;
}

int systemUiOverlaid()
{
	// The structure is 0x84 bytes; room for more, in case.
	alignas(8) uint8_t status[512] = {};
	const int result = sceSystemServiceGetStatus(status);
	static bool told;
	if (!told)
	{
		told = true;
		diag::mark("system service status: %d (menu over the title %d, in the background %d)", result, status[4],
				status[5]);
	}
	if (result != 0)
		return -1;
	return status[4] != 0 ? 1 : 0;
}

int systemMenuOrBackground()
{
	// As above, with whether the title runs in the background; nothing kept
	// between calls, nothing marked: the watchdog's thread asks.
	alignas(8) uint8_t status[512] = {};
	if (sceSystemServiceGetStatus(status) != 0)
		return -1;
	return status[4] != 0 || status[5] != 0 ? 1 : 0;
}

void trimHeap(bool say, const char *why)
{
#if defined(PS5_HEAP_TRIM)
	ps5_heap_trim();
	if (say)
	{
		struct ps5_heap_stats stats{};
		ps5_heap_stats(&stats);
		diag::mark("memory: %s: the heap %llu MiB mapped, %llu in use, %llu at most; %llu MB free", why,
				(unsigned long long)(stats.mapped_bytes >> 20), (unsigned long long)(stats.in_use_bytes >> 20),
				(unsigned long long)(stats.peak_bytes >> 20), (unsigned long long)(freeMemory() >> 20));
	}
#else
	(void)say;
	(void)why;
#endif
}

uint64_t freeMemory()
{
	int64_t start = 0;
	size_t size = 0;
	if (sceKernelAvailableDirectMemorySize(0, (int64_t)1 << 40, 0, &start, &size) == 0)
		return size;
	return 0;
}

bool jitAvailable()
{
	// Asked once, with a small region near the title's code, as the
	// recompiler's own request is.
	static int known = -1;
	if (known < 0)
	{
		void *probe = ps5_exec_allocate(64 * 1024, reinterpret_cast<uintptr_t>(&ps5_exec_allocate));
		known = probe != nullptr ? 1 : 0;
		if (probe != nullptr)
			ps5_exec_release(probe);
		diag::mark("jit: executable memory %s", known ? "available" : "refused: the recompiler is not offered");
	}
	return known == 1;
}

}

std::string fe::shownRoot()
{
	if (rootDir == "/app0/")
		return std::string("/data/homebrew/") + TitleId + "/";
	return rootDir;
}

std::string fe::shownApp()
{
	if (appDir == "/app0/")
		return std::string("/data/homebrew/") + TitleId + "/";
	return appDir;
}

// _start (ps5/runtime/ps5_crt.cpp) calls this when main returns: the kernel's
// exit() ends a title with SIGSYS, so the shell is asked to close it.
extern "C" void catchReturnFromMain(int status)
{
	fe::diag::mark("main returned (status %d)", status);
	fe::platform::quit();
}
