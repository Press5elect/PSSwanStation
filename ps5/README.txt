PSSwanStation
=============

A PlayStation (PS1) emulator as a PS5 homebrew title: SwanStation, the
libretro fork of DuckStation, with a controller interface of its own, drawing
with Vulkan (the RADV driver, linked into the title). PSSwanStation is the
title; SwanStation is the emulator inside it.

It contains no games and no original BIOS. Use games you own, from your own
discs.

The full manual, with every screen and setting, is ps5/MANUAL.md in the
repository: https://github.com/Press5elect/PSSwanStation/blob/ps5-port/ps5/MANUAL.md


Installing
----------

Copy the folder PPSA99248 to /data/homebrew/ on the console (FTP), so that
/data/homebrew/PPSA99248/eboot.bin exists, and let your homebrew loader
(ShadowMount, or whichever you use) register it. The swan icon appears on the
home screen.

The title needs a jailbroken console with kstuff running.


Where things go (all inside /data/homebrew/PPSA99248/)
------------------------------------------------------

  games/        your games; folders inside it are scanned too
  bios/         optional BIOS files of an original console
  covers/       cover pictures, named as the game's file: <name>.png or .jpg
  cheats/       your own cheat files, <serial>.cht (SLUS-12345.cht)
  textures/     texture packs, one folder for each game: textures/<serial>/
  layouts/      Aurora cover layouts (.cfljson), offered as library views
  themes/       ES-DE themes, a folder each, offered as library views
  media/        pictures and videos for ES-DE themes, in ES-DE's folders:
                covers/, screenshots/, marquees/, miximages/... (<file
                name>.png), videos/ (<file name>.mp4)
  borders/      pictures for the sides of a 4:3 picture: <serial>.png or
                default.png
  music/        your own menu music: any .ogg, .mp3 or .wav files, played
                shuffled with Menu Music "My music folder" (Audio)
  mods/         mods for games, a folder each (see the manual)
  memcards/     import/ for cards and saves to bring in, export/ for saves
                put out
  network.cfg   the network share or FTP server to read games from
  data/         memory cards (data/saves) and their backups, save states,
                settings: written by the title
  logs/         the emulator's log of the last two runs

All of these but games/ and logs/ can live in /data/psswanstation/ instead,
where replacing or deleting the title's folder cannot touch them: see "Keeping
your files outside the title folder" below.

Game formats: .chd, .cue with its .bin files, .iso, .img, .pbp, .ecm, .mds,
and PlayStation programs (.exe, .psexe). A game on several discs named
"... (Disc 1)", "... (Disc 2)" is shown once; its discs share one memory card,
its details choose the disc it starts from, and the menu changes disc while
playing. Playlist files (.m3u) are not shown: the discs they list are grouped
by their names anyway.

BIOS: none is needed. The built-in OpenBIOS starts most games. An original
BIOS is more compatible: scph5500.bin (Japan), scph5501.bin (America),
scph5502.bin (Europe), in bios/.


Controls
--------

In the menus
  D-pad, left stick     move
  Cross / Circle        confirm / back (they can be swapped in Settings); back
                        in the library asks whether to close PSSwanStation
  L1, R1                the library's tabs; a settings section
  L2, R2                in the library, the letter before and the letter after;
                        in other lists, a page up or down
  Touch pad             in the library, search
  Square                in the library, sorting, filters and scanning; in
                        settings, back to the default; in a game's details,
                        the next disc
  Triangle              a game's details
  OPTIONS               the menu

In a game
  The DualSense is the PlayStation controller, button for button.
  Players 2 to 4 are the other users logged in on the console, each with
  their own controller (see "More players" below).
  Touch pad, left half   SELECT   (press the pad down)
  Touch pad, right half  START
  OPTIONS, tapped        PSSwanStation's menu: save and load states, change
                         disc, cheats and patches, netplay, achievements,
                         settings, reset, close
  OPTIONS held, and      R2 fast forward        L2 rewind
                         R1 save a state        L1 load it
                         Left, Right another slot
  ("Hotkeys", in Settings under Controls, switches these off;
  the menu then opens the moment OPTIONS is pressed.)


The library
-----------

Games come from four places: Internal (the games folder), USB, Network and the
Disc Drive (a USB CD or DVD drive with a disc in it). Each has a tab at the
top once it has games, and a place with none is not shown: with games in the
folder only there is the one tab, and L1 and R1 appear when there is a second.
With no games anywhere the screen says where each place's games go.

Square opens "Sort and filter": the order (by name, last played, most played,
year, size), what is shown (everything, favourites, games not played yet,
hidden games), one region alone, the view, and "Scan For Games", which looks
through every place, so a drive plugged in or a share filled since gets
its tab. The header shows the time (Settings, Library, "Show Clock").

The views: Shelves (the usual one, below), Covers (a grid, with what was
played lately on a shelf above it), List (names, with the cover and the
description beside them), and five that stand the covers in space as cases,
the way Aurora, the Xbox 360's homebrew dashboard, shows games:

  Flow      the case under the cursor faces you, the others lean towards it
            from both sides, on a floor that mirrors them
  Row       a flat row, the one under the cursor nearer
  Wall      three rows across the screen that bend away at the ends
  Cascade   the one under the cursor at the left, the next ones behind one
            another away to the right, with its description
  Wheel     a wheel at the right turning past the one under the cursor (Up
            and Down turn it), with its description at the left

