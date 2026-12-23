# PSSwanStation build 33

## New in build 33

Most of this build comes from reading the whole code for faults, and from comparing the emulator with recordings of a console.

### Added

- **More of the texture packs made for newer DuckStation releases** (issue 9; Vulkan, "HD Texture Packs" on): pictures named `texupload-…`, and those with `STP4` or `STP8` in their names, for textures drawn semi-transparent. Both were passed over without a word, so a title screen's picture or a menu's cursor stayed as the game has it. The boot log says when a pack has names of a kind that is not read.
- **Settings, Library, Sources, Data Folder** opens the folder browser; it was only text (issue 10). It chooses the same folder as Data Location's "A folder of my choice". Both say that games are not copied.
- **A `.chd` made from another** (a "parent") opens when the other is in the same folder, and the sub-channel some `.chd` files keep is used.
- **A BIOS file that no PlayStation is known to have** is named on the screen when a game starts; OpenBIOS took its place without a word.

### Changed

- **Less work for the processor**: the recompiler reads and writes the game's main memory by itself. About 20 percent less in the scenes measured on a PC, with the same result to the byte. It leaves more for overclocking, run-ahead and fast forward.
- **The graphics driver (RADV)** takes Mesa main of 2026-12-22 and PS5_Mesa's newest fixes, by Mihawk, for this GPU's geometry stages. The payload SDK is at its newest.
- **Newer libraries**: FFmpeg 9.1, libsmb2 and libnfs of 2026-12-22, and the game and cheat database of 2026-12-21. A share's sign-in takes its random numbers from the console's own source.
- **Films are decoded with the console's own arithmetic.** "Use Old MDEC Routines" is now only for texture packs that replace pictures in video memory, and used only with one.
- **"Preload Texture Replacements"** also reads the pictures of blocks and pages, up to 256 MB (off by default). Later discs of a game use the first disc's pack when they have none, a folder `dumps` is left out as `dump` is, and a picture that cannot be read is tried once.
- **Only what the PS5 needs is left in the source**: SwanStation's OpenGL and Direct3D renderers, its ARM recompilers and its other platforms are gone. What the title does is the same.

### Fixed

Saves, memory cards and your files:

- **A save state loaded while the game was saving** put half of the new save into the memory card's file. The file keeps the whole save it had. Rewinding could do the same.
- **Loading a save state keeps the memory card you have now.** The old card came back with the state, and the game's next save wrote it over the file.
- **A memory card is not lost when its file cannot be written**: a full drive is noticed, and the old file stays. A save longer than five seconds is written when it is done, and with run-ahead one could stay unwritten until the next.
- **A drive with your memory card plugged in after the game had started**: its card was replaced by an empty one. It is left as it is; what is saved goes to a file beside it, and the screen says so.
- **The network share's or cloud's folder emptied from outside** took every memory card here away too. They are kept and sent again. Two consoles that finish at the same moment no longer lose an entry of their list.
- **Data Location**: every change of place brings what the last place holds and the new one does not, also back to the title's folder. Only the first did. Nothing is written over, and copied files keep their time.
- **A data folder at the top of a drive** (`/mnt/ext0/psswanstation`, for example) listed every game twice, and the BIOS files as games (issue 10).
- **Two USB drives**: the one with your `PSSwanStation` folder is used, whatever its place.
- **An update** never leaves the title's folder without its program. "The interface's settings back to the usual" can no longer forget where the files are.
- **A state made with the disc tray open**, or in a homebrew program, switched the game to the shared memory card. One made on another disc of a game brings that disc's cheats, settings and achievements, and a state brings back the controller's analog mode and everything drawn until then.
- **Time played** is kept when the title is closed from the console's menu. Undo after a speedrun's last split gives back the best times too.

Picture:

