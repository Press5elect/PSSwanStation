# PSSwanStation build 32

## New in build 32

### Added

- **Texture packs of `texpage-….png` pictures** (made for newer DuckStation releases, issue 9), with the Vulkan renderer and "HD Texture Packs" on. How the names' hashes are made was learned on the console with a hash finder. A shape is given its picture when its texels and palette match a name; when only the neighbours of a texture differ from what the pack's maker saw (portraits, for one), it is still found by the texels it matched before, or by its palette when the pack agrees on one picture for it. Packs of texture blocks and of whole uploads work as before. The hash finder stays as a diagnosis: with "Write Out Texture Blocks" on too, the boot log says which of a pack's names the game's textures give, and why a picture is not shown.
- **Texture packs keep all of their detail** with every texture filter: with Bilinear, JINC2 (the Beautiful preset's) and xBR their pictures came out blurred or hatched. Drawn smaller than they are, they are averaged and no longer speckle, and their right and bottom edges are drawn whole.
- **Texture block packs (`block-….png`) on large shapes**: a shape reading more than 2 x 2 blocks of a texture, up to a whole page, shows the pack's pictures too, and "Write Out Texture Blocks" writes its blocks out. It kept the game's own texture before (issue 12, proposed by Anostraca).
- **Green Edge Removal** (Settings, Graphics, Textures; off at first): for a game whose 2D backgrounds get thin green lines with a texture filter (Bilinear, JINC2, xBR). Switch it on for that game only: one that draws in pure green would lose it.
- **Data Location, "A folder of my choice"** (Settings, Saving, Storage; issue 10; after OGBox's Data folder, OGBox by Press5elect): any folder on the console's storage, a USB drive, `/mnt/ext0` or the M.2 storage (`/mnt/ext1`), picked in a folder browser that can also make a `PSSwanStation` folder there. Your files are copied into it once, at the next start. When its drive is not plugged in, the title's folder is used, and that is said.

### Changed

- **Settings, Library, Sources, Data Folders** says where to move all of the files: Settings, Saving, Storage, Data Location.
- **The folder browser** can make a folder in the one it shows ("Make a Folder Named PSSwanStation Here").

### Fixed

Picture:

- **The internal resolution changed while a game runs** is drawn at. It went on at the old one until the next start, and Adaptive Resolution Scale had no effect for the same reason.
- **Downsampling "Adaptive"** ended the emulator, or gave a wrong picture.
- **Shaded and lit surfaces** were a little too dark with the Vulkan renderer, at every resolution: colours were cut off where the console rounds them.
- **At 1x with the Vulkan renderer**, textures on polygons take the console's texel at every pixel, and texture filters no longer blur or move sprites drawn at their own size.
- **Flipped sprites** (by the graphics chip's own setting) were drawn unflipped, by every renderer.
- **The graphics chip's palette cache** is there now, with the Vulkan and software renderers: a game that writes over a palette and goes on drawing gets the old colours until it uses another one, as on the console.
- **The mask bit** (pixels a game protects) in copies and replaced uploads (Vulkan), and uploads onto protected pixels (software renderer).
- **Copies within video memory onto themselves**, textures and palettes that go on from video memory's right edge to its left, and fills over that edge (Vulkan).
- **Texture block packs at 1x**: a block's picture went half a texel into the block beside it (Vulkan).
- **A display that is off** (between scenes, while a game loads) is a black picture, as on the console. The last picture stood still instead.
- **Movies**: Chroma Smoothing (24-bit) no longer draws a coloured line down the right side and along the bottom. The software renderer shows all 8 bits of a colour (it showed 5 or 6), and white is fully white. A movie over video memory's right edge has the right colours with an odd number of columns cut off.
- **Frame generation (optical flow, MihawkGen)** stood still for a third of a second, with a gap in the sound, each time a game changed its video mode (into and out of some games' menus). Its shaders are compiled once now, the first time it is used after installing, and kept.

Sound:

- **The sound chip**, from what is known of the console: the "exponential" fade in, the noise's pitch, volume slides to and from an inverted volume, the mute's effect on the reverb, the volumes read back, the time transfers take, and when a voice starts. Games that wait for a sound to end are told on time.
- **Sound brought to the console's 48 kHz properly**, for games, videos and your own music: nothing is lost up to 18 kHz (3.6 dB were at 15 kHz), and the tones added before are gone. The pitch is steadier.
- **No click** where a game's sound breaks off or starts again: a pause, a loaded state, fast forward, a game that comes late. A game that comes late again and again has more sound kept ahead, and after many frames at once the sound no longer stays late.
- **The Glass and Paper sound sets**: the first sound after the start was the title's own.

Emulation and the title:

- **The graphics driver kept none of the shaders it compiled** between starts. It should keep them now, in `radv-shader-cache`; until it is seen to, the emulator keeps its own file of them.
- **The button that closes the menu** over a game reached the game for one frame when still held (issue 11).
- **The title could end by itself**, very rarely, at its start or when a game was started. Seen twice on a PC, never reported from a console.
- **Code a game had replaced** could go on running as it was before, in some cases.
- **The DMA controller**: its interrupts come when the console's do, and a long list to the graphics chip no longer holds back the sound's and the movies' transfers.
- **PGXP's CPU mode** worked some sums out differently from the CPU. Positions a game only moves between registers are now followed in PGXP's memory mode too.
- **Hardware ports** used at other sizes than their own answer as on the console, a game that wrote just past the memory control ports no longer writes over the emulator's memory, and a command the geometry engine does not have no longer ends the title.
- **A controller port's settings**: whether they are shown was decided by a name read from memory already given back.

Saves, discs and files:

- **Memory cards kept with a share or a cloud** went from there when another, empty card folder was chosen, or when the card folder's drive was not plugged in. Nothing is removed then now, and the cards are brought to the new folder. A sync that was cut off could let another console send its older card over a newer one, and a game started from the web panel while another runs now waits for its newest card. A card removed on one console goes on the others too when their card folder is on another drive.
- **A memory card file that cannot be used** was written over with an empty card. It is kept beside it as `<name>.unreadable`, and you are told. A card that could not be written is tried again.
- **Settings, switched-on cheats and covers** are no longer lost when the storage is full while they are written.
- **The web panel** could give out the cloud's sign-in file to someone who had the panel's key.
- **The second disc of a set**, started on its own or with a saved state, has its own LibCrypt data.
- **Disc images**: several faults with `.pbp` sets, `.ppf` patches with undo data and `.psf` files, and damaged images no longer end the title.
- **CD-ROM Seek Speedup**: 2x to 10x were all as fast as "Infinite". They are what they say now.
- **A reset with Internal Run-Ahead on** stays a reset, the disc drive answers Init once, and the movie decoder goes on after an empty command.
- **A damaged save state** (with a line half drawn) is refused, and a cheat cut off in its middle no longer reads past its end. The first could end the title (fix from SwanStation).

### Tested

A test build ran on the author's console for 19 minutes and four games, and closed normally: the resolution changed while games ran, a change of renderer in a game, both renderers, Downsampling "Adaptive", a save state loaded, games from a network share, and `texpage-` pictures shown.

On a PC, the graphics, DMA, port and geometry engine changes were compared with recordings of a console published with JaCzekanski's ps1-tests, and with what psx-spx and PCSX-Redux say of it. In nine of its graphics programs the software renderer gives the console's video memory pixel for pixel; the Vulkan renderer at 1x differs by one step (of 31) of a colour in two of them.

What was added or fixed after it was checked on a PC only: Green Edge Removal, texture block packs on large shapes, the driver's kept shaders, and everything under "Saves, discs and files". Three new tests (cards kept with a cloud, disc images, small programs on the emulator's core) fail on the code before those fixes and pass now, and a game drew the same pictures before and after them.

Also not checked on a console: Data Location in `/mnt/ext0` and on the M.2 storage. Not done: the OpenGL and Direct3D renderers, which this title does not have, lack some of the picture fixes.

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