Left and Right move through them (Up and Down too, in the Wall and the
Wheel); L2, R2, the search and everything else work as in the grid. The view
is also chosen in Settings, Library, "Library View".

Game videos: when the cursor stays on a game for a moment (2 seconds at
first), its video plays: in the cover's place in Shelves, List and the
game's details, and behind the covers in Covers and the views in space. The
menu music is lowered meanwhile. Settings, Library, Videos switches them,
their sound and the wait (also Square, "Video Previews"). A game's video is
videos/<file name>.mp4 in its games folder, media/videos, or ES-DE's
downloaded_media/psx/videos, as below.

Aurora's own layouts work too, as an experiment: copy a layout file
(.cfljson, from Aurora's Media/Layouts folder or one of the collections of
them) to layouts/ and it is in the list of views by its name. Aurora's code
is not public, so I worked out what a layout's numbers mean from the layouts
themselves: one may look somewhat different here, and a layout made for the
Xbox's tall cases stands PlayStation covers a little smaller.

ES-DE themes (es-de.org) draw the whole library as they do in ES-DE: the
theme's list of games, pictures, fonts and details. Settings, Library,
"ES-DE themes", "Get themes" fetches one from the list ES-DE's own theme
downloader offers; or copy a theme's folder to themes/. There the theme's
variant, colours, font size and aspect ratio are chosen too. Pictures ES-DE
has scraped go in media/ (its downloaded_media/psx folder copies in as it
is), and its videos (MP4, H.264) play wherever the theme puts them. Pictures and
videos are also found in any games folder, on the console, a USB drive or a
network share: in its videos/, covers/, marquees/... folders (roms/psx/videos),
in media/ or downloaded_media/psx/ inside it or beside it, and in Batocera's
images/ folder. Each theme is its author's, under its own licence, and is not
part of PSSwanStation.

Finding a game: L2 and R2 jump to the letter before and the letter after
(the letters stand down the right edge for a moment). Pressing the touch pad
opens the search: a keyboard for the D-pad on the left (Cross types, Square
deletes, Triangle is a space) and, on the right, every game from every place
whose name has what was typed, as it is typed. Right goes over to the
games; Cross plays one, Triangle opens its details.

The games played lately are on a shelf of their own at the top ("Continue
playing"), with when and for how long; a game on several discs starts from
the disc last in the tray.

Triangle opens a game's details: its description, who made it and when (from
the game database, by the disc's serial number), how long it was played, and
five things to do:

  Play          starts it (from the disc chosen with Square, when it has several)
  Load state    starts it from a state saved earlier (each with its picture)
  Options       the emulator's settings for this game alone
  Cheats        its cheats and patches, to switch on before it starts
  More          favourite (a heart on its cover), hidden (out of the library
                until the filter shows hidden games), another cover, and
                whether it has a texture pack

Another cover: its box, its title screen or a moment of the game, fetched from
the libretro thumbnails collection by the game's file name.

A game's settings and cheats are kept by its disc's serial number. For a game
on the network that has not been played yet, that number is read from the
share the first time Options or Cheats is opened; the screen says so while
the share answers (a NAS whose disks sleep takes a few seconds) and can be
left with Circle meanwhile.

USB: off until "Scan USB Drives" is switched on in Settings, Library; it
takes effect at the next start and needs the ELF loader listening on port
9021 (the title leaves its sandbox with its own
helper, sandbox-elevator.elf beside eboot.bin). Games are read from a folder named psx, ps1 or
playstation at the top of the drive. The same folder at the top of the
console's M.2 storage (/mnt/ext1) or of /mnt/ext0 is read too; its games are
listed under Internal.

LibCrypt: a protected disc with no .sbi beside it gets one made from its
magic word (225 discs), so most of these games start from a plain .bin/.cue
or .chd. An .sbi beside the game is still used first.

Network: an SMB share (Windows sharing), an NFS export or an FTP server, or
several of them. Settings, Library, "Network Shares" adds, changes
and removes them from the console, finds the SMB servers on the network for
you, and uses a change at once. By hand, name each folder in network.cfg
with a "path" line, for example
  path = 192.168.1.10/Games/PSX
  path = nfs://192.168.1.10/volume1/games/psx
  path = ftp://192.168.1.10/games/psx
with the server by its IP address (a name is refused), and restart
PSSwanStation. The file is written at the first start with every line
explained; a line starting with # is switched off. SMB shares are asked with
the account of the "user", "password" and (if the server wants one)
"domain" lines, one account for every SMB share; "user = guest" with an
empty password is an open share. SMB is versions 2 and 3: a NAS that offers
SMB 1 only needs SMB 2 switched on. An SMB path may also be written
smb://server/share/folder or with backslashes. NFS: version 3
when the server offers it (the export is found from the path, the longest
that matches), else version 4. The title asks as user and group 0 unless
the path names others, which a NAS that checks users wants:
nfs://192.168.1.10/volume1/games/psx?uid=1026&gid=100 (add &version=4 to
skip version 3). The export has to let the console's address in; NFS sends
nothing hidden. NFS has run against a server on a PC, not yet from a
console. An FTP server on
another port is ftp://192.168.1.10:2121/games; one with an account of its
own is ftp://user:password@192.168.1.10/games (otherwise the "user" and
"password" lines are used, and guest with no password logs in to an FTP
server as anonymous). FTP is plain FTP, in passive mode: the password
crosses your network unhidden, as FTP sends it.

