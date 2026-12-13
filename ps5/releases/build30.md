# PSSwanStation build 30

## New in build 30

### Added

- **Trophy notifications for RetroAchievements**: an unlock is the console's own trophy notification, with the achievement's badge and the trophy sound, and a mastered game the platinum trophy's (Settings, Network, RetroAchievements, Use System Trophy Notifications; on at first). From Crux2 (Crux2 by Press5elect).
- **Go back to the build before**: an update keeps the build it replaces, and Triangle on the Update page ("Go back to build N") puts it back (after OGBox's, OGBox by Press5elect). Square ("Skip this build") stops a build being offered.
- **MDEC Deblocking** (Settings, Graphics, Movies; off at first): the faint grid of 8x8 squares in coarsely coded movies smoothed, with Strength, Adaptive and Chroma-Aware.
- **Sinden Lightgun status** (Settings, Controllers, Lightgun): the gun's state, what its camera sees, the aim and the buttons held, and Calibrate.

### Changed

- **The graphics driver** takes Mesa main of 20 November 2026 and 20 later upstream fixes, as OGBox carries them.
- **Frame generation**: a still, dithered picture no longer shimmers (the still guard, from OGBox). Real movement is drawn as before.
- **Secure downloads** use mbedTLS 3.6.8, its security release (among its fixes, a server can no longer have part of the TLS handshake skipped). FFmpeg 9.0.3 and glslang 16.7.0, their newest releases.
- **NFS shares**: libnfs of 10 December 2026, with its fixes for empty file handles, absolute links and long paths.
- **Sinden Lightgun**: the pump is the GunCon's reload (a shot off the screen), and the gun's front buttons are the GunCon's A and B.

### Fixed

- **Memory-card sync**: changing the share's folder or the cloud account no longer moves every card to `data/sync/removed`; a folder that refuses to be listed stops the sync; a card changed on both sides is sent only once the other copy is kept; Sync Now over a game waits for the game to close.
- **Quick Settings** change the value in effect, including a game's own (a game's own Internal Resolution Scale stayed as it was), and show the value chosen, not one held for now by Adaptive Resolution.
- **Game Settings' Undo** takes a game's own value away instead of writing the general one as the game's.
- **The button that closes the menu** no longer reaches the game as well, nor does a shortcut's button still held.
- **Netplay**: Reset Game and a change of disc are refused, as they parted the two consoles.
- **A Sinden Lightgun for player 2** plays with no second pad in the console; a GunCon shot off the screen stays pulled while held.
- **Updates**: a cut-off update keeps its backup until it is put back; a secure download is no longer followed to plain HTTP.
- **SMB shares**: a file the share refuses to replace is no longer lost; odd file names on SMB and NFS are left out instead of read under another name.
- **Smaller fixes**: a motor left running stops; the PlayStation Mouse's first touch after the menu; the card manager's copies; the interface no longer stands still while the cloud sign-in is renewed; the next game starts at the scale chosen; closing a game with its own hardware renderer over a Software default (pull request 7, by Anostraca); texture-pack blocks next to drawn video memory (pull request 8, by Anostraca).

Not yet tried on a console in this build: the trophy notifications, going back, Skip this build, the still guard, the Sinden status page and the new graphics driver here (OGBox ran it for 7.5 minutes at 120 Hz).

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
PSSwanStation | build 30
RADV | PS5_Mesa `75238ae4db32` with `ps5/patches/PS5_Mesa` (Crux2's patches, OGBox's HDR10, Mesa main of 2026-11-20 and later fixes): `c9a92597421d`
PS5_Vulkan | `7f492b4c6f67` with `ps5/patches/PS5_Vulkan`: `1e273629cd09`
PS5_PayloadSDK | `3345cde` (upstream's v0.45)
PS5_VKHomebrewUI | `2188642afbcc` with `ps5/patches/PS5_VKHomebrewUI`: `b05fe83e74f4`
libsmb2 | `161b89e`
libnfs | `3043455`
FFmpeg | n9.0.3
mbedTLS | v3.6.8
