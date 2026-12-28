# Testing on the PC

What can be checked without the console, and how. Every change is checked here first; what
needs the console is listed in [`open-work.md`](open-work.md) until a test build confirms it.

## The host build

The front end and the emulator for this PC, without a window or a pad (Vulkan's headless
surface; lavapipe is enough):

```bash
apt-get install mesa-vulkan-drivers
cmake -S ps5 -B build-host -G Ninja && cmake --build build-host --target swanstation
```

It must build without new warnings in the files a change touches. The platform code in
`ps5/src/ps5/` (pad, sound, the sandbox elevator, VideoOut hooks) is only built by the console
build: compile it with `ps5/tools/build.sh`.

## The screenshot run

```bash
JOBS=2 bash ps5/tools/host-test.sh        # needs python3's pycdlib
```

It makes test discs (`ps5/tools/make-test-disc.py`, no game needed) and runs the title with a
script of button presses, saving screenshots into `build-host/test-root`: the start-up
animation, the library, a game's details, its options and cheats, a game running, the menu, a
saved state, back to the library. A crash fails it. Look at the screenshots after a change to the
menus; extend the script when a change adds a page.

## The tests in `ps5/tests`

Each folder has a `run.sh`; most build a small test program against the front end's code.

| Test | Checks |
| --- | --- |
| `achievements` | The achievements module (`run.sh [plain|asan|tsan|slow]`, plain, asan and tsan by default) |
| `clock` | The title's clock from the processor's counter (`src/ps5/clock_ps5.c`) |
| `discdrive` | The USB disc drive on a PC: the three ways to play a disc |
| `esde` | The ES-DE theme reader (`esde.cpp`), with AddressSanitizer and UndefinedBehaviorSanitizer |
| `gpu` | `gpu_scenes.c` drawn by the software and the hardware renderer, video memory compared cell by cell |
| `hdr` | HDR output: `hdr.frag` and the 10-bit copy on lavapipe, every pixel against the maths in double precision (needs libvulkan-dev, vulkan-validationlayers) |
| `libcrypt` | A LibCrypt game's .sbi made from its magic word (`src/libcrypt_sbi.cpp`): the layout, the table, and with `SBI_DIR=<folder of redump.org's .sbi files named by serial without '-'>` (kept outside the repository) that every made .sbi lists the same sectors; the table itself is made by `ps5/tools/make-libcrypt-table.py`, which checks each word against its disc's .sbi |
| `library` | The library's disc grouping (`src/library_names.h`) |
| `mdec-deblock` | MDEC deblocking (`src/core/mdec_deblock.cpp`) end to end: `encode.py` codes a drawn 320x240 picture for the MDEC (psx-spx's stream layout, MPEG-1 intra matrix) at a quantizer scale, `player.c` runs in place of the BIOS and plays it as movie players do (MDEC DMA, a 16-pixel column at a time copied with GP0 A0), and `measure.py` compares video memory with the picture before coding: PSNR, PSNR at hard edges, and the block grid's excess. Fails if Off differs from the option unset, if Medium leaves more grid, loses PSNR (24-bit) or more than 0.1 dB (15-bit), or loses more than 0.1 dB at hard edges, or if copying each column twice changes the result. `run.sh [QSCALE...]` (default 4 8 16); `RENDERER`, `DEPTHS`, `VARIANTS`, `EXTRA_OPTIONS` (e.g. the MDEC's new routines), `OUT` |
| `memcard` | Memory cards |
| `netplay` | Sessions between two copies of a test program on 127.0.0.1, their outputs compared |
| `pacing` | The pacing wait (`src/pacing_wait.h`) |
| `settings-board` | The settings board (`src/ui_board.cpp`) on the host build: every row has a place in `ui_board_table.inc`, no row is lit on a fresh root (the defaults in the table are right), every SwanStation option is there by its own name, and with five settings switched on exactly those are lit |
| `sinden` | The Sinden Lightgun tracker (`src/sinden_track.cpp`) against camera frames it draws with a known aim: the error, found rate, off-screen calls and time in each condition, the edge cases, the Tracker over sequences (`run.sh [quick|full|asan]`; both a quick run under the sanitizers and the full run by default, about two minutes; `SINDEN_OUT=<folder>` writes frames as PGM and PPM) |
| `crash` | Eight threads fault at once (`SWANSTATION_CRASH_TEST=8`), five times: each run ends by the signal with exactly one report in the boot log. Seconds |
| `smb` | Files on an SMB share against a real Samba on the PC (root, `smbd`; skipped without it): a file read every way a game is, then written new, replaced, a leftover `.old` put back, and a rename the server refuses keeping the file that was there (`SWANSTATION_NET_TEST`, `SWANSTATION_NET_TEST_WRITE`). Seconds |
| `menu-release` | The press that closes the menu over a game (a test disc; Circle held 100 frames, then pressed again): `SWANSTATION_INPUT_LOG` shows no Circle while the closing press is held, and Circle at the second press. Seconds Also fast forward (OPTIONS + R2) with OPTIONS let go first: R2 is not the game's until pressed again. |
| `quick-settings` | Quick Settings over a running game (a test disc, the Vulkan renderer): with the game's own Internal Resolution Scale, Right changes the game's own value and leaves the general one; without, the general one steps; and no board row without a place while a game runs (settings-board runs without one). About half a minute |
| `adaptive-hold` | Adaptive Resolution holding a lower scale (the game made to seem slow, `SWANSTATION_SLOW_TEST`, the PC build only): Right in Quick Settings steps from the scale chosen, not the one held, and the hold is let go; a screenshot of the row (`build-host/adaptive-hold.png`). About a minute |
| `settings-undo` | Undo (L3) in Game Settings over a test disc: a change that made the game's own value is undone by taking it away, not by writing the general value as the game's own. About half a minute |
| `sync-place` | The memory cards kept on an SMB share against a real Samba server: the share's folder changed (the card stays and is sent there, nothing to `data/sync/removed`), a state file from an older build kept, and a folder the share refuses to list stopping the sync, a conflict between two consoles, and Sync Now in a game waiting for it to close (`SWANSTATION_SYNC_NOW_AT`). Needs root and smbd; skipped without. About ten seconds |
| `notify` | The console's own notifications (`src/notify.cpp`, from Crux2): the trophy notification's JSON, the relay payload's room filled in, a stand-in payload loader on a PC port receiving an unlock and a mastery, then the plain notification when nothing listens, broken UTF-8 replaced, a full queue refused and closing showing what was queued (`SWANSTATION_NOTIFY_RELAY`, `_PORT`, `_GAP_MS`); under ASan/UBSan and TSan. Seconds |
| `gpu/block_sizes.py` | HD texture blocks on 97 rectangles, quads and triangles reading 1 x 1 to 8 x 8 blocks (4, 8 and 15 bits; blended, mask set and tested, flipped, past the page's edge, a texture window): with a pack every pixel is the one without, its colour exchanged, and none is drawn twice or missed. At 1x and 4x, each texture filter, PGXP, true colour, hardware blending, MSAA. Two minutes |
| `gpu/green_edges.py` | Green Edge Removal: a sprite with a pure green hole under one that fills it shows no green with any filter at 1x and 4x when on, and does at 4x when off. Under a minute |
| `gpu/coordinates.py` | Polygons and lines past the left and upper ends of the 11-bit positions, quads one pixel high or wide, sprites and lines, at 1x and 4x, with and without MSAA, against the software renderer, to the bit | seconds |
| `gpu/depth_480i.py` | PGXP's depth buffer in 480 interlaced lines with one buffer: what stood near in an earlier picture hides nothing (a program that uses the GTE) | seconds |
| `fg-resize` | Frame generation (optical flow, MihawkGen) through changes of the picture's size, on lavapipe: with its shaders from the kept pipeline cache the same pictures as without, five sizes each; the cache's data cut short, another driver's, or nothing at all does no harm (`run.sh <work folder>`; needs lavapipe). Under a minute |
| `fg-still` | Frame generation's still guard (`fg_blend.frag`) on lavapipe: a still, dithered picture under false sub-pixel movements comes out as the two frames mixed in place, with no shimmer between made pictures (and is worse without the guard, so the test sees the problem); a move of 8 pixels, a checked pattern moved by one, the debug view: as without the guard (`run.sh <work folder>`; needs lavapipe). Seconds |
| `gamehacking` | Cheats from GameHacking.org (`src/gamehacking.h`, `.cpp`, `src/retroarch_cht.h`, from Crux2) and `tools/make-libretro-cheats.py --gamehacking`: the list read as browsers save the site's (headings, Version, Serial, Size, CRC32, Number of Codes), matching (serial, revision, region, an exact title only without serials, ambiguity refused), the export form read from the page (sysID, gamID, formats, filenames, codID[], codMods), the RetroArch file read (69 checks, plain and under ASan/UBSan); then the host build against a stand-in site (`server.py`, `SWANSTATION_GAMEHACKING_BASE`, `SWANSTATION_GAMEHACKING_TEST`, `_REFRESH`): the file kept byte for byte, codes of several lines, a range, an encrypted one greyed, your own file and names kept, cookies and Referer, regions, revisions, title fallback, no codes remembered and Update asking again, no RetroArch format said, an error page for an export, a failed update keeping the file, a hand-changed file kept, every downloaded game updated, Cloudflare, no answer; then the script: the libretro files kept, entries added once with their source, the same zip twice, its own download, a failed run leaving the zip whole. Not the real site (it refuses the development container). About a minute and a half |
| `cloud-refresh` | Signed in to a stand-in for Dropbox (`server.py`, `SWANSTATION_CLOUD_TEST`) whose token renewal takes 6 s, with Settings, Saving open: no frame may stand still. About fifteen seconds |
| `files-sync` | Memory cards kept with a cloud (`server.py`, a stand-in for Dropbox; a share is kept by the same code) are never lost: another, empty or missing card folder, its drive taken out and put back, a sync cut off before its first or last list, cards changed on both consoles, cards on another drive removed elsewhere; then a game started from the web panel while another runs, and the panel's secret files. Under a minute |
| `disc-images` | Broken, patched and multi-disc images (.pbp, .ecm, .mds, .ppf, .m3u, .cue) through the emulator's own readers, under ASan/UBSan. Seconds, after the first build of the core with them (`build-asan-core`, shared with `core-programs`) |
| `core-units` | Parts of the core alone, under ASan/UBSan: the cheats' conditions, the memory card's file (a state loaded while the game saves, a card whose drive comes back), the timers; and the processor (no sanitizer): rare code in the interpreter, the cached interpreter and the recompiler, the memory for compiled code filled many times, the geometry engine's time. Needs the test core's objects. Under a minute |
| `core-programs` | Small guests on the core under ASan/UBSan: the drive's Init acknowledged once, the MDEC after an empty command, a .psf's last word, a reset with runahead on, a memory card file of the wrong size kept, how long the drive takes to pause and that it refuses to while it seeks, and a card's answer to a wrong checksum. Seconds |
| `../../tests/run_tests.sh core.so timing` | The root counters' turns and the CPU's wait for a multiplication or division, cycle by cycle against psx-spx's numbers, in both interpreters and the recompiler. Seconds |
| `sinden-aim` | The Sinden Lightgun from camera pictures to the emulated GunCon: a stand-in gun in the host build (`SWANSTATION_SINDEN_FAKE="x,y[,mouse[,key]]"`, `src/host/sinden_host.cpp`) sends pictures of the bordered screen aimed at a known place; a guest (`gun_poll.c`, run as the BIOS) reads the GunCon in port 1 into RAM, written by `SWANSTATION_RAM_DUMP=frame:file`. Checks the trigger on and off the picture, the pump (a shot off the screen), the keys a-d and the third button, the aim moving with the gun, the title's calibration, the calibration page (`SWANSTATION_SINDEN_PAGE=aim`) end to end; saves the status page's picture (`SWANSTATION_SINDEN_PAGE=status`). About a minute Also player 2's gun with no pad on its port (`gun_poll.c` built with `-DSLOT2`). |
| `sinden-usb` | The Sinden Lightgun's USB: descriptors decoded (a composite UVC camera, CDC serial port and HID mouse written after the specifications), the camera's format and alternate setting chosen, UVC payloads put together into pictures, the serial frames, HID reports, libSceUsbd's transfer layout found in libusb's and FreeBSD's layouts, MJPEG decoded with the host build's FFmpeg (skipped without it); then `src/ps5/sinden_ps5.cpp` itself against a stand-in libSceUsbd with a simulated gun (the stages, pictures at 60 a second, a gun pulled out and back, `find`, a silent and a stalling camera), with ASan/UBSan and then ThreadSanitizer |
| `touch` | Which half of the touch pad a click is on (`src/touch_click.h`, after Crux2): a resting thumb, a newer finger listed first, a click before its finger, the middle, ids reused |
| `tls` | The title's own HTTPS client (`src/tls_client.cpp`) |
| `tuning` | The console tuning (`src/tuning.h`) |
| `driver-waits` | The graphics driver's waits for the GPU, its own functions cut out of `../PS5_Mesa`: "completed" never ahead of what was submitted, how late a wait ends. A revision as argument tests that one |
| `helpers` | Which firmware versions the two helpers start on (their start-up code, run for each). Needs the payload SDK and its fork |
| `update` | The updater alone against a local stand-in for GitHub's releases (`run.sh plain`); also the build kept after an install (`.previous`: not for the same build or too little room, removed for a download's room), going back end to end, a going back cut at every step and in its undo, failed renames, kept copies incomplete or damaged refused, a going back refused while an install's journal is there, and Skip this build. About a minute for all three builds |

Switches for a run by hand:

- `SWANSTATION_SHARES_TEST=1`: the share form's file (`network.cfg`) written, read back and changed, and the servers on the network looked for; it prints `shares-test:` lines and exits.
- `SWANSTATION_SIZE=3840x2160`, `SWANSTATION_GPU=<name>`, `SWANSTATION_REFRESH=<Hz>`.
- `SWANSTATION_SETTINGS_DUMP=<file>`: every row of the settings board, a line each (area, section,
  name, id, choice, default, lit, where it is built, description), written once the start-up animation
  is over. `python3 ps5/tools/settings-reference.py <dumps>` makes the manual's "Settings reference"
  table from one or more dumps (one on a fresh root, one with frame generation, Sinden, USB
  controllers and tilt on and "GPU on a separate core" off, so their rows show); paste it into
  `ps5/MANUAL.md` whenever the board's table changes.
- `ps5/tools/make-test-disc.py --psx-exe FILE`: an early disc, no SYSTEM.CNF, the program as PSX.EXE, and FILE beside it (OBJ.RRO gives SLPS-00001).
- `SWANSTATION_SETTINGS_SEARCH=<words>`: opens the settings board's search with those words.
- `SWANSTATION_HDR_PAGE=1`: opens Adjust HDR brightness once the start-up animation is over (a PC
  has no HDR output to open it from); script Left/Right/Cross presses and check `hdr test: saved:`
  and `hdr_white`/`hdr_highlights` in `frontend.cfg`.
- A test ROM as BIOS: build `tests/guest/pad_poll.c` (`crt0.S`, `rom.ld`) and make it a ROM with
  `tests/guest/mkrom.py` into `bios/`, so scripted games run without a console's BIOS.
- `SWANSTATION_FAKE_DRIVE`, `SWANSTATION_FAKE_SANDBOX`: the disc drive's code without a drive.
- The logs kept in memory (`log_mode = 1` in the root's `frontend.cfg`), with a game started at
  once (`SWANSTATION_GAME=<cue>`, `SWANSTATION_FRAMES=1500`):
  `SWANSTATION_LOG_FILL=<MiB>` marks that many MiB of lines at the game's first frame, then a
  notice writes the log: its first 512 KiB (the start-up), `[log: N bytes of lines from the middle
  of the session not kept]`, its last 8 MiB. `SWANSTATION_STALL_TEST=<seconds>` holds the frame
  loop once, at the game's 300th frame: after 15 s the watchdog writes the log (`watchdog: no
  frame for 15 s while a game runs`) and the lines go to the file from then on. With
  `SWANSTATION_OVERLAY=<file>` there from the start (the console's menu), it writes nothing.

## What the PC cannot show

The console's driver (RADV on the PS5's GPU), VideoOut (120 Hz, VRR, HDR), the pad and sound
services, the sandbox and its elevator, SMB/NFS against the owner's NAS, and the console's
storage. A change there is "Not run on the console" until a test build says otherwise; give the
owner the exact boot log lines to look for.