The folders are scanned at that start and again with Square; the list is
kept, so later starts show it without asking the server (it is made again
when network.cfg names other folders). If a server does not answer, the
library's bottom line says so; with no games found there is no Network tab.
A network game is read into memory before it starts ("Load network games into
memory"; switch it off to start at once and read while playing).

A server that sleeps: add its network card's hardware address to network.cfg,
  wake = 00:11:32:AA:BB:CC
and the wake-up packet (Wake-on-LAN) is sent when PSSwanStation starts,
whenever the share is scanned, and from Settings, Library, "Wake the
server". The server has to have Wake-on-LAN switched on in its own settings.

Your files on the share: a "files" line names a writable SMB or NFS folder
for the title's own files (an FTP server is only read):
  files = 192.168.1.10/Games/PSSwanStation
  files = nfs://192.168.1.10/volume1/psswanstation
Then, in Settings, Saving, Storage:
  "Sync Memory Cards"  each game's card is kept in the
        share's "memory cards" folder as well, and brought up to date both
        ways: several consoles in one home play on the same cards.
  "Sync Covers"        the covers are kept in the share's
        "covers" folder too, both ways: a cover put there from a PC, or
        downloaded or chosen on any console, reaches every console.
  "Sync Now"      does it at once.
It happens when PSSwanStation starts, when a game closes, and when asked;
games wait while it runs. A card changed on two consoles since they last met
keeps the newer one, and the other is kept beside it as
<name>.conflict-<date>-<time>, so nothing is lost. A card removed on one
console is removed on the others (the removed copy is kept in
data/sync/removed/).

The cards' backups (Memory Card Backups) are sent to the share as well, whenever the
cards are kept there: into "card backups/<this console's name>/", one folder
for each console, so that consoles never write over each other's. The share
follows the console (a backup it no longer keeps goes there too), and nothing
is brought back from it: to restore one on a new console, copy it from there
into data/saves/backups/<card>/. The console's name is in
data/console-name.txt, made at the first sync; change it there (letters,
digits, - and _) to tell your consoles apart.

Covers: a cover is looked for in covers/ by the game's file name. With
"Download Covers" on, missing ones are fetched from the libretro thumbnails
collection, which names them as the No-Intro and Redump sets name games; a
game it does not have is looked up in xlenore's psx-covers collection by the
disc's serial.


Settings
--------

Settings (first in the menu) opens on a board of ten areas: Console (disc,
BIOS, CPU, memory cards), Graphics (renderer, geometry, textures, colour),
Display (preset, frame, scaling, filters, adjustments, frame generation,
output), Audio, Controllers (ports, each controller, the pad, hotkeys, light
gun, USB), Library (sources, view, media), Saving (save states, rewind,
storage), Interface (theme, accessibility, the swan, startup), Network
(RetroAchievements, remote control, updates) and System (logging,
performance, input recording, about). Each tile has a light for each of its
settings, lit when it is not at its default. In an area L2 and R2 move
between its sections, L1 and R1 between areas; Square restores the default,
R3 pins a setting to the quick settings of the menu over a game, L3 undoes
the last change, Triangle searches every setting. SwanStation's options keep
SwanStation's own names and descriptions. Every setting is in the manual
(ps5/MANUAL.md at github.com/Press5elect/PSSwanStation, branch ps5-port).

Interface also has the interface's scale (up to 140%), High Contrast (white text
on black, stronger outlines) and Colour-blind safe colours (blue for good
and orange for bad in place of green and red).

A game's own settings are in its details (Options) and, while it runs, in
the menu: "Settings" changes them for every game, "Game Settings" for this
game only. A dot marks a value that is the game's own; Square gives it back
to the general value. A game can have its own of every setting of the
emulator and of the Display area but Display Mode and HDR Output: the scaling
filter and its sharpening, the picture preset, the picture tube, the signal,
the colours, film grain, what is beside the picture, frame pacing, black frame
insertion, frame generation, adaptive resolution and the game's own
widescreen. They are
kept with the game (data/game-options/<serial>.cfg) and in force whenever it
runs; other games keep the general ones. Display Mode and HDR are for every
game: the console reads them when PSSwanStation starts, before any game is
chosen.

Closing PSSwanStation: Circle in the library asks, and Cross answers yes; or
OPTIONS, "Close PSSwanStation".

More players: player 1 is whoever started PSSwanStation. A second person
presses the PS button on their controller and chooses a user; they are player
2, in port 2, within a couple of seconds, with no restart. For three or four,
switch the Multitap on (Settings, Controllers, Ports): "In port 1" puts all
four on it, which is what most four-player games expect; "In port 2" leaves
player 1 in port 1. Leave it off otherwise: some games for one or two do not
see a controller behind a multitap. Each player's controller type is set on
the same page, where the first line shows who is connected.

The swan: with Animations (Interface) on Full, PSSwanStation opens with its
head coming up in the bottom right corner and paddling along the bottom of
the screen to the middle, where it goes under and takes the lift: the box
comes up between its rails to the middle of the screen, its bell rings, its
doors open, and there is the swan in its box with the name under it. Then it
flies to its box in the library's corner, looks about while it sits there,
and flies at the screen when a game starts. Any button skips the start-up
animation. Reduced keeps the swan still (the start-up screen is the finished
picture, with the bell) and starts games at once; Off stops every movement
of the interface and skips the start-up screen.

