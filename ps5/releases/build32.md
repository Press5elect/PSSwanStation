# PSSwanStation build 32

## New in build 32

### Fixed

- **A cheats file from GameHacking.org changed by hand twice** lost the first change at the second update (both were kept as `.edited`). Each change is now kept under its own name (`.edited`, `.edited.2` ...), and when one cannot be kept, nothing is replaced.
- **A download that could not be saved** moved your changed file aside anyway, so its codes went from the list. The changed file is now moved only once the new download is written.
- **A game asked again within the week** said only that GameHacking.org had no codes; it now says why it had nothing then (no codes, or no release that is this disc's).
- **A game brought up to date from Settings while it runs** is listed with its new codes when its cheats are next shown (they stayed the old ones until the game was started again).
- **`tools/make-libretro-cheats.py --gamehacking`**: two releases' files of one serial with entries of the same name are told apart, not written twice under one name.

The test build of this release passed the owner's test on a console.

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
PSSwanStation | build 32
RADV | PS5_Mesa `75238ae4db32` with `ps5/patches/PS5_Mesa` (Crux2's patches, OGBox's HDR10, Mesa main of 2026-11-20 and later fixes): `c9a92597421d`
PS5_Vulkan | `7f492b4c6f67` with `ps5/patches/PS5_Vulkan`: `1e273629cd09`
PS5_PayloadSDK | `3345cde` (upstream's v0.45)
PS5_VKHomebrewUI | `2188642afbcc` with `ps5/patches/PS5_VKHomebrewUI`: `b05fe83e74f4`
libsmb2 | `161b89e`
libnfs | `3043455`
FFmpeg | n9.0.3
mbedTLS | v3.6.8
