# PSSwanStation build 30

## New in build 30

### Added

- **Trophy notifications for RetroAchievements**: an unlock is the console's own trophy notification, with the achievement's badge and the trophy sound, and a mastered game the platinum trophy's (Settings, Network, RetroAchievements, Use System Trophy Notifications; on at first). Through libSceNotification, or a small payload sent to the payload loader when the title may not use it; without either, the title's own notice as before. Notifications still waiting when PSSwanStation closes are shown at once. From Crux2 (Crux2 by Press5elect).
- **Go back to the build before**: an update keeps the build it replaces (unless the drive would be left with less than 256 MB free), and Triangle on the Update page ("Go back to build N") checks it and puts it back (after OGBox's, OGBox by Press5elect). A kept copy that is not whole, or does not belong to the build running, is not offered.
- **Skip this build**: Square on the Update page stops a build being offered; a newer one is offered again.
- **MDEC Deblocking** (Settings, Graphics, Movies; off at first): the faint grid of 8x8 squares in coarsely coded movies smoothed, with Strength (Low, Medium, High), Adaptive (follows the movie's own quantizer) and Chroma-Aware.
- **Sinden Lightgun status** (Settings, Controllers, Lightgun): the gun's state, its camera's pictures and what it sees, the screen found, the aim and the buttons held, and Calibrate.

### Changed

- **The graphics driver** takes Mesa main of 20 November 2026 and 20 later upstream fixes, as OGBox carries them; the boot log gives the time the display's open and its 119.88 Hz mode took.
- **Frame generation**: a still, dithered picture no longer shimmers (the still guard, from OGBox). Real movement is drawn as before.
- **Secure downloads** use mbedTLS 3.6.8, its security release (among its fixes, a server can no longer have part of the TLS handshake skipped).
- **FFmpeg 9.0.3** (themes' videos, the Sinden Lightgun's camera) and **glslang 16.7.0** (shader presets from a USB drive), their newest releases.
- **NFS shares**: libnfs of 10 December 2026: an empty file handle from the server refused, an absolute link followed from the share's root, a path too long for one request walked in parts.
- **Sinden Lightgun**: the pump is the GunCon's reload (a shot off the screen), and the keys a and c are the GunCon's A, b and d its B, as Sinden's setup sends them.
- **The boot log** names every settings change, its value and whether it is the general value or the game's own, and every ten seconds of a game says where the display's images were waited for and why.
- **Log Mode and Data Location** are named "(Restart)", as they take effect at the next start.
- **The frame clock's wait** pauses between looks instead of spinning.

### Fixed

- **Memory cards on a share or in the cloud were moved to `data/sync/removed`** when the share's folder was changed or another account signed in to. A new place now starts as a first sync: nothing removed, the cards sent there.
- **A share folder that refuses to be listed** stops the sync instead of being taken for an empty one (which also removed every card).
- **A card changed both here and on the share** is sent only once the other copy is kept beside it; when it cannot be kept, the sync stops and nothing is replaced. The same the other way.
- **Sync Now and a cloud sign-in over a running game** wait for the game to close, instead of changing the card the game has open.
- **Quick Settings changed nothing** for a setting the game has its own value for (a game's own Internal Resolution Scale stayed as it was); they now change the value in effect.
- **A setting held for now** (Internal Resolution Scale lowered by Adaptive Resolution, frame generation's run-ahead) shows the value chosen with a note of the one held, and Left and Right step from it; a new choice is taken at once.
- **The general settings** show the general value while a game with its own value runs, not the game's.
- **Undo (L3) in Game Settings** takes a game's own value away instead of writing the general one as the game's, and undoes only that game's changes.
- **The next game started at the scale Adaptive Resolution held** in the one before, not at the one chosen.
- **The button that closes the menu** (Cross on Resume, or Circle) no longer reaches the game as well.
- **A shortcut's button** (R2 of fast forward, L2 of rewind) still held when OPTIONS is let go no longer reaches the game until pressed again.
- **Closing a game crashed** when its own settings take the hardware renderer above 1x while the general renderer is Software (pull request 7, by Anostraca).
- **Texture-pack blocks** whose palette shares a 32x32 tile with drawn video memory are replaced after a plain start (pull request 8, by Anostraca).
- **A motor running when the game closes**, or when Vibration is turned off, stops; the next game could start with it on.
- **The PlayStation Mouse on the touch pad**: the first touch after the menu is no longer a jump, and a fast swipe stops soon after the finger does.
- **Netplay**: Reset Game and a change of disc are refused, as they parted the two consoles; a change of disc ends an input recording.
- **A Sinden Lightgun set for player 2** plays with no second pad in the console.
- **A GunCon shot off the screen** stays pulled while held (it reached the game for one frame).
- **Play Input Recording** has its place on the board (Settings, System, Input Recording), not under Other.
- **The interface stood still** while the cloud's sign-in was renewed (up to 30 seconds).
- **Deleting a save in the card manager** deletes nothing when the copy to keep first cannot be written, and two copies kept in the same second no longer overwrite each other.
- **The list of games found on network shares** is written whole or not at all; a cut-off list had games missing.
- **A file written to an SMB share** is no longer lost when the share refuses the new one: the old file is moved aside and put back.
- **A file on an SMB or NFS share named empty, "." or "..", or with a slash or control character** is left out instead of read under a different name.
- **An update that was cut off** keeps its backup until the old files are put back; a new download no longer clears it.
- **A secure download** (updates, covers, achievements, cloud saves) is no longer followed to a plain HTTP address.
- **Memory**: what the title's heap frees is given back every ten seconds and when a game closes.
- **Two threads failing at once** give one whole crash report, not two mixed.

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
PSSwanStation | build 30
RADV | PS5_Mesa `75238ae4db32` with `ps5/patches/PS5_Mesa` (Crux2's patches, OGBox's HDR10, Mesa main of 2026-11-20 and later fixes): `c9a92597421d`
PS5_Vulkan | `7f492b4c6f67` with `ps5/patches/PS5_Vulkan`: `1e273629cd09`
PS5_PayloadSDK | `3345cde` (upstream's v0.45)
PS5_VKHomebrewUI | `2188642afbcc` with `ps5/patches/PS5_VKHomebrewUI`: `b05fe83e74f4`
libsmb2 | `161b89e`
libnfs | `3043455`
FFmpeg | n9.0.3
mbedTLS | v3.6.8