"Menu Sound Volume" (Audio) are the small sounds of the menus: the cursor
moving, a choice, a step back, a letter typed.

"Startup Sound" (Audio) is what that animation sounds like - water, the
lift, the bell, wings - at the Volume set under Sound. The sounds are made by
the title when it starts; none is a recording.

The picture: a new install draws as the PlayStation did (the Original preset:
the Software renderer at the console's own resolution). Raise it with a preset
(Display, Preset) or with Internal Resolution Scale (Graphics, Renderer);
"Show Frame Rate" (Display, Output) tells whether a game holds its speed.

Above 1x, "Close Gaps Between Polygons" (Graphics, Geometry; off at first,
on in the Normal, Enhanced and Beautiful presets) covers the
hairline gaps where a game's polygons meet unevenly: the sparkles along their
edges that flicker as the camera moves. Each solid polygon is drawn a quarter
of a native pixel larger, so the outlines of 3D objects are that much fuller;
2D pictures and see-through polygons are left as they are. The Speedrun
preset switches it off.

Picture (Settings):
  Display Scaling       fit the screen, whole multiples, or stretch.
  Scaling Filter     smooth, square pixels, sharp bilinear, FSR 1, NIS, CAS
                     or MMPX (below); "Sharpening Strength" for FSR 1, NIS and CAS.
  Picture Preset     Original, Original on a TV (with a picture tube), Fast,
                     Normal, Enhanced, Beautiful or Speedrun, set for every
                     game at once; each setting can still be changed by
                     itself ("Differences From Original" lists and puts back
                     what is not as the PlayStation had it).
  CRT Shader       scanlines over the game's picture, soft or full, and the
                     tube's mask; or a whole tube, crt-guest-advanced, in five
                     kinds (below).
  Video Signal Simulation       as it is, dither smoothed, S-Video or composite (below).
  Brightness, Contrast, Colour, Gamma   from 50% to 150% (gamma 0.50 to
                     1.50).
  Film grain         off, light, medium or strong.
  Border Fill what fills the sides of a 4:3 picture: black, the
                     picture's own light, a gradient, a picture file from
                     borders/, or the picture carried on past its edges.
  Frame Pacing       by the display (the usual), the game's own speed, or the
                     game's own speed by the clock (for a display with a
                     variable refresh rate).
  Display Mode     60 Hz, 120 Hz, or 120 Hz with a variable refresh rate
                     left on; from the next start.
  HDR                off (as it always was), or the picture sent to an HDR
                     TV as HDR10, from the next start; needs the console's
                     own HDR on. With it: HDR Paper White (80 to 400 nits,
                     203 at first), HDR Peak Brightness (off, or 400 to 4000 nits,
                     1000 at first) and Calibrate HDR (two test
                     pictures that find both).
  Black Frame Insertion   at 120 Hz, a black refresh between a 60 fps game's
                     frames: clearer movement, a darker picture.
  Frame Generation   pictures made between the game's (below): the title's
                     own way, AMD FSR3's optical flow or MihawkGen
                     (Generation method), with its quality, between or ahead
                     of the game's pictures, how many, videos, run-ahead,
                     and a view of the movement it found.

Every one of these but Display Mode and HDR can be a game's own: set it in
the game's details (Game Settings) or, while it runs, under Game Settings, Display.
Adaptive resolution and "Use Widescreen Patches" are on the same page.

Display Mode is kept in the title's own sce_sys/param.json, which is where
the console reads it when the title starts. If the screen stays dark after it
was changed: start PSSwanStation holding L1 and R1, wait ten seconds, close it
and start it again. Holding the two puts the output back to 60 Hz for the
next start without anything having to be seen. An update puts the file back
too; the first start after it writes the setting again and the one after that
has it. HDR is kept in the same file the same way. 120 Hz and the variable
refresh rate ran on a console in build 20.

