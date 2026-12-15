# PSSwanStation build 31

## New in build 31

### Added

- **Cheats from GameHacking.org** (from Crux2, Crux2 by Press5elect): "Download cheats for this game" at the end of a game's cheats finds the disc's release in the site's PlayStation list (by its serial, then its revision; by its exact title only where the list names no serial and the region has one release), sends the game page's own export form with the format it offers for RetroArch, and keeps the site's file as it is, in `cheats/<serial>.gamehacking.cht`. Its codes are listed with the rest: values to fill in are chosen with Left and Right, and codes this emulator does not run are listed greyed. Nothing is downloaded without the player's word; a game the site has nothing for is not asked again for a week (asked again, it says why it had nothing: no codes, or no release that is this disc's), and a Cloudflare check is said plainly. A few seconds go by between the site's pages (it is someone's server), and the line says each step. Where the codes came from (the game page, the release, its serials and CRC32, the format) is kept in `data/cache/gamehacking/<serial>.source` and shown with the line; the boot log's `cheats: gamehacking.org:` lines say each step and why one failed.
- **Update and delete GameHacking.org's cheats**: "Update cheats for this game", and Settings, Network, "Bring GameHacking.org's cheats up to date" for every game downloaded before, replace a file only when the new download is whole and written; a file changed by hand is then kept beside it, each change under its own name (`.edited`, `.edited.2` ...), and a game brought up to date while it runs is listed with its new codes when its cheats are next shown. "Delete GameHacking.org's cheats" removes them.
- **`tools/make-libretro-cheats.py`**: `--gamehacking` adds downloaded GameHacking.org files to the libretro database's zip (not done for a release), `--fetch-gamehacking` downloads them for the serials named; the zip is the same for the same files, and one serial's two releases' entries of the same name are told apart.

### Changed

- **The game database** (descriptions, and the serials of discs found by name) is made from the libretro database of 13 December 2026: six more discs, and the details of four corrected.
- **The libretro cheats** come from the same database: one game's file has a new code.
- **`PRIVACY.md`, `README.txt` and the manual** say what is sent to GameHacking.org and when: the game's title to find it in the site's list, then the game's page and its codes' export (the page's own form, with the disc's serial as the file's name) and the cookies the site sets, only when a download or an update is chosen.
- **The repository's README** is rewritten (by Press5elect).

The test build of this release passed the owner's test on a console: GameHacking.org's cheats download and work.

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
PSSwanStation | build 31
RADV | PS5_Mesa `75238ae4db32` with `ps5/patches/PS5_Mesa` (Crux2's patches, OGBox's HDR10, Mesa main of 2026-11-20 and later fixes): `c9a92597421d`
PS5_Vulkan | `7f492b4c6f67` with `ps5/patches/PS5_Vulkan`: `1e273629cd09`
PS5_PayloadSDK | `3345cde` (upstream's v0.45)
PS5_VKHomebrewUI | `2188642afbcc` with `ps5/patches/PS5_VKHomebrewUI`: `b05fe83e74f4`
libsmb2 | `161b89e`
libnfs | `3043455`
FFmpeg | n9.0.3
mbedTLS | v3.6.8
