# PSSwanStation build 34

## New in build 34

A small build: a fault of the graphics driver, and firmware 14.20 to 14.42. Both come from the author's other titles, OGBox and Cemu-PS5.

### Added

- **Firmware 14.20 to 14.42**: PSSwanStation can leave its sandbox there, which USB drives, the disc drive, Data Location, folders of your choice and USB controllers need, and RetroAchievements' unlocks can show as the console's own notifications. The two small helper programs that do this knew firmware up to 14.10 and ended at once on a newer one.
- **When the helper does not answer**, the message and the boot log say which firmware it knows. The boot log's second line has the console's system software and where the title was loaded.

### Fixed

- **The graphics driver could take the GPU for finished, for good**, when one part of the title asked while another handed work over. From then on nothing waited for the GPU, and memory it was still reading was used again: a shattered or flickering picture, or a crash, until the title was closed.

### Changed

- **The driver wakes sooner after the GPU has finished.** A wait of a few milliseconds ended up to a millisecond late.
- **The driver hands its work to the console from a thread of its own**, so the emulator does not wait for the system software meanwhile.
- **"GPU Wait Sleep Time"** is now the longest sleep: a sleep is a sixteenth of the time waited so far, up to it.
- **Newer parts**: the graphics driver (RADV) takes Mesa main of 2026-12-28, libnfs is of 2026-12-26 (a file name with a slash in it, from a server that is not to be trusted, is refused), and the game and cheat database is of 2026-12-28.

### Tested

**Nothing new in this build has run on a console yet**, and no console with firmware 14 was at hand: reports are welcome, with the boot log. The driver's three changes ran on a console in a test build of OGBox.

On a PC:

- The old driver takes the GPU for finished at once in a test made for it; the new one does not in 20 million questions asked while another thread hands work over.
- By a simulated clock, a wait of 3 ms ends about 0.1 ms after the GPU, and not 0.5.
- The title ran on the PS5's own part of the driver with six sets of options, with the new thread and without it: the same pictures. A PC does not run the GPU's work there.
- The helpers' start-up code takes all 30 firmware versions from 1.00 to 14.42; build 33's stopped at 14.10.
- All of the title's tests and the core's 17 test programs pass.

Your settings, saves, states and games are kept when this build is installed over an earlier one. **Save states made with build 33 or later do not load in builds before 33.**

## Install or update

1. Copy the `PPSA99248` folder from the ZIP to `/data/homebrew/` on the console, over the old one, or update from the menu's Update.
2. Your own games in `games/` (or on a USB drive, a network share, or a folder you add), your own BIOS in `bios/`. None included, none ever will be.
3. Read `LEGAL.txt` and `README.txt` in the folder.

## Reporting problems

Open an issue with `psswanstation-boot.log` from the title folder (and `.1.log`, `.2.log`), copied before PSSwanStation is started again. With Log Mode set to "Only when something goes wrong", choose "Write Log Now" (Settings, System, Logging) right after the problem. Never attach games, BIOS files, firmware or keys.

## Source

This ZIP was built from PSSwanStation commit `{{COMMIT}}`, this release's tag. The title is distributed under the GNU General Public License, version 3, as a whole, with the additional terms in `licenses/ADDITIONAL-TERMS.txt`: keep the credit to Press5elect. The source of every part is public at the revision it was built from; our changes to PS5_Mesa, PS5_Vulkan, PS5_PayloadSDK and PS5_VKHomebrewUI are in [`ps5/patches`](https://github.com/Press5elect/PSSwanStation/tree/{{COMMIT}}/ps5/patches):

{{SOURCES}}

`licenses/` in the title's folder holds each part's licence, and `licenses/components.json` the same revisions.

SHA-256 of `{{ZIP}}`: `{{ZIP_SHA256}}`

No games, BIOS files, console firmware or keys are included, now or ever: use games you own, from your own discs.

## Build

Component | Version
-- | --
PSSwanStation | build 34
RADV | PS5_Mesa `75238ae4db32` with `ps5/patches/PS5_Mesa` (Crux2's patches, OGBox's HDR10, PS5_Mesa main's fixes by Mihawk, Mesa main of 2026-12-28, the waits for the GPU from Cemu-PS5 and OGBox): `b13a4c0b3e6a`
PS5_Vulkan | `7f492b4c6f67` with `ps5/patches/PS5_Vulkan`: `7b4e18d09ab8`
PS5_PayloadSDK | `88d6e41`; the two helpers' start-up code with `ps5/patches/PS5_PayloadSDK`
PS5_VKHomebrewUI | `2188642afbcc` with `ps5/patches/PS5_VKHomebrewUI`: `b05fe83e74f4`
libsmb2 | `e2ee5c9`
libnfs | `f81044a`
FFmpeg | n9.1
rcheevos | v12.5.0
glslang | 16.7.0
mbedTLS | v3.6.8