The scaling filters: Smooth blends neighbouring pixels; Square pixels shows
them as squares (uneven when the size is not a whole multiple); Sharp
bilinear grows each pixel to a square of the whole number of times it fits
and blends only the step between two, so pixels stay even and crisp at any
size. FSR 1 (AMD FidelityFX Super Resolution 1) and NIS (NVIDIA Image
Scaling, its scaler with NVIDIA's own filter tables) enlarge with filters
that follow edges, then sharpen; CAS (AMD Contrast Adaptive Sharpening)
sharpens fine detail without halos and enlarges smoothly (above twice the
size it sharpens the picture at its own size first, where the detail is).
FSR and NIS are made to enlarge at most twice each way: further, FSR
enlarges twice and the rest is smooth, and NIS starts from the picture made
half the screen's size with sharp bilinear. FSR and NIS are worth most with
a lower Internal Resolution Scale (Graphics): 3x or 4x with them looks
close to a higher scale and leaves the console more time for everything
else. MMPX is for pixel art at the PlayStation's own resolution: it doubles
each pixel the way an artist draws pixel art larger, then grows it with sharp
bilinear. A picture already as large as the screen is left alone, and one
larger than the screen (8x on a 1080p screen) is made smaller with each
pixel the average of all that was drawn under it, whichever filter is
chosen. This is FSR 1, the kind that works on one finished picture. FSR 2 and 3 rebuild a picture from several frames and need each
pixel's depth and movement, which an emulated PlayStation does not give.

The picture tube's CRT kinds are crt-guest-advanced, by guest(r), from the
libretro slang shaders (GPL-2.0-or-later): the beam's shape, the glow and
bloom of bright parts, the afterglow of the phosphors, the mask, the curved
glass and a real tube's colours, twelve passes. Home television: a curved
set with a shadow mask. Studio monitor: flat and sharp, with an aperture
grille. Arcade monitor: curved and bright, with a slot mask. Soft: gentle
lines, little mask. Guest's own: the shader as its author set it. On a 4K
screen the mask is drawn two pixels wide. A tube takes the place of the
scaling filter. The shaders are compiled when the title is built
(ps5/tools/make-chains.py) and run by a small runner of libretro's preset
format in the title (src/chain.cpp). They ask more of the graphics processor
than the rest; tested on a PC, not yet on a console.

Video Signal Simulation: what reached a television's input. Dither smoothed undoes the
fine checkered pattern the PlayStation mixes into its colours (it adds a 4 x
4 pattern before dropping them to five bits): each pixel is averaged with
those around it over the pattern's size, leaving out any too different, so
edges stay. It matters most at the original resolution, or with True Colour
off. S-Video blurs the colour a little against the brightness. Composite
carries the colour on the brightness at the colour carrier's frequency, as
most homes had it, and reads it back: softer, colour fringes on fine
detail, and the dither blended into even colour, as the games' artists saw
it on their televisions. These are my own shaders, run at the game's own
size before the picture is enlarged; they work with every scaling filter
and with the tube.
Frame Generation ("Off", "On") draws pictures of the title's
own between the game's, worked out from how the picture moved, so that
movement is smoother than the game makes it. The title counts the pictures
the game really draws, which is rarely as many as the PlayStation sends to
the screen: most games draw 30 a second, many 20 or fewer, a few 60. What
that gives:

  a game that draws 30   at 60 Hz one picture is made between each two
                         (60 shown); at 120 Hz three (120 shown)
  a game that draws 20   two are made between each two at 60 Hz, five at
                         120 Hz
  a game that draws 60   left alone at 60 Hz: every refresh has a picture of
                         the game's own. At 120 Hz one is made between each
                         two.
  a PAL game that draws  its pictures are spread evenly over the
  50, at 60 Hz           refreshes, without the stutter that 50 on 60 has
                         otherwise

A game counts when it draws into one part of the PlayStation's picture memory
while it shows another and then swaps them, as nearly all 3D games do. One
that draws straight into what is shown is counted by whether it drew anything
in a frame: a frame it drew nothing in shows the picture before again. Where
the pictures come unevenly (two refreshes, then three), the steps between
them follow the average of the last four gaps. Settings, Display, "Frame
generation" says what the running game is counted at, and the frame counter
(Display, "Show Frame Rate") shows the game's pictures and the screen's
side by side, as "30 -> 60".

How a picture is made: the two game pictures are compared at four sizes,
from small to large, to find how each part moved; where two things meet, each
place of the picture then tries its neighbours' movements, and standing still
(which is what writing over the picture does), and keeps the one under which
the two game pictures agree; and the made picture takes each place from the
nearer of the two game pictures only, moved. Where no movement makes the two
agree (something came into view, or the scene changed) the nearer game
picture is shown in that place as it is: a moment's stutter there and no
ghost.

Build 12 smeared, for two reasons, both gone. It took each of the game's
frames for a new picture, so that at 60 Hz a game was mostly shown in made
pictures, its own left out; and it mixed the two game pictures in every made
one, which shows the smallest error as a doubled, blurred edge. On my test
scene (a street scrolling behind a walking figure, a turning crate and
writing on top, where the true picture between is known) the made pictures
are now 26.4 dB from the true ones, where build 12's were 21.5 and the nearer
game picture shown twice is 15.9 (more is nearer the true picture).

What is still wrong in a made picture: a thin fringe where something moves
across a background that moves another way, a few pixels wide, on the side it
moves towards; stripes and other even patterns can break when they move by
about their own spacing; things entering at the picture's edge appear a
picture late. Lossless Scaling's guide says of its own frame generation that
it wants 40 pictures a second to go by at the least and 60 for good results,
and that ghosting falls with more: a PlayStation game's 30 or 20 are under
that, and no method makes them clean. At 20 the made pictures outnumber the
game's two to one and the errors show most.

Its settings:
  Generation quality   Performance decides the movement on a smaller picture
                       and skips the last refinement, for when the frame
                       rate drops with it on. Balanced is the usual.
                       Quality looks for movement on a finer picture,
                       decides it at the game's own size, and checks each
                       movement from both frames' side: where both say
                       otherwise it is not believed, and the game's own
                       picture is shown there. It asks most of the graphics
                       processor. On my test scene it measures about the
                       same as Balanced (25.5 dB against 25.8); it is meant
                       for what comes into view, which that scene has
                       little of.
  Made pictures        between the game's last two (the smoothest, a little
                       delay), or ahead of the latest along its movement
                       (shown the moment it comes, no delay; more mistakes
                       where movement changes). Ahead measures 21.4 dB on
                       the same scene; showing the game picture twice,
                       13.5.
  Generate up to       the screen's rate, or 60 a second at 120 Hz (half the
                       work).
  Videos               made pictures for the films between scenes too, or
                       none while the PlayStation's video decoder works.
  Take back the delay  one frame of run-ahead while frame generation is on:
                       the game answers the pad a frame sooner. About twice
                       the emulator's work. Not when run-ahead is set by
                       itself (Graphics), not in netplay.
  Show the movement    the movement found, as colours over the picture (its
                       way and length), grey where it is not believed.