- **Polygons and lines placed past the console's range of positions**, which wrap around there, were left out by the Vulkan renderer. So were some with drawing areas that end below video memory's last line.
- **Sprites drawn a line at a time** showed the wrong rows of their texture when drawn larger than at 1x.
- **MSAA at 1x** covered half of the pixels along the sides of every shape. Packs' uploads work with MSAA on.
- **PGXP's depth buffer**: in 480 interlaced lines, something that had stood near went on hiding what is behind it; a very long run without a clear could lose some of the drawing; switching it while playing left old depths behind.
- **PGXP**: fractions next to a whole number are added up without a jump, values stored or masked in parts keep what is still true of them, and corners near the edge of the range keep their fractions.
- **Internal resolution or MSAA too large for the console's memory**: the game goes on at 1x and says so. The picture was lost for good.
- **What is copied straight after it was drawn** waits for the drawing (Vulkan), and textures drawn and used again after the texture cache is cleared are as on the console.
- **Downsampling in PAL games of more than 512 lines**, reading back an odd number of columns, one corner of the xBR filter, and the software renderer's picture torn for a moment when a game changes its number of colours.
- **Shader presets**: removing or adding one on USB no longer changes which one a game uses. They keep their own values when they only name them, "1" switches something on as "true" does, and an afterglow no longer begins with the last game's picture.

Emulation:

- **Pausing the CD drive** takes the console's time; most games waited nearly twice as long as they should. A pause during a seek is refused, as on the console.
- **The disc drive**: seeks with the processor overclocked took far too long, a sector that cannot be read is told to the game (it was given the one before), music tracks at double speed play twice as fast, a change of speed while reading counts, and a command with too many parameters is refused.
- **The console's timers**: how far they count, targets of 0, interrupts asked for once or already answered, counting lines, and Timer 0 following the picture's horizontal blanking. With the processor overclocked they keep to the picture, and a change of clock no longer moves them or the sound.
- **The processor** waits for multiplications and divisions as long as the console's does. One that uses a part it has switched off, or that a PlayStation does not have, is stopped as on the console, and an allowed interrupt is taken at once.
- **The geometry engine** takes the console's time for each of its 22 commands.
- **Rare code** that the recompiler took another way than the console: a system call or a write to its own code right after a jump, a return address lost after a load, jumps that chase each other. The title could also end when the memory for compiled code was full.
- **Sound**: interpolated as the console does it, 8-bit sound in films and speech (rare) was noise, and what a game reads back from the sound processor is the console's.
- **Films**: grey ones take the console's time, and by DMA a game gets whole blocks.
- **Registers** of the controllers' port, the serial port, the film decoder and the graphics chip hold what the console's do, and a line of two points in one colour no longer waits for a word too many.
- **Controllers and cards**: the multitap's answer is no longer one access late, "always analog" outlives a restart, pressed sticks are not reported in digital mode, and rarer commands are answered as by a DualShock. A memory card says when a checksum is wrong, refuses sectors it does not have and gives its number.

Disc images:

- **Sectors stored short** (most `.iso` files, `MODE1/2048` and others in a cue sheet) are made whole, so a program that reads whole sectors finds their headers.
- **Cue sheets** with remarks, other tools' lines or a UTF-8 mark open (M3U lists too), and sound tracks in `.wav` files play. A `.bin` that a cue sheet names is no longer listed as a second game when the names differ (not on network shares).
- **`.bin` and `.ecm` files** missed the last two seconds of the disc. `.ppf` patches reach the sectors they name, also with a part past the disc's end. MDS images whose tracks were refused open.
- **Damaged PBP, ECM and CHD files and discs** could end the title. A USB disc read that failed once could leave the game waiting.
- **A game of several discs in two places** started the discs of the wrong one.
- **Homebrew programs** (`.exe`) load to their last byte, and PSF music of several files starts where its first library says.

Cheats and RetroAchievements:

