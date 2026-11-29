# PSSwanStation - SwanStation as a PS5 homebrew title

This fork is SwanStation with a PS5 frontend of its own in [`ps5/`](ps5/): a native title (`PPSA99248`) for a jailbroken PS5, drawing with Vulkan through the RADV driver, with a library for the controller, every setting of the emulator, save states, cheats, RetroAchievements and more. The work is on the branch `ps5-port`.

- **Latest release: [build 29](https://github.com/Press5elect/PSSwanStation/releases/latest)** (the ZIP to copy to the console and its SHA-256; the release names the public revision of every part's source)
- The manual, every screen and setting: [`ps5/MANUAL.md`](ps5/MANUAL.md)
- What it does and how to use it: [`ps5/README.txt`](ps5/README.txt)
- What changed in each build: [`ps5/CHANGELOG.txt`](ps5/CHANGELOG.txt)
- How it is built: [`ps5/docs/dev/building.md`](ps5/docs/dev/building.md); a release: [`ps5/docs/dev/releasing.md`](ps5/docs/dev/releasing.md)
- What leaves the console and what is kept: [`ps5/PRIVACY.md`](ps5/PRIVACY.md)
- Licences of every part: [`ps5/licenses/README.txt`](ps5/licenses/README.txt)
- Working on it (building, testing, releasing, open work): [`ps5/docs/README.md`](ps5/docs/README.md)

### Build 29

#### Added

- **The M.2 storage and /mnt/ext0**: a `psx`, `ps1` or `playstation` folder at the top of the console's M.2 storage (`/mnt/ext1`) or `/mnt/ext0` is found as on a USB drive (its games under Internal), and both are places in the folder browser for game folders and for the BIOS, memory card, save state, cheat, cover and texture pack folders.
- **LibCrypt games without an .sbi**: a protected disc with no `.sbi` beside it gets one made from its magic word (225 discs), so most of these games start from a plain `.bin`/`.cue` or `.chd`.
- **A serial for early discs with only a PSX.EXE** (28 Japanese games): their own settings, cheats, covers and achievements now work.

#### Changed

- **The graphics driver** is PS5_Mesa main of 17 November 2026 with Crux2's newer patches: memory of buffers the GPU is done with is given back before a new one is made.

#### Fixed

- **Covers by serial did not reach every game**: a game remembered as having no libretro cover was never tried at psx-covers, and a game not named as Redump names it had no serial until it was played. Serials written in file names are used, and GoodTools and other names are tried as Redump would have them.
- **A folder of your choice outside the title's folder** was read only when another setting had taken PSSwanStation out of its sandbox; it now does so itself.

**Author and credit.** The PS5 title (everything in `ps5/` and the changes to SwanStation for it) is Copyright (C) 2026 [Press5elect](https://github.com/Press5elect), under the GNU General Public License, version 3 or later, with one additional term under its section 7(b): anyone who passes on this work or a work based on it, in source or binary form, must keep its author's attributions and credit "PSSwanStation by Press5elect" wherever the work shows its credits. That holds however a copy or an adaptation is made, AI tools included. The term is in [`ps5/licenses/ADDITIONAL-TERMS.txt`](ps5/licenses/ADDITIONAL-TERMS.txt). SwanStation and the libraries keep their own licences and authors.

> **Piracy is not condoned.** Neither this repository nor any release of it contains games, BIOS files, console firmware or decryption keys, and none will ever be provided or linked to. Use only games you own, from your own discs, and BIOS files dumped from hardware you own.

A work in progress: not every part has been checked on a console one by one, and each release says which has.

PSSwanStation is an unofficial port. It is not affiliated with or endorsed by Sony Interactive Entertainment, the libretro team or the DuckStation project. "PlayStation" and "PS5" are trademarks of Sony Interactive Entertainment. Vulkan is a registered trademark of the Khronos Group; the RADV port in this title is not a conformant product.

What follows is SwanStation's own README.

---

# SwanStation - PlayStation 1, aka. PSX Emulator
[Features](#features) | [System Requirements](#system-requirements) | [Disclaimers](#disclaimers)

SwanStation is a hard fork and open-source Libretro core implementation of DuckStation, which is an emulator of the Sony PlayStation(TM) console, focusing on playability, speed, and long-term maintainability. The goal is to be as accurate as possible while maintaining performance suitable for low-end devices. "Hack" options are discouraged, the default configuration should support all playable games with only some of the enhancements having compatibility issues.

A "BIOS" ROM image can be used, but is not required. You can use an image from any hardware version or region, although mismatching game regions and BIOS regions may have compatibility issues. A ROM image is not provided with the emulator for legal reasons, you should dump this from your own console using Caetla or other means. If no ROM image is provided, [OpenBIOS](https://pcsx-redux.consoledev.net/openbios/) will be used instead.

## Features

SwanStation features include:

 - CPU Recompiler/JIT (x86-64, armv7/AArch32 and AArch64)
 - Hardware (D3D11, OpenGL, Vulkan) and software rendering
 - Upscaling, texture filtering, and true colour (24-bit) in hardware renderers
 - PGXP for geometry precision, texture correction, and depth buffer emulation
 - Adaptive downsampling filter
 - Post processing shader chains
 - "Fast boot" for skipping BIOS splash/intro
 - Save state support
 - Supports bin/cue images, raw bin/img files, MAME CHD, single-track ECM, MDS/MDF, and unencrypted PBP formats.
 - Direct booting of homebrew executables
 - Direct loading of Portable Sound Format (psf) files
 - Digital and analog controllers for input (rumble is forwarded to host)
 - Namco GunCon lightgun support (simulated with mouse)
 - NeGcon support
 - Emulated CPU overclocking
 - Multitap controllers (up to 8 devices)
 - RetroAchievements
 - Automatic loading/applying of PPF patches

## System Requirements
 - A CPU faster than a potato. But it needs to be x86_64, AArch32/armv7, or AArch64/ARMv8, otherwise you won't get a recompiler and it'll be slow.
 - For the hardware renderers, a GPU capable of OpenGL 3.1/OpenGL ES 3.0/Direct3D 11 Feature Level 10.0 (or Vulkan 1.0) and above. So, basically anything made in 2013 or later.

### Region detection and BIOS images
By default, SwanStation will emulate the region check present in the CD-ROM controller of the console. This means that when the region of the console does not match the disc, it will refuse to boot, giving a "Please insert PlayStation CD-ROM" message. SwanStation supports automatic detection disc regions, and if you set the console region to auto-detect as well, this should never be a problem.

The region checking can be disabled in the console options tab. This is the only way to play unlicensed games or homebrew which does not supply a correct region string on the disc, aside from using fastboot which skips the check entirely.

Mismatching the disc and console regions with the check disabled is supported, but may break games if they are patching the BIOS and expecting specific content.

### LibCrypt protection and SBI files

A number of PAL region games use LibCrypt protection, requiring additional CD subchannel information to run properly. libcrypt not functioning usually manifests as hanging or crashing, but can sometimes affect gameplay too, depending on how the game implemented it.

For these games, make sure that the CD image and its corresponding SBI (.sbi) file have the same name and are placed in the same directory. SwanStation will automatically load the SBI file when it is found next to the CD image.

For example, if your disc image was named `Spyro3.cue`, you would place the SBI file in the same directory, and name it `Spyro3.sbi`.

## Tests
 - Passes amidog's CPU and GTE tests in both interpreter and recompiler modes, partial passing of CPX tests

## Disclaimers

"PlayStation" and "PSX" are registered trademarks of Sony Interactive Entertainment Europe Limited. This project is not affiliated in any way with Sony Interactive Entertainment.