With Frame Pacing "by the clock" the screen is not made to wait for the
game: every refresh shows where the game is at that moment, between its last
two pictures (or past the latest), at whatever rate the two have. That is
any-rate generation: best with a variable refresh rate.

The game answers the pad a refresh of the screen later with one picture made
between two, two refreshes later with two. Frame Generation is off while fast
forwarding and rewinding, and black frame insertion is off while it is on. At
a cut (the camera jumps, another scene) nothing is made between the two
pictures, which would be the old scene smeared into the new: nine parts of the
screen compare how their brightness is spread, and when most of them changed
it is a cut. After a state is loaded it starts again from the next picture. It
works on the game's own picture, before the look (scaling filter, tube,
signal), so all of those work with it. This is the title's own way (the usual
Generation method); AMD FSR3's optical flow and MihawkGen, Mihawk's small
trained network, are the other two. On 3D pictures with their true in-between
to compare with it comes as close as RIFE 4.6, a neural network made for this,
does (33.3 and 33.4 dB). Movement told by the emulator itself (from the
polygons drawn) and depth for what is in front are not done: a PlayStation
game sends its polygons anew each frame with nothing that says which is which,
so their movement would have to be guessed as well. An experiment: build 12's
ran on a console and smeared; build 15's works on my console.

Sound: "Menu Music" plays in the library and the menus: none (at first), the
title's own quiet piece, your music folder (every .ogg, .mp3 or .wav in
music/, shuffled), or the interface kit's songs.

Controls: "Button Mapping" changes which button is which and makes buttons fire
again and again while held (turbo). The controller types include the mouse,
the neGcon (the triggers are its I and II) and the GunCon (aimed with the sticks,
and by turning the pad; R2 or Cross shoots, L2 or Circle reloads). "Tilt
steering" leans the first pad like a steering wheel. "Player Indicators" gives
each pad's light bar its player's colour. A pad's charge is not shown: I know
of no call a title can make that gives it.

Interface, Mascot: "Screen Saver" (after 5 minutes at first) lets the swan take
the screen when nothing was pressed for a while in the menus (never while a
game is on the screen), to spare the display.


Cheats and patches
------------------

The cheats and patches are the DuckStation project's chtdb: cheat codes for
about 4500 games and patches (widescreen, 60 frames a second and others) for
about 140. A release of PSSwanStation does not carry the database, because
its entries belong to their authors and the project gives no licence to pass
them on: Settings, Network, "Update Cheat Database" gets
it once from the project's own releases (and again whenever you ask, as it
grows); it is kept in data/ and used from then on. A game's entries are in
its details (Triangle in the library) and in its menu while it runs, under
"Cheats and patches", found by the disc's serial number. Cross switches one
on or off; where a cheat has a value to choose (a character, a car), Left
and Right choose it. What is switched on is kept for that game. A widescreen
patch also sets the aspect ratio it needs while it is on.

A game the database has no codes for gets the libretro database's instead
(CC BY-SA 4.0, carried in assets/libretro-cheats.zip): about 1,700 of its
PlayStation cheat files, matched to discs by their Redump names, or by title
within the regions the file names. Each says where it came from, and that it
may not fit your version of the game. It is used only when chtdb and your
own file give a game nothing.

Cheats from GameHacking.org (from Crux2, Crux2 by Press5elect): "Download
cheats for this game", at the end of a game's cheats, asks GameHacking.org
for the codes of that disc, only when you choose it: the release with the
disc's serial (and its revision), or, when the site lists no serial for the
game, the one release of its exact title in the disc's region. The site's
RetroArch file is kept as it is, in cheats/<serial>.gamehacking.cht, and its
codes join the list; a code with a value to fill in is chosen with Left and
Right, one this emulator does not run is listed greyed. A game the site has
none for is not asked again for a week. "Update cheats for this game"
replaces the file only when the new download is whole (what is switched on
stays on; a file changed by hand is kept as .edited, .edited.2 ...); Settings, Network,
"Bring GameHacking.org's cheats up to date" does so for every game downloaded
before. "Delete GameHacking.org's cheats" removes them. When the site's
Cloudflare check stops the request, the line says so.

Your own codes: cheats/<serial>.cht in the same format, for example

  [Infinite Health]
  Type = Gameshark
  Activation = EndFrame
  800B7526 03E7



Save states
-----------

Ten slots for each game (menu, Save state and Load state), each shown with
the picture it was saved at, and, if "Save State On Exit" is on, one
more that is written when the game is closed; "Load Resume State On Start"
starts from it.

Rewind (Settings, Controllers; off at first): keeps the last while of
play so that OPTIONS and L2 go back through it. It is kept in memory only,
128 MB to 1 GB of it, and never written to the console's storage; it is gone
when the game closes. Fast forward (OPTIONS and R2) runs at 2x to 8x, or as
fast as the console manages.

Save State On Console Menu (Settings, Saving; off at first): while a game
runs, its resume state is saved whenever the console's own menu (the PS
button) opens over it, on a thread of its own and
without a pause. If the console then closes PSSwanStation (rest mode, or
closing it from that menu), the next start asks whether to continue the game
from there. It uses the same state as "Save State On Exit".

Screenshots and video are the console's own (the Create button). The menu's
screenshot while HDR is on is of the game's picture alone.


Speedrun timer
--------------