- **Cheats wait until the game's program is in memory.** They were written from the first frame on, over the console's own start.
- **Conditions**: a code with several (F6), and one of one line that is not met, now skip what they should. Codes that write 4 bytes between two words, search and replace, count, compare with or shift registers do what they say. A value a code changes while it is on is put back when it is switched off.
- **A code of a kind that is not known** is shown as one that does not work. A cheat made in Memory Search goes into the cheats folder you chose, and editing one of a group replaces it.
- **Cheats applied once** no longer run in netplay or in hardcore mode, and changing your codes in netplay keeps the session's settings.
- **RetroAchievements**: an unlock made without a connection is kept at once, not forgotten by a run in which nobody signs in, and not sent by another account. The title signs in when the network comes up later; a refused sign-in is not repeated. Hardcore mode holds from the first moment of a game. Rewinding takes back what was counted since.

Interface and network:

- **Circle in an opened choice of Quick Settings** closed the whole menu.
- **Typed text**: paths longer than 64 letters, letters with an accent, numbers that begin with 0.
- **Menu music** goes on when a file cannot be played. Theme videos on a share that does not answer no longer hold the screen, and a damaged font or theme no longer ends the title.
- **A server that hangs up in the middle** no longer ends the title. After rest mode, NFS and FTP connect again at once, covers and updates work when the network comes up after the title, and large states have the time they need to reach the cloud.
- **The web panel**: starting a game while another is read from a share could stop the title for good. It does not give out kept copies of files with passwords, and the boot log does not repeat a line of `network.cfg` it cannot read.
- **The Disc tab** says why drives cannot be read when the title is kept in its sandbox, and "Stay in the sandbox" also lets go of folders outside.
- **A graphics device that is lost**: the title closes in order, with the memory card written. It stood still for ever.
- **The interface's moving pictures** no longer change one that the GPU may still be reading, and the compiler can no longer leave out a write to one bit of a register.

### Tested

The last test build ran on the author's console for 25 minutes and closed normally, with two games from a network share (SMB, as a guest), both at full speed: the new driver, SDK and libsmb2, the Vulkan renderer, frame generation, cheats downloaded, and a texture pack whose `texupload-` and `STP4` pictures were shown.

Everything else was checked on a PC only, and most fixes above were not tried one by one on a console: among them the timers, the disc drive, the multitap, RetroAchievements without a connection, shares with an account, NFS and FTP, two USB drives, and the change of Data Location. All of the title's tests and the core's 17 test programs pass. Against recordings of a console:

- Films: 39 of 76800 pixels differ, each by one step of colour, where 61626 did; in 24 bits, 180 of 115200 values.
- Sound: 512 of 512 samples of four recordings are the same, where 56 to 103 differed by one.
- The processor's exceptions: 17 of 17 checks of a public test program are as on the console, where 4 failed.

Known: with a large texture pack, a picture that is shown for the first time can hold the game for a tenth to a quarter of a second. Characters, numbers and scenes for which a pack has no picture stay as the game has them.

Your settings, saves, states and games are kept when this build is installed over an earlier one. **Save states of earlier builds load; those made with this build do not load in earlier ones.**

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
PSSwanStation | build 33
RADV | PS5_Mesa `75238ae4db32` with `ps5/patches/PS5_Mesa` (Crux2's patches, OGBox's HDR10, PS5_Mesa main's fixes by Mihawk, Mesa main of 2026-12-22): `3b4757e8c1e9`
PS5_Vulkan | `7f492b4c6f67` with `ps5/patches/PS5_Vulkan`: `391e7fd5c1fc`
PS5_PayloadSDK | `88d6e41`
PS5_VKHomebrewUI | `2188642afbcc` with `ps5/patches/PS5_VKHomebrewUI`: `b05fe83e74f4`
libsmb2 | `e2ee5c9`
libnfs | `b66a925`
FFmpeg | n9.1
rcheevos | v12.5.0
glslang | 16.7.0
mbedTLS | v3.6.8
