# PSSwanStation build 29

## New in build 29

### Added

- **The M.2 storage and /mnt/ext0**: a `psx`, `ps1` or `playstation` folder at the top of the console's M.2 storage (`/mnt/ext1`) or `/mnt/ext0` is found as on a USB drive (its games under Internal), and both are places in the folder browser for game folders and for the BIOS, memory card, save state, cheat, cover and texture pack folders. `PSSwanStation/` there is searched for shaders, themes, mods and texture packs.
- **LibCrypt games without an .sbi**: a protected disc with no `.sbi` beside it gets one made from its magic word (225 discs; the words from pop-fe's list, as DKWDRV uses them), so most of these games start from a plain `.bin`/`.cue` or `.chd`. An `.sbi` beside the game is still used first.
- **A serial for early discs with only a PSX.EXE** and no SYSTEM.CNF (28 Japanese games, told by a file only each has, as the PS2's PS1DRV does): their own settings, cheats, covers and achievements now work.

### Changed

- **The graphics driver** is PS5_Mesa main of 17 November 2026 with Crux2's newer patches: memory of buffers the GPU is done with is given back before a new one is made.

### Fixed

- **Covers by serial did not reach every game**: a game remembered as having no libretro cover was never tried at psx-covers, and a game not named as Redump names it had no serial until it was played. Serials written in file names (`[SLUS-01334]`) are used, and GoodTools' and other names are tried as Redump would have them.
- **A folder of your choice outside the title's folder** (Settings, Library, Folders) was read only when another setting had taken PSSwanStation out of its sandbox; it now does so itself.

Your settings, saves, states and games are kept when this build is installed over an earlier one.

## Install or update

1. Copy the `PPSA99248` folder from the ZIP to `/data/homebrew/` on the console, over the old one, or update from the menu's Update.
2. Your own games in `games/` (or on a USB drive, a network share, or a folder you add), your own BIOS in `bios/`. None included, none ever will be.
3. Read `LEGAL.txt` and `README.txt` in the folder.

## Reporting problems

Open an issue with `psswanstation-boot.log` from the title folder (and `.1.log`, `.2.log`), copied before PSSwanStation is started again. With Log Mode set to "Only when something goes wrong", choose "Write Log Now" (Settings, System, Logging) right after the problem. Never attach games, BIOS files, firmware or keys.

## Source

This ZIP was built from PSSwanStation commit `{{COMMIT}}`, this release's tag. The title is distributed under the GNU General Public License, version 3, as a whole, with the additional terms in `licenses/ADDITIONAL-TERMS.txt`: keep the credit to Press5elect. The source of every part is public at the revision it was built from; our commits on PS5_Mesa, PS5_Vulkan and PS5_VKHomebrewUI are in [`ps5/patches`](https://github.com/Press5elect/PSSwanStation/tree/{{COMMIT}}/ps5/patches):

{{SOURCES}}

`licenses/` in the title's folder holds each part's licence, and `licenses/components.json` the same revisions.

SHA-256 of `{{ZIP}}`: `{{ZIP_SHA256}}`

No games, BIOS files, console firmware or keys are included, now or ever: use games you own, from your own discs.

## Build

Component | Version
-- | --
PSSwanStation | build 29
RADV | PS5_Mesa `75238ae4db32` with `ps5/patches/PS5_Mesa` (Crux2's patches, OGBox's HDR10): `78291895cd54`
PS5_Vulkan | `7f492b4c6f67` with `ps5/patches/PS5_Vulkan`: `bb6ac5005456`
PS5_PayloadSDK | `3345cde` (upstream's v0.45)
PS5_VKHomebrewUI | `2188642afbcc` with `ps5/patches/PS5_VKHomebrewUI`: `b05fe83e74f4`
libsmb2 | `161b89e`
libnfs | `e5a697b`
FFmpeg | n9.0.2
mbedTLS | v3.6.7