Menu, "Speedrun Timer" while a game runs: a timer at the top right of the
game, in game time (the emulator's frames, so loading and pauses in the menu
do not count) or real time. OPTIONS held with Cross splits (and starts), with
Square takes the last split back, with Triangle passes a split by, with Circle
stops and resets. Splits have
names and can split by themselves when a value in the game's memory becomes
a number (an address found with Find in memory, below), and the timer can
start by itself the same way. The best run and the best time of each split
are kept for the game (data/splits/<serial>.txt). A run in which fast
forward, rewind or a state load was used is marked as practice and is not
kept as a best.


Find in memory
--------------

Menu, "Memory Search" while a game runs: the classic cheat search. Search
for a value (a byte, two or four), or for one that went up, down, changed or
stayed the same since the last search, and narrow it down while you play.
What is left can be watched (shown at the top left of the game while it
runs), set, frozen at a value, or made a cheat in the game's own cheat file
(cheats/<serial>.cht, as a GameShark code, switched on). Watched addresses
are kept for the game in data/watch/<serial>.txt. Not with RetroAchievements'
hardcore mode.


Recordings and logs
-------------------

Settings, System. "Record Input" (with a game running) takes a state of
the game and keeps every player's buttons, frame by frame, until you stop it,
load a state, reset or close the game. "Play back a recording" starts the
game from that state and gives it the recorded presses again, so it runs the
same way: to show a run to someone, or to bring back the moment something
went wrong. Recordings are kept in data/recordings/<serial>/ (.psrec); they
play the same only with the same settings, cheats and build. Rewind waits
while one is made or played.

Settings, System, Logging decides how the logs are kept, from the next start:
written as they come (the usual), only when something goes wrong (kept in
memory, the start-up and the last 8 MB, written on a crash, a notice of a
problem, a game that stands still for 15 seconds or "Write Log Now"), or
off; in the title's folder or on a USB drive; and what they keep: the boot
log alone, the boot log and the emulator's log (the usual), or everything the
emulator says with a line every ten seconds about a game's speed (what
"Verbose logging" was: leave it for when something is wrong).


Memory cards
------------

Memory cards work as on the console and are kept one for each game, in
data/saves. Menu, "Memory cards" (with no game running) shows every card and
the saves on it, with their pictures: copy a save to another card, delete it,
put it out as a file (memcards/export, .mcs), and bring cards or saves in from
memcards/import: whole cards (.mcd .mcr .mc .gme .vmp and other raw images)
and single saves (.mcs .psx .psv and others). I have tested the raw card and
.mcs forms most; the rarer ones follow their descriptions.

When a game closes and its card changed, a copy of the card is kept (the last
ten of each; Settings, Console, "Memory Card Backups"), and the manager can
go back to one.


Texture packs
-------------

Replacement pictures for a game's 2D art, in the usual vram-write format
(files named vram-write-<number>.png), go in textures/<serial>/ and are used
when "Enable VRAM Write Texture Replacement" is on (Graphics, Textures). HD
texture packs of texture blocks, which replace a 3D game's textures, are used
with "HD Texture Packs (Texture Blocks)" (Graphics, Textures; off at first):
see the manual.
Packs made for newer DuckStation releases (texpage-...png pictures) are used
too, with the Vulkan renderer and HD Texture Packs on: a shape drawn from
within one rectangle a picture names shows that picture (see the manual).
With "Write Out Texture Blocks" on too, a hash finder writes to the boot log
which of a pack's names the game's textures match.

They can stay on a USB drive, in PSSwanStation/textures/<serial>/ at the top
of the drive (with "Scan USB Drives" on). A game's pack in the title's own
textures/ comes first, then the USB drives', then a folder named textures
inside a drive's games folder (psx/textures/<serial>/, where build 15 and
before looked). A game's details, under More, say where the one in use is.


Shader presets from USB
-----------------------

Settings, Display, "Import Shader Presets" brings in a libretro slang preset
(.slangp, as RetroArch uses) from PSSwanStation/shaders/ on a USB drive (or
shaders/ in the title's folder, a few folders deep), with the shader files it
names beside it as they come in the slang-shaders collection. It is compiled
on the console with glslang into data/shaders/<name>/ and is then one of the
CRT Shader's choices ("Preset: <name>"), for every game or one. The page can
remove one again. Not every preset compiles or runs fast enough at 4K; one
that does not says why.


RetroAchievements
-----------------

Settings, Network, RetroAchievements: switch it on and sign in with
your account from retroachievements.org (the password is typed once; only the
token the server gives back is kept, in data/). A game's achievements are then
in its menu, and earning one is shown as it happens. Hardcore mode earns more
and switches off loading states, cheats and rewind.

An unlock is shown as the console's own trophy notification, with the
achievement's badge and the trophy sound, and a mastered game as the platinum
trophy (Settings, Network, RetroAchievements, "Use System Trophy
Notifications"; on at first). Where the console's notifications cannot be
reached, the title's own notice is shown as before. Not yet tried on a
console.

It works on the console against retroachievements.org (since build 11).


Netplay
-------

Two consoles, one game, players 1 and 2: start the game, then Menu, Netplay.
One console hosts and shows its address; the other chooses "Join a game" and
types it (port 28800 on the host). Both need the same disc, the same BIOS and
this build; the host's emulator settings are used on both. Memory cards,
cheats, save states, fast forward and rewind are out while it lasts.

This is an experiment. It held 3300 frames in step between two PCs here; it
has not run between two consoles.


Remote Control
---------------------

Settings, Network, "Remote Control": switch it on and scan
the code on that page with a phone's camera, or type the address on a
computer on the same network (port 3311). The page in the browser starts and
closes games, resets, saves and loads states, runs the speedrun timer,
changes some settings, and lists your folders, so a disc or a cover can be
put in from the computer and a save taken out. The address carries a key
(kept in data/web.cfg); without it the panel does nothing, and "Make a new
key" shuts out every device that had the old one. It never gives out
network.cfg, your RetroAchievements token or the key itself.


Updates
-------

Menu, "Update" asks github.com/Press5elect/PSSwanStation's releases for a
newer build, shows what changed, fetches it, checks it, and replaces those of
the program's files that changed (eboot.bin, sce_sys, sce_module, assets,
licences, the texts).
Your games, saves, states, covers and settings are not touched. PSSwanStation
closes when it is done; start it again from the home screen. With "Check for
updates" (Network) the library's header says when a build is out;
nothing is fetched until you say so.

The first start after an update, however it came (the updater, or a folder
copied over FTP), opens "What's new": what was added, changed and fixed since
the build the console had, build by build, with a count of each at the top.
Up and Down or a stick scroll it, L1 and R1 a page, Cross closes it. Settings,
About, "What's new" shows every build's changes again. A first install shows
nothing. The release's notes on the Update page scroll the same way.

When this is already the newest build, Square on the Update page ("Install
again") fetches it again and puts it in place: a damaged title folder mended,
the settings and games left as they are.

An update keeps the build it replaced (in .previous in the title's folder),
unless that would leave the drive with less than 256 MB free; it makes way
when a download needs the room. While the build that update put in runs,
Triangle on the Update page ("Go back to build N") checks the kept files and
puts them back, and PSSwanStation closes. Square, where a newer build is
offered ("Skip this build"), stops offering that build (remembered in
data/update-skipped.txt); a newer one is offered again. Not yet tried on a
console.

On the console, builds 14 to 17 fetched and checked an update and then said
"The unpacked update is no longer there", and nothing was changed: they looked
at the files they had unpacked in a way the console does not answer. From
build 18 they are looked at as the rest of the title looks at its files. A
build before 18 is updated by copying the new folder over it (FTP).

Tested on a PC, against a stand-in for GitHub (also with that way of looking
at files refused, as the console refuses it) and against the real releases
page. Should an update go wrong half way, the next start puts the earlier
files back.


Keeping your files outside the title folder
-------------------------------------------

Settings, Saving, "Data Location": BIOS files, covers,
cheats, memory cards, states, textures, music, borders, layouts, mods, themes,
media, network.cfg and settings live in

  the title's folder      as before
  /data/psswanstation/    where replacing or deleting
                          /data/homebrew/PPSA99248 cannot take them along
  a USB drive             PSSwanStation/ at the top of the first drive found
  the network share       the "files" folder of network.cfg: the title works
                          on a copy in /data/psswanstation/ and brings the two
                          up to date both ways when it starts, when a game
                          closes, and when asked (as memory cards are, above)
  a folder of my choice   any folder on the console's storage, a USB drive,
                          /mnt/ext0 or the M.2 storage (/mnt/ext1), picked in
                          a folder browser that can make a PSSwanStation
                          folder there; named in files-folder.txt in the
                          title's folder

At the next start, what the place used until then holds and the new one does
not is copied over once (and left where it is; nothing is written over). The
console hides that folder from a title, so PSSwanStation has to leave its
sandbox each time it starts: that needs the ELF
loader on port 9021, as USB drives do. Without it, it says so and uses the
title's folder. Without the drive or the share, the title says so and uses
the title's folder. Not yet run on a console; the USB drive and the share
have run on a PC.


Safe start
----------

Hold L1 and R1 while PSSwanStation starts for "Safe start". The display
output goes back to 60 Hz and HDR off at once (for the next start), and the
page offers the rest: no leaving the sandbox (USB drives, the disc drive, USB
controllers and files outside off), the
interface's settings or the emulator's back to the usual. If a start does not
get as far as the library, the next one stays in the sandbox and at 60 Hz by
itself, for that one start, and says so.


When something goes wrong
-------------------------

/data/homebrew/PPSA99248/psswanstation-boot.log is written from the first
moment of every start (the two starts before it are kept as .1.log and
.2.log); a crash writes its report there. logs/psswanstation.log is the
emulator's own log. That is how Settings, System, Logging has them at first; with
"only when something goes wrong" they are written on a problem (a game that
gives no new frame for 15 seconds is one) or with "Write Log Now", and
they can be on a USB drive. Those two files say what happened. If the picture
ever stands still, the first one has a line saying when and for how long
("the screen stood still for ..."), after the lines that say what was being
done.

  The screen stays black after the icon is chosen: look at
  psswanstation-boot.log; if there is none, the title did not start at all
  (kstuff, the folder's place and name).

  A game stops or crashes at once: try CPU Execution Mode "Cached Interpreter"
  (Settings, Console, CPU) and, if it is set to Vulkan, GPU Renderer
  "Software" (Graphics). If one of the two helps, the log of the crash tells
  which part to fix.

  "CPU Recompiler Fast Memory Access" (Advanced) is off: its faster setting,
  LUT, is not proven on the console.

This is a work in progress: the build's number and date are in the top right
corner of the library and in Settings, System, About.
