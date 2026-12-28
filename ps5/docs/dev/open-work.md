# Open work

What is unfinished, untested on the console, or decided. Update it in the same commit as the
change; when a test build confirms something, move it from the first list to the record below.

## Untested on the console (as of build 27)

Build 32 test 13 ran on the owner's console on 2026-12-22 for 19 minutes, four games, and closed
normally; he asked for the release with its log. By the log: the resolution changed in a running game
(9, 6) and drawn at, Vulkan taken up in a running game, a game with the software renderer, Downsampling
"Adaptive" chosen without a crash, a save state loaded, five texpage- pictures shown (one by its
palette). Not told by the log or reported one by one: how movies look and sound, Adaptive Resolution
Scale, Data Location's own folder, the button that closes the menu. Found in it, and in the logs of
builds before: with frame generation on, 330 to 360 ms in "interface" each time the game's picture
changes size ("frame generation (optical flow): pictures of ..."), with an underrun of the sound. The
same at 1920x1344 and 5760x4032, so not the memory: the ten shaders were compiled again for each size.

Build 33 test 3 ran on the owner's console on 2026-12-23 for 25 minutes and closed normally; he asked for the
release. By the log: two games read from an SMB share as a guest, both at 100 % speed (single windows of 96 to
99 % at texture pack pictures first shown: frames of 107 to 249 ms), Vulkan taken up in a running game, frame
generation (optical flow, 1.5 ms), fast forward at 4x, cheats of three games downloaded, thirteen pictures of
a pack shown (`texpage-`, `texupload-`, `texpage-STP4-`). So the driver, the SDK and libsmb2 as a guest are seen
to work. RADV's own shader cache still held nothing at that start ("no index, 0 of 256 folders"), the
title's file did. Not told by the log: whether films, sound and timing are as they should be. To do: pack
pictures read before they are needed (the preload holds 48 of 342), and libsmb2 after `e2ee5c9` (it changes
how guests sign in: `3ac94fa`, `e6a87a6`; left out of build 33, as what ran is what is released).

From build 34, checked on the PC only:

- The driver's waits (RADV `b13a4c0b3e6a`; `ps5/tests/driver-waits`): `radv_ps5_queue_poll` read the submitted
  sequence before the GPU's marker, so "completed" could go 2^32 ahead and stay there. The old function does
  so in the test at once, the new one not in 20 million polls beside a submitting thread. By the test's own
  clock a wait of 3 ms ends 0.1 ms after the GPU and not 0.5, one of 8 ms 0.27 and not 0.5; from 16 ms on it is as
  it was. On the console: no flicker or lost device, the "wait" and "present" times of the statistics
  against build 33's, no more slow frames.
- AGC called from a thread of its own ("RADV submit" in the boot log's `tuning: thread started`): the title ran
  on the driver's PC model in six sets of options with it and without, the same pictures, and 900000
  submissions with fences from two threads. OGBox's test build with it ran on a console. On the console: the
  "present" time against build 33's; if it is no better, it comes out again.
- Mesa main `06936322792`: with the console's GPU identity, six sets of options gave the same packets and
  register values as build 33's driver but for shader addresses.
- The helpers on firmware 14.20 to 14.42 (`ps5/tests/helpers`: build 33's start-up code fails there, the new
  one knows all 30 versions). On such a console: `sandbox: the elevator gave the console's root`, USB drives
  listed, an unlock's notification. On 12.x and 13.x: the same lines as before. The rebuilt helper of OGBox,
  with the same start-up code changes, answered on firmware 12.40.
- From 14.00 the console loads the title and its modules at random addresses (kstuff-ng up to 1.06 leaves it
  so). Read for it: nothing here asks for a fixed address; the recompiler's code is placed near the title
  wherever that is, and calls beyond 2 GiB go through a register (as every PC run does, with address
  randomisation). The boot log's `console: ... the title at ..., libc.prx at ...` tells it.
- libsmb2 stays at `e2ee5c9` (2026-12-22). Newer (`0419ccc`, 2026-12-27) changes what a missing password
  means: an empty one is tried, where the guest's first way to sign in (`smb.cpp`, "SMB 3, no password")
  needs an anonymous session, which is asked for with `SMB2_SEC_NONE` there. To be taken with that change
  and a guest's share tried on the console. Its fixes (leaks after replies with a warning, no SIGPIPE,
  AES-128 offered first, an ECHO outside the session) mend nothing reported here.
- Read in Cemu-PS5 and left out: 0036 (a render pass's dependency on itself: no pass here has one), 0037
  (geometry shaders: none here), 0038 (the recording worker submits: no
  measurement here asks for it), 0033-0035 (reads past buffers, for Cemu's games).

From build 33, checked on the PC only but for what is said above:

- The faults found by reading the whole code (CHANGELOG, "Fixed after reading the whole code"). To see on
  the console first: Data Location from one place to another, a cloud or share after a second device used
  it, a USB drive with a memory card plugged in late, a disc in the USB drive, ES-DE videos from a share,
  rest mode with NFS or FTP games.
- Main memory read and written in the recompiled code (`EmitLoadGuestMemoryInline`,
  `EmitStoreGuestMemoryInline`): the console has no fastmem (16 KiB pages), so each access called a function,
  about 50000 a frame in the game measured. 4000 frames from a state and from the start: 2.55 s before,
  2.0 after, the same memory, sound and pictures by their hashes. `ps5/tests/core-units` (cpu), regfuzz and
  160000 random programs against the cached interpreter show no difference. -O3 and ThinLTO for the core gave
  nothing beyond the noise and were left out. To see on the console: the "emulator" time in the statistics.
- A second reading of the new code and of the parts that keep saves, start games and draw: memory cards round
  states, rewind and run-ahead (`core-units`, card: five cases failed before), two USB drives (the drive without
  the folder first; the PC build has its own code for it, so only the console shows it), the way back to the
  title's folder (one start leaves the sandbox for it), seeks with an overclocked processor, the web panel's
  start. Suspected and not proven: a pad's rumble or light that could not be set is not set again, a picture's `mipmap` flag of imported presets (read, not used).
- The other platforms' and renderers' code is gone: the shaders as compiled are byte-identical.

From build 32, checked on the PC only but for what is said above:

- Frame generation's shaders kept in a pipeline cache of the title's (CHANGELOG): `ps5/tests/fg-resize/run.sh`
  (the same pictures with and without it, on lavapipe). RADV without a GPU, its disk cache off, compiles
  the optical flow's ten in 260 ms and takes them from the cache, or its file, in 2.5. To see on the
  console: "pictures of ... (N ms: ...)" in the boot log at a change of video mode. The same freeze at
  every start says that RADV's own disk cache gives nothing there, although the title counts on it
  (SWANSTATION_NO_PIPELINE_FILE): "vulkan: the driver's shader cache" in the boot log says what it holds.
- The software renderer's output (CHANGELOG; `gpu_sw.cpp`): `ps5/tests/display/run.sh`, now also with a
  movie across video memory's right edge and an odd number of columns cut off. The title takes 32-bit
  pictures from it; the libretro core still gives 16-bit ones, and there full green is full now too.
  What it draws needed no change: `ps5/tests/gpu/programs.sh` runs nine of ps1-tests' GPU programs from a
  disc, against the console's video memory. Software: no pixel differs. Vulkan at 1x: 2345 (triangle)
  and 214 (uv-interpolation) pixels, a step of 1 in 31, the cut off colour steps known below.
- The geometry engine (CHANGELOG): `ps5/tests/gte/run.sh LOG`, against ps1-tests' recording of a console
  (gte-fuzz: 1150 commands, every register), as the interpreter and as the recompiler call it: all as on
  the console. A program giving commands 00h and 1Ah crashed the recompiler before. Only 00h was
  recorded; the others that do not exist do nothing here, by PCSX-Redux. No game is known to use one.
- The DMA controller (CHANGELOG): `ps5/tests/dma/run.sh`, a program that drives it, with the interpreter
  and the recompiler, against psx-spx, a console's log of ps1-tests' otc-test, and PCSX-Redux's rules
  where the two speak of the same thing: 14 of 27 checks wrong before in each, none now. One real game
  gives the same video memory and pictures as before. To see on the console: movies, and sound during
  heavy scenes. Not decided: a list that ends with another address than FFFFFFh sets the error bit
  says psx-spx, ends as any other says PCSX-Redux; it does the latter, as before. Not done: chopping,
  the priorities, interrupts for each block, transfers to addresses outside memory.
- PGXP's arithmetic (CHANGELOG): `ps5/tests/pgxp/run.sh` compares it with the CPU's: 19 kinds of check
  wrong before, none now. In the one real game tried, nearly every corner (326226 of 328000) had its
  precise position before and after, in both modes, and the picture is the same: no game is known that
  looks better for it.
- Replaced code that went on running (CHANGELOG): `ps5/tests/codecache/run.sh`, ten checks in each of
  six CPU modes (interpreter, cached interpreter, recompiler, with the lookup table, and both with 8 MB):
  14 wrong before, none now; the old code read a freed block under AddressSanitizer. One real game's
  first 6000 frames give the same video memory as before. The freed block and the two pages concern
  every game that loads code over old code; the other cases have been seen in no game. After a change
  of a header, build the libretro core clean: its makefile left old objects that made the instruction
  cache's test fail.
- A display that is off, and movies' smoothed colours at the picture's edge (CHANGELOG):
  `ps5/tests/display/run.sh`, both renderers, 1x and 4x: 5 of 12 checks wrong before (8504 of the
  screen's pixels off by up to 78 levels), none now. The start of one real game, 6000 frames, has three
  blank stretches of 43, 171 and 294 frames and no blank frame on its own. To see on the console:
  black instead of a standing picture between scenes, and no flashes. An interlaced game with
  Disable Interlacing off is woven only; blending its fields, or only where they move, is not done.
- Hardware ports at odd sizes (CHANGELOG): `ps5/tests/bus/run.sh`, a program that writes and reads
  them, with the interpreter and the recompiler, against psx-spx: 11 of 16 checks wrong before in
  each, none now. No game is known to need them. Known: addresses with nothing behind them read as
  ones where the console raises an exception; the memory size port does not change what is mapped;
  loads with the cache isolated read memory, not the cache.
- Breaks in a game's sound (audio.cpp, CHANGELOG): `ps5/tests/sound-gaps/run.sh`. A 440 Hz tone
  paused, emptied, run dry, given in bursts: the sharpest corner in what comes out was 16000 to
  30000, now 60 (308 after a loaded state; 53 is the tone itself). 400 frames late in ten minutes:
  399 to 402 breaks before, 4 to 7 now. A game that is always slower than full speed still runs dry
  (more softly): only stretching its sound would close that, which is not done. To hear on the
  console: opening and closing the menu, loading a state, a heavy game with Audio Latency at 16 ms.
- The resampler (`ps5/src/resample.h`, CHANGELOG): `ps5/tests/resample/run.sh` measures tones through
  audio.cpp, and that the ring neither runs dry nor over for five minutes with each Audio Latency and
  the game 0.1 % off. At 0.4 % off, near the 0.5 % the ratio may be nudged by, the 32 and 16 ms
  settings run dry now and then, as they did before. What is left on a game's tones (-64 dB at 1 kHz)
  is that nudge. A second of sound costs about 1 ms on the PC (0.4 before). To hear on the console:
  music with cymbals, and that the shorter latencies do not crackle more than they did.
- The sound chip (CHANGELOG): `ps5/tests/spu/run.sh`, a program that plays on it and reads back its
  registers and memory, against numbers worked out from psx-spx and from the measurements noted in
  PCSX-Redux's source (GPL; SCPH-1000, 1001, 9002): 21 of 31 checks were wrong before, none now. There is no
  recording of a console here, so the test is as good as those two. Voices that are off follow
  their samples, in steps of a block; a game run costs the same time as before. Known: a voice whose
  sample ends while it plays noise is muted, as PCSX-Redux does and Mednafen does not; the reverb
  does not raise the sound interrupt (psx-spx: it does), and works out left and right at once
  instead of on alternate samples; four-point interpolation may be one step low (PCSX-Redux keeps a
  bit more). To hear on the console: any game's music and effects, streamed speech, and loads.
- Copies onto themselves, the mask bit in copies and uploads, flipped sprites, fills over the edge
  (CHANGELOG): `ps5/tests/gpu/console.sh`, against the console's video memory published with
  JaCzekanski's ps1-tests (MIT, a checkout of it is needed) and, on random runs, the Vulkan
  renderer against the software one: no pixel differs at 1x and 4x, with accurate blending, xBR
  (4x) and software readbacks too. Behaviour learned from a hardware renderer source the owner
  gave; the code is our own. Known: the 128-pixel pieces of a copy to the right are Mednafen's
  behaviour, no console picture of one wider than 16 pixels was at hand. Rectangles textured from
  where they draw are left out (the console's texture cache is not emulated). With MSAA colours
  still drift by a step at each copy (as before), with the PGXP depth buffer the mask test is not
  made (as before).
- The palette cache (CHANGELOG): the same test, mode 3 (ps1-tests' clut-cache, the console's picture)
  and random runs 50, 51 and 55. By the console, a palette read for 8-bit textures serves 4-bit
  ones too (Mednafen reads it again). GP1(01h) clears it by psx-spx (Mednafen does not; no console
  picture). Known: the cache is not in save states, a loaded state reads the palette anew (so do
  rewind and netplay's); texture packs look a picture up by the palette in video memory, not the
  cached one.
- Texture pages and palettes over video memory's right edge (CHANGELOG): random runs 82, 83 and 114 of
  the same test, 1537 pixels wrong in 82 before.
- Polygons' colours and texture coordinates (CHANGELOG; `batch_interpolation.glslinc`,
  `GPU_HW::SetTexcoordDrift`): uv-interpolation (mode 2) has no wrong texel at 1x (283 before) and
  133 and 81 wrong colours (3927 and 4018 before), a step of 1 in 31 each: the console's colour
  steps are cut off too, which would take 8 bytes more in every vertex. Random run 146 is textured
  polygons, 0 at 1x. Above 1x both differ by design (more pixels are drawn than the console has);
  there the mean colour error went from -0.02 to under 0.001.
- Texture filters at 1x (CHANGELOG): texture-flip (mode 1) with Bilinear and xBR has no wrong pixel in
  the unflipped parts (65415 and 48895 of 65536 before); one column is off with Bilinear and a
  sprite flipped left to right down to texel 0. JINC2 softens at any scale. Above 1x: byte for byte
  as before.
- `ps5/tests/gpu/blocks.sh` fails, as before these changes: textured cells hang over into the
  "lines" cell by a few rows of the picture. The test's cells need moving, not the renderer.

- Texture blocks on primitives reading more than 2 x 2 of them (issue 12, proposed by Anostraca;
  the code is our own, from the issue's description): `GPU_HW::LookupTextureBlocks` gives up to 16
  parts, the primitive is drawn once for each, and `batch_texture_blocks.glslinc` discards the
  pixels of the others. `ps5/tests/gpu/block_sizes.py` passes; the build before it fails for every
  primitive over 2 x 2 and at 1x for ten of 2 x 2 (the picture chosen by the floor of the
  coordinate, the texel by rounding), and all else in its scenes is the same to the bit. Not
  checked: the console, a real pack, what the extra drawing costs the graphics chip. A primitive
  is drawn again even where a part has no picture. With MSAA lavapipe lets a scissored upload
  write half of the samples of the row above it: the PC's driver, not looked for on the console.
- Positions that wrap, thin quads, MSAA at 1x, PGXP's depth in 480i (CHANGELOG, build 33). Behaviour learned from a hardware renderer source the owner
  gave; the code is our own. `ps5/tests/gpu/coordinates.py` and `depth_480i.py` fail with the code before and
  pass now. (1) A polygon left of -1024, or above it, is drawn 2048 further on, as the software renderer had it
  (`GPUPrimitiveWrap`); the hardware renderers left it out, and a known game's scenes rely on it. (2) A quad one
  pixel high shows the texture row of its upper corners; above 1x it ran on to the lower ones, which some games
  leave far away (`HandleThinQuadTextureCoordinates`). (3) At 1x the corners lie on pixels' centres, so with MSAA
  every shape covered half of its side pixels: now on the edges, as above 1x (Vulkan; slopes at 1x with MSAA differ
  from the console as they do above 1x). (4) With PGXP's depth buffer and 480 interlaced lines, a near object
  of an earlier picture hid what was behind it for good: the depth is cleared for each field. One game run on
  the PC (boot and resume, 1x and 3x, PGXP's depth) is the same to the bit. Not checked: the console, a game that
  needs any of the four. Seen in the same source and left: the depth of near-coplanar polygons moved by drawing
  order, the mask test with PGXP's depth buffer, a texture page read again only where a shape reads what was
  drawn (fewer copies), how many words the FIFO holds during a quad's first half (measured on a console there; here
  it would change every game's timing), PGXP through more of the CPU's packing tricks.

- Read in the same source's other files (2026-12-22) and compared with `src/core`. Fixed for build 33 against
  psx-spx's numbers, with tests (`tests/guest/timing.c`, `core-programs`): the CD's Pause, the root counters, the wait
  for a multiplication or division, a memory card's answer to a wrong checksum. Checked on a PC with one game (from its
  boot and from an old save state) and the recompiler on x64 only; the ARM back ends were compiled for syntax. Not on a
  console yet. As before: a sector sent with a wrong checksum is still written to the card (psx-spx does not say), and a
  second multiplication while one runs, or a write to hi or lo, does not wait (neither).
  - CD Stop is acknowledged with the reading bit still set, and the motor stops at once (that source, from its
    tests on a console; not in psx-spx).
  From that source alone, so to be proven another way first: speed changes of 0.55 s and 0.83 s (here 0.8 and 1.0)
  that overlap a seek instead of adding to it, a little chance in every seek's time (some games retry forever
  without), a sector missed during a transfer announced again, chopped DMA delayed, a multitap's reads of all four
  controllers, interlaced fields of alternating length.
  Not here at all: CloneCD images (.ccd/.img/.sub), Justifier, JogCon, Pop'n and train controllers, PGXP's depth
  evened out between objects of different scale.

- Green Edge Removal (the owner saw the lines with xBR and JINC2, 2026-12-22): a game's back layer
  is pure green under its front one, and a filter mixes the two. `batch_filter_key.glslinc` gives
  such a texel the colour of the nearest other one, for rectangles, by a bit of the vertex's
  `replacement`. Off by default, for no rule tells that green from a game's green text. Checked in
  the game on the PC with three filters (off: the same picture as before). Not checked: the console,
  polygons (not covered), a game that keys with another colour.
- The button that closes the menu kept from the game from that moment (issue 11):
  `ps5/tests/menu-release` now looks at every frame; build 31 gave the game Circle or Cross for
  the one frame after the menu closed. The report also names a save state loaded; that closes the
  menu the same way, and was not run on the PC.
- Data Location, "A folder of my choice" (issue 10, after OGBox's Data folder): any folder on the
  console's storage, a USB drive, `/mnt/ext0` or the M.2 storage (`/mnt/ext1`), from the folder
  browser, which can make a `PSSwanStation` folder for it. The folder is in the title folder's
  `files-folder.txt` and `frontend.cfg` keeps `files_at = 0`, so build 31 (which clamps an unknown
  place to 3, the network share) uses the title's folder. `ps5/tests/data-location`: the copy into
  the folder, a folder not there (the title's folder used, nothing made there), another place
  chosen, the refusals (in the title's folder, not a whole path; the unwritable case skipped as
  root), an old `frontend.cfg`. Not checked: the browser and the menu item themselves (no PC
  script drives them), and on the console whether the title, out of its sandbox, can write in
  `/mnt/ext0` and `/mnt/ext1` (the factory-reset survival the issue asks about is the console's).
  Known: going back to build 31, choosing the title's folder there, then forward again uses the
  folder again (`files-folder.txt` is still there, `files_at = 0` cannot tell the two apart).
  A user confirmed on 2026-12-22 (issue 10) that build 32 copies the files to an external storage and
  uses them there. The same report: games twice and the BIOS files in the library, and Data Folders in
  Library, Sources could not be opened. Both changed in build 33: `ps5/tests/data-location`, part 6
  (fails with build 32's scan), and the row opened, a folder chosen and used at the next start on the PC
  by hand. Not checked on the console.

Build 31's test builds were confirmed on the console by the owner on 2026-12-15: test 2 ("cheats
are working": GameHacking.org's cheats download and work), then the test build of the bug hunt's
fixes, numbered build32-test1 though build 31 was not yet out ("Test passed": a second hand change
kept as `.edited.2`, a failed save leaving the changed file in place, the week's "nothing" with its
reason, a game brought up to date from Settings loaded again). Released as build 31. Not reported
one by one: Update, "Bring GameHacking.org's cheats up to date", Delete. `make-libretro-cheats.py
--fetch-gamehacking` was run against the PC's stand-in site only, and `--gamehacking` with one
serial's two files on the PC only.

Build 28 test 3 was confirmed on the console by the owner on 2026-11-16 ("everything is working as it
supposed to") and released as build 28: the settings board, GPU on a separate core, folders of your
choice, the touch pad's halves, covers by serial, and the sandbox left with the title's own elevator
only. The finer points listed below for them were not reported one by one.

From build 27 test 1:

- The boot log's `smb: the connection's TCP buffers: … KiB`, and the network load speed with the
  large buffers.
- Network shares finding the owner's NAS (the scan needs non-blocking sockets; the page says so
  when they don't work).
- Logs kept in memory only, and logs on a USB drive.
- Save states on a USB drive.
- Settings surviving a close from the PS menu (they are written when that menu opens).

From build 27 test 2:

- The sandbox elevator's traded root references (boot log: `sandbox: the elevator gave the
  console's root, its references traded`); from build 28 the only way out of the sandbox (USB
  drives, the disc drive, USB controllers, the Sinden, files outside the title folder), and the
  updater replaces `sandbox-elevator.elf` (it did not before: an in-app update to build 27 kept the
  old helper).
- PS5_Mesa main 0f86253 (the pipeline-cache fix) under the title.
- HDR output: `display: HDR output on (0; ...)` or the reason it is not; the TV going into HDR
  only when HDR is on; Adjust HDR brightness; screenshots while it is on.
- The pad read through `scePadRead` with the tap latch (boot log: no `scePadRead refused`).
- Sound output's failed calls timed by the clock (boot log: `sceAudioOutOutput failed` only if
  it happens).
- The stick dead zone round the stick's middle, and Vibration strength (9d43cd0): how analog
  games feel at the usual 10%; a game's vibration at 50%.
- Safe start's "Stay in the sandbox" switching USB controllers off too (6ebe6f5, after test 2:
  not in its ZIP).
- Waiting for a network share at a game's start (boot log: `does not answer: the game waits for
  it, asking each second` … `answered after N s`), and the shares woken at start (`share: … woken:
  N KiB of …`). Checked on the PC over FTP only: SMB and NFS go through the same paths (`stat`,
  `probe`, `status`) but no server of either kind was there. A 5 s probe of a server that is off,
  not seen.
- Closing while the files are being brought up to date (from test 3): the bar, then
  the boot log's `close: waiting for the files' sync first` … `files: Stopped as PSSwanStation
  closed: …` … `close: the files' sync stopped N s after the close was asked; closing`, and the
  next start's sync bringing the rest. Checked on the PC against an SMB share (impacket's server)
  only; not with NFS or a cloud storage.
- Logs kept in memory keeping the session's first 512 KiB and its last 8 MiB, and the watchdog
  writing them after 15 s without a frame in a game (from test 3; boot log:
  `watchdog: no frame for 15 s while a game runs`, then `[log: the lines kept in memory,
  written: …]`). Not known yet: whether the console's menu over a game, or the title in the
  background, stops the title's frames (the watchdog does not count that time), and whether the
  clock runs on while the console suspends the title (a second of the watchdog's that took more
  than five starts its count again).

From build 27 test 3, released in build 27 as an experiment; the owner has not tried it with
the gun, and waits for users' reports (an issue with the boot log's `sinden:` lines):

- The Sinden Lightgun read by the console itself (its setting, or `data/sinden.txt`; the boot
  log's `sinden:` lines, [`sinden-lightgun.md`](sinden-lightgun.md), "The console side"): whether
  libSceUsbd loads and lists the gun, whether ugen's nodes are there, the gun's descriptors, the
  serial port's answers, the buttons' reports, and whether the camera streams either way (its
  rate, or the counts that say where it stops). Checked on the PC against a simulated gun only.
  Then the aim: `sinden: aim:` lines (the screen found, the quality, the border's level, the
  tracker's time), the GunCon following the gun in a game, and its buttons. The tracker was
  measured on drawn frames only (sinden-lightgun.md, "The tracker").

After build 27 (not in a test build yet):

- "GPU On Separate Core", on by default (`tuning.cpp`): boot log `tuning: the title's threads, but
  the GPU's, on processors 0x1fc3 (0)`, `tuning: the graphics driver's recording thread on
  processors 0xc (0)`, and with the software renderer `the software renderer's thread on processors
  0x30 (0)`; a result other than 0 is a refusal. To compare with "Log Performance Measurements":
  the same scene with it on and off (`test: window` lines). Threaded recording itself was never
  reported on from the console either: this turns it on for everyone, so it is the first thing to
  check, with both renderers.
- The settings board (`ui_board.cpp`), the menu over a game laid out anew, the details page's save
  states and Game Settings tab. Checked on the PC only (`tests/settings-board`, the screenshot run,
  scripted walks through the board, search, undo and pins). On the console: the board's size at
  4K and at 140% interface scale, L3 and R3 on the DualSense (not pressed by anything before), the
  live window over a running game in Graphics and Display, the quick settings changed from the menu
  over a game, and whether building every row each frame (about 250, as the old page built its 40)
  costs a frame anywhere (the boot log's slow-frame lines).
- Folders of your choice (`folders.cpp`, `ui_folders.cpp`): on the PC a chosen save-state folder was
  written to, the emulator was given the chosen card and BIOS folders (`folders: memory cards in
  ...`), and an added game folder was scanned. On the console: the browser's `/data` and USB drives,
  a game folder on a USB drive under the USB tab, and the BIOS read from a chosen folder.
- The touch pad's halves by the finger that touched last (`touch_click.h`): the boot log's `pad: 1:
  touch pad click N:` lines, with a thumb resting on one half and a click on the other.

After build 29, MDEC deblocking (`src/core/mdec_deblock.cpp`; off by default; not in a test build yet):

- Checked on the PC only, with a drawn test picture coded for the MDEC (`ps5/tests/mdec-deblock`), never
  with a game's movie. Off is the same video memory as before (checked per run); the MDEC's own output
  to RAM is unchanged with it on (the golden `tests/run_tests.sh mdec`, run with `FE_MDEC_DEBLOCK=true`).
  Software and Vulkan give the same video memory. Medium, scales 4 to 16, old routines: grid left
  58-78% (15-bit) and 23-46% (24-bit); PSNR +0.02 to +0.10 dB (15-bit), +0.05 to +0.36 dB (24-bit).
  New routines, 15-bit: -0.06 dB at scale 8. High softens hard edges by up to 0.5 dB at scale 12.
- Cost measured on a 2.3 GHz Xeon: about 1.3 ms a 320x240 picture filtered, 0.13 us to turn down an
  upload that is not a movie; not measured on the console.
- How it finds a movie: every colour macroblock the MDEC puts out (15-bit or 24-bit) is remembered by a
  64-bit hash of its bytes; a GP0 A0 copy is filtered only when every 16x16 tile from its corner is one
  of them. Not filtered: a game that changes the picture between decode and copy, copies it in shapes
  other than whole macroblocks from the corner, or uses 4-bit/8-bit (mono) output. The edge to the
  previous column is filtered on the new column's side only (the old one is already in video memory),
  found among the last 64 pictures filtered; a game copying columns right to left gets that edge
  against the previous frame's column.
- On the console: a movie with it on and off at the three strengths, the frame rate in movies, and that
  menus and in-game pictures look the same.

After build 29 (merged 2026-12-09, not in a test build of ours yet):

- Pull request 7 (Anostraca): a renderer switched to twice no longer destroys the shader cache in
  use (the crash closing a game whose own settings take the hardware renderer above 1x while the
  global one is Software). Reproduced on the PC before the merge (fault address 0x20) and gone
  after; the contributor's console run of SLUS-00748 closed without a crash. Its second and third
  parts (a second context reset ignored; no shader cache, a warning instead of a crash) were never
  reached in a run: guards only.
- Pull request 8 (Anostraca): texture blocks whose palette shares a 32 x 32 tile with drawn video
  memory are replaced after a plain start (drawing followed by rows in pieces of 16 halfwords).
  The GPU and block tests unchanged; the contributor's console run replaced them at 59.9 fps. On
  the console: start and room-change times with a pack not measured.

After build 28 (not in a test build yet):

- The M.2 storage (`/mnt/ext1`) and `/mnt/ext0` as drives (after Crux2 v1.0.23): compiled, the PC tests
  pass; the PC cannot have those paths. On the console: the boot log's `storage: /mnt holds ...` and
  `storage: M.2 storage /mnt/ext1: there, read`; a `psx` folder at its top listed under Internal; the folder
  browser offering it; a BIOS or cover folder chosen there used. And a folder chosen outside the title's folder
  with every USB setting off: `sandbox: folders.cfg names a folder outside the title's folder`, then the
  elevator's line.
- libsmb2 `e2ee5c9`, libnfs `b66a925` (build 33): libsmb2 asks for random numbers for the sign-in and the
  encryption, which are `ps5_arc4random_buf`, the source the title's TLS uses. On the console: an SMB share with
  an account opened and played from, a guest share, an NFS share.
- RADV `3b4757e8c1e9` (build 33: Mesa main of 2026-12-22, PS5_Mesa main's two later commits): ran on the
  console in build 33 test 3. On the PC, with the console's GPU identity over a DRM shim that draws nothing, six
  option sets ran on the old and the new driver with assertions and ACO's validators on: no failure, the same
  packets and register values but for shader addresses, `GE_CNTL` and `COMPUTE_RESOURCE_LIMITS`' CU_GROUP_COUNT
  (both main's own changes). On the console: games start and play as on build 32, no GPU fault in the log, frame
  times no worse, the boot log's `wsi/videoout: opened in ... ms`. `radv_image_meta_path` in the environment
  chooses main's compute copies for a comparison.
  Crux2 turns `RADV_PS5_STREAM_ZERO` and `RADV_PS5_TOP_DOWN` on by default
  (its `StreamZero`, `GraphicsMemoryFromTop`); the title sets neither until a measurement here shows a gain.
- LibCrypt games without an .sbi (`libcrypt_sbi.cpp`): checked on the PC with a test disc carrying a
  protected serial (it starts, 16 sectors made); every made .sbi matches redump.org's sectors. Not
  run with a real protected game: whether the game passes its check (boot log `libcrypt: ...`).
- PSX.EXE-only discs' serials: checked with test discs only.
- Frame generation's still guard (build 30, `fg_blend.frag`, after OGBox 8134eb1): checked on lavapipe
  (`ps5/tests/fg-still`). On the console: a still or slow dithered scene with Frame Generation on (the PS
  method), before and after; a moving scene as before. The FSR 3 method is not changed.
- RetroAchievements' unlocks as the console's trophy notifications (build 30, from Crux2's
  `ps5_notify.cpp` and its relay): checked on the PC (`ps5/tests/notify`: the JSON, the relay filled in, a
  stand-in loader receiving two, the plain fallback); the relay is built and its room checked by `build.sh`.
  Not run on a console. On the console: the boot log's `notify: rich notifications through libSceNotification`
  or `... through the payload loader (notify-relay.elf)`, the notification with the badge and the trophy
  sound at an unlock, the platinum one at a mastery, and the title's own notice with the setting off.
- The build kept by an update, Go back to build N, and Skip this build (build 30, `update.cpp`, after OGBox
  4bd791d, 7f8268c, 4564298): checked on the PC (`ps5/tests/update`), not run on a console. On the console,
  after an update from build 30 to a later one: the boot log's `update: build 30 is kept in .previous (N
  files, N KiB)`; on the Update page Triangle "Go back to build 30"; after it, `update: the kept copy of build
  30 is sound`, `update: going back to build 30 (N files, N to take away)`, `update: build 30 is back`, and
  the title starting as build 30. Also how long the digests take on the console's storage (the install
  hashes the old files on the interface's thread, just before it closes), and Skip: `update: build N is
  skipped`, the header without "Build N is out" at the next start. The download's refusal while an
  install's journal is there was already in place (build 29, after Crux2 3e10c2a: the undo is tried first).

Build 33, after the comparison with console recordings (it ran on a console; none of it was tried there by itself):
- Films: `MDEC::UseOldRoutines` gives the old arithmetic only with a pack that has VRAM-write pictures. To see: a
  film's colours, and a pack with replaced backgrounds still finding them. The exact arithmetic was fitted to a public
  console frame; the 39 pixels left are rounding ties not understood.
- Grey MDEC output asks for DMA when 32 words are there or the command has ended.
- Drive: the most parameters a command takes (`GetMaximumParameters`), CD audio at double speed (every second sample).
- Left alone, for no evidence decides it: a new command during a seek dropping the seek's own answer, the time between
  two data interrupts after a late acknowledge, spin-up times, the MDEC's data-in request while idle.
- A state loaded in hardcore, and a memory card put in again after a load, are checked by unit tests only.
- Cheats start when the first bytes of the game's program that are not zero are in memory (`System::HasGameStarted`),
  at the latest after 3600 frames. To see: cheats that were on at a cold start still work in games whose program
  unpacks itself or starts a second one.
- Pads, multitap and card answers: `ps5/tests/core-units/pads.cpp`, byte for byte after psx-spx. Not known: what a
  multitap sends to an empty place after 00h was sent there (a plain poll is assumed).
- Cheat types A8 to AB and others that no description is known of stay "not supported".
- Vulkan: `ps5/tests/gpu/copies.c` draws into a texture page and copies what was just drawn, at once. With the
  validation layer's synchronization checks (`VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT`), 96
  draws or copies too soon before, none after; without the layer the PC shows no fault (its device is the processor).
  With Accurate Blending the video memory is the software renderer's to the word; without it, 6432 of 524288 words
  are a step of 1 in 31 off, as before.
- A lost device (`display::lost`) is tested with `SWANSTATION_LOSE_AT=<frame>` on the PC. Whether the console's driver
  reports one at all is not known. No resume state is written then.
- One download holds every other request (`http_ps5.cpp`, one lock for the console's client): an unlock or a cover
  waits until an update or a theme is there. Unlocks are kept meanwhile. A second connection beside it needs a test
  on the console, so it is left.
- Left alone: the time each drawing command takes (wants a console measurement of this renderer's games), a store that
  waits for the geometry engine, the idle loop that waits for the picture's end, breakpoints by COP0, the upper halves of
  I_MASK and timer 0's target, EXPANSION3.

## Known limits, by how the emulator is built

- **A share that stalls during play**: the panel ("Waiting for the network share (N s)",
  `drawGameOverlay`) shows only while the read that waits is the read-ahead's. The core runs on
  the interface's thread, and a sector the read-ahead doesn't have yet blocks it in
  `CDROM::WaitForReadToComplete` (`src/core/cdrom.cpp`): no frame, no panel, until the share
  answers. With "Preload Network Images To RAM" (the default) a game reads nothing from the
  share while it plays, except streamed games and a multi-disc game's later discs. A way out:
  let the emulated drive wait for a slow network read as `CDROM::WaitForSlowMedia` does for USB
  drives; it changes the emulation's timing, so it needs a test build of its own. With the logs
  kept in memory, the watchdog (`diag.cpp`) writes the log after 15 s of it.
- **Netplay carries buttons and sticks only**: `netplay::Input` has no triggers' pressure, aim
  or mouse movement, and `takeFrameInput` sets `connected` to 0 in a session, so a neGcon's
  analogue I, II and L, a GunCon (or Sinden Lightgun) and the Mouse give the game nothing
  there. Carrying them means a new message layout (both consoles on the new build) and a test
  of two consoles; found in the build 30 bug hunt, not changed without that test.

## To do

- **Texture packs made for newer DuckStation releases (`texpage-`), issue 9: shown (on the console in the menus; battles on the PC only)** (2026-12-21).
  At first not taken up (looked into at the owner's word): The pack the issue names (a GameBanana mod) was downloaded into a folder outside the repository and listed, then
  deleted: its Russian part and part 1 (part 2 not downloaded). They hold only pictures (230 in
  part 1, 1 in the Russian part), with no readme, configuration or alias list. They are named
  `texpage-P4|P8-<16 hex>-<16 hex>-<W>x<H>-<x>-<y>-<W>x<H>-P<a>-<b>.png`, not `texupload-` as the
  issue says. The mod's page says only that it is made for DuckStation's texture replacement. The
  two 16-hex fields are hashes of the game's texture data and palette. Neither the pack nor its
  maker says how they are made, so matching them would need DuckStation's code, which the owner's
  rule forbids. A web search's summary named DuckStation's own wiki (a LavaForge mirror) as the
  only description; it was not opened or used. Then, at the owner's word, the GPL fork of before
  the licence change (NiQ1/duckstation-gpl, GPL-3.0, last commit 2024-09-29) was cloned and
  searched for the names only: its replacements know `vram-write-<hash>.png` alone (which the title
  reads already), not `texpage-`/`texupload-`, which came later. Nothing else in it was read, and
  the clone was deleted. The title's own packs (`block-*`, `vram-write-*`) stay as they are.
  Then the owner asked for texpage support (Phase 1, the audit: `texpage-audit.md`) and chose a
  hash finder on the PS5 to learn the hashes from the game and the pack together:
  `src/core/gpu_hw_texpage_finder.cpp` (replaces nothing; on with HD Texture Packs and texpage-
  names in the game's folder; writes "Texpage hash finder" lines to the boot log).
  `ps5/tests/texpage-finder` checks its machinery on a test disc (an upload, a page, a named
  rectangle and two palette ranges, each made one known way, and a decoy). First console run
  (build32-test3, 24 of the pack's 8-bit names, the game's opening and its menu): the finder ran,
  no texture or palette hash matched any of the four ways; the run cannot say whether the named
  textures were on screen. So the finder now also captures the pages and palettes it looks at
  (with "Write Out Texture Blocks"), for other ways to be tried away from the console, and lists
  the names and counts in the log. Second run (whole pack, 252 names): palettes and textures
  matched, all one way: XXH3-64 of the named palette entries, and XXH3-64 of the named rectangle
  in the page (texpage-audit.md, "What the console showed"). X counts texels (the pack's
  41 names with X other than 0 all fit the 256-texel page that way, 24 ending at its edge; as
  halfwords 32 would not). Then the pictures: `src/core/gpu_hw_texture_pages.cpp`. A primitive
  drawn with a 4- or 8-bit texture, no texture window, its texture coordinates within one named
  rectangle whose texels and palette entries (neither drawn by the GPU) give a name's hashes,
  shows the name's picture, from the texture blocks' atlas (up to 4 x 4 slots; larger pictures
  made smaller); the fragment shader maps the rectangle onto it (bit 28 of the replacement word).
  Blocks are looked for after, as before; the atlas's slots are given out by one allocator for
  both. The finder is on only with "Write Out Texture Blocks" now. `ps5/tests/texpage-pictures`
  checks it on the test disc (shown and the right way round, with a 1030-pixel picture; not with
  the setting off, another palette, a rectangle read beyond, a broken picture; why not, in the
  log; a polygon to the rectangle's far edges shown). Not done: shapes
  reading across two named rectangles (kept as the game's), 15-bit (direct) pictures, a
  pack's config.yaml (`texupload-` names: done 2026-12-23, texpage-audit.md). First console run (build32-test5, the issue's game and whole pack,
the menu): "Texpage picture shown" for the 4-bit 32x32 name (page 960,256, palette 256,480); the
menu portraits' texels and palette matched too (finder lines), but the log said only the first
picture. Now each picture shown is said (the first 100) and a count when the game stops. Not
yet seen: what the pictures look like on the screen (the owner's eyes), any battle or field
picture. Three stalls of 1.4-3.6 s came after changing the texture filter (to JINC2, JINC2
BinAlpha, xBR); the textured shaders' SPIR-V changed in this build, so their pipelines were made
anew at first use; not yet checked whether a second run stalls.
The owner's report on test5: the menu portraits did not look as on the PC, and in a battle not
everything was replaced. From its log: no battle palette hashed to any of the pack's 129 palette
hashes; the portraits' texels and palette matched in the finder, but why they were not shown the
log could not say. And the finder had run with "Write Out Texture Blocks" off (126k uploads
hashed) — a bug: it started with the names alone; the test that should have caught it ran 300
frames, before the test disc draws. Fixed: the finder starts only with Write Out on, and the
test runs 920 frames and checks the page was drawn. Now a name whose texels a shape reads but
that is not shown says why, once a name and reason ("Texpage picture not shown": another palette
(its hash), texels read beyond the rectangle (which), a texture window, texels or palette drawn by
the GPU). A polygon's far coordinates count as within the rectangle (a polygon does not read the
texels at its far edges; a sprite's last texels are given as such): a 64 x 64 polygon from 0,0 to
64,64 is shown the 64 x 64 rectangle's picture (test disc, `--texpage-polygon`; with the old rule
it was not). Not yet known whether that is why the portraits were not shown: the next console log
says. Capture files carry the generation (`g<N>-page-...`), so turning the option off and on in a
game no longer overwrites them; a battle's pages and palettes can be captured that way and
checked against the pack's names off the console.
The owner's report on test6 (the menu, Write Out off): some portraits replaced, some not. Its
log: 3 pictures shown (the 4-bit name, and two 50 x 49 portraits with palette F8729E5E..., at
0,56 of page 960,256 and 0,0 of page 832,256); the "not shown" lines were all a neighbouring
portrait's shape overlapping a rectangle (said for nothing: no longer). The pack (GameBanana
mod 722009, part 1, looked at off the repository) shows why: the portrait names are 50 x 49 for
48 x 48 portraits, so a name's texture hash takes in a row and two columns of the next portrait
in video memory; each character has up to 8 names at the same rectangle, all with the same
picture (one per neighbour its maker saw), and the last slot (0,152, nothing changing below it)
exactly 1. A party order the maker did not have matches no name. Now the texels a shape read
when a name matched it are kept, for the game's run, as that name's: a shape reading the same
texels with the same palette anywhere shows the picture too ("Texpage picture shown by the
texels it matched before"); tested on a third test disc (`--texpage-copy`: the texels uploaded
again lower in the page, other texels below them; not shown without it). That still needs one
exact match a character; a character whose every neighbour differs from the maker's is not
shown. And a shape within a named rectangle, with a palette names there have, but texels none
gives, says so ("Texpage texture not in the pack"). Not done (the owner's call): keeping the
learned texels across runs; showing a rectangle's picture by palette alone when all its names
there share one picture.
test7 (the menu, Write Out off): the same 3 pictures as test6, and no other texpage line at all:
no shape within a named rectangle had texels no name gives with a palette a name there has, and
none was shown by texels matched before. So the portraits not shown are drawn with palettes the
pack does not name there, or not within its rectangles; which, the log could not say. Now a
shape within a named rectangle (or off it by at most 2 texels a side) whose texels no name gives
says so whatever its palette, with the shape's texels, the palette's place and hash and whether a
name there has it (at most 4 lines a rectangle).
test8 (menu and other screens, Write Out on, with the finder's capture): 10 pictures shown (5 of
them larger pictures of other screens, two more portraits). The capture, hashed off the console
against all 252 names, proves why the rest are not: on the full portrait page (832,256) the
rectangles 0,96 and 48,96 take in row 144, empty in this save and a character in the pack
maker's; on the party page (960,256) one slot held a portrait whose 48 x 48 texels are nowhere
else in the capture (no name gives it). The reference emulator matches the same way. The "not
in the pack" lines had run out (200) on shapes inside the pack's large rectangles: no longer
said for a shape under a quarter of the rectangle.
The owner chose the palette fallback: when neither the exact match nor the texels matched
before apply, a shape within a named rectangle with a palette a name there has shows the
picture more than half (at least 2) of the pack's names of that palette, depth and rectangle
size share (the files compared byte for byte, once a group). In the issue's pack each
character's palette has one picture across both portrait pages (10 to 18 names), save two names
that carry another character's picture (outvoted). Tested on the test disc (two names one
picture: shown; one name, or two pictures: not). Not yet seen on the console; reading a group's
files (about 7 MB for a character there) may show as a hitch the first time.
test9: the fallback did not apply. Its log: on the full portrait page the character of palette
D30D... was in the 0,0 slot, where the pack names only three other palettes ("0 of the pack's
3 names there have its palette"); the fallback asked for a name with the palette at that very
rectangle. Now the shape's palette and the rectangle's size find the group, wherever the pack
named it (the palette has 17 names of 50 x 49 there, one picture). Tested on the test disc (the
palette named only in another rectangle of the size: shown).

Then the owner gave the game itself, for the PC build (llvmpipe, OpenBIOS; not the console).
Found there and fixed:
- With any filter but Nearest a picture was read at whole texels (the filters call the texel
  function at texel centres), so its detail was lost: JINC2 is the Beautiful preset's. Now
  `SamplePicture` (batch_texture_blocks.glslinc) reads it at the pixel, before the filter, which
  works on the console's texels only.
- A picture drawn smaller than it is was read at one point a pixel (speckled at 1x to 4x): now
  averaged over the pixel's footprint, up to 4 x 4 linear taps. The clamp to the shape's limits
  (PGXP, or a filter) stopped at the start of the last texel: its far edge is read now.
- A scale changed in the game was never drawn at: `UpdateSettings` (libretro_host_interface.cpp)
  marks the change done after SET_SYSTEM_AV_INFO, as RetroArch makes the context anew then; ours
  only keeps the numbers. Now, when the renderer was not made anew, the common check changes it in
  place (GPU_HW_Vulkan::UpdateSettings, there already). Adaptive Resolution depended on it.
Seen on the PC with the issue's pack, 6x and 3x: the portraits of all nine characters in the menu,
the equipment screen, the full portrait page, the list of saves and the battle results, by name, and by
the palette fallback with a party the pack's maker did not have (11 of 11 names). Of the 99 names
that are no portraits, 94 match (texture and palette) a battle arena's data on the disc, 31 arenas in
all; ten of these put in the place of the first battle's: 25 of 25 pictures shown. The first
battle's own arena is not in the pack (none of its palettes), so it stays as it is.
The host build's `SWANSTATION_RESUME` starts a game from its resume state. For long PC runs with
llvmpipe set `swanstation_GPU_ShaderPrecompile = "Disabled"`: the background compile of every
pipeline takes all of the memory there (about 230 MB a second), which is llvmpipe's, not a leak.

Bug hunt after it (2026-12-21, PC only), with a host build under AddressSanitizer and
UndefinedBehaviorSanitizer (`-fsanitize=address,undefined -fno-sanitize=alignment,vptr`; run with
`ASAN_OPTIONS=detect_leaks=0:handle_segv=0:allow_user_segv_handler=1`, as the recompiler uses
SIGSEGV) and with VK_LAYER_KHRONOS_validation:
- Downsampling Adaptive crashed (lavapipe): `adaptive_downsample_mip` and `_blur` declared binding
  0, the layout and its descriptor set have binding 1. Fixed; what it did on the console is not known.
- `UpdateCoreOptionsDisplay` gave the frontend option names in strings already destroyed. Fixed.
- Video memory after a scale change in the game is, bit for bit, what it was before (ten sets of
  options: MSAA, PGXP depth, accurate blending, both downsamplings, software read backs, to 1x).
- To see on the console: how long Adaptive Resolution's step stands still, now that it takes
  effect (the pipelines are made again for each new scale).

Bug hunt of 2026-12-22 (PC only; two readers, one of the front end, one of `src/core` and
`src/common`; what they found was read again and made to happen before it was changed). The
changelog lists what was fixed; `files-sync`, `disc-images` and `core-programs` fail on the code
before it and pass now. Beside them:
- A folder chosen for the cards outside the data folder is known by a mark
  (`.psswanstation-folder`, `netfiles.cpp` `folderMark`): a drive taken out leaves the same path,
  empty and made anew. A state file from before it starts such a folder again, once: nothing is
  removed, and a card that differs on both sides is kept twice.
- `cd_image_pbp.cpp` never set `m_current_block`, so each sector unpacked its block again.
- To see on the console: a sync with the cards on a USB drive, taken out and put back.
- Not made to happen, only read: a failed write of the settings, a cover or a game's cheats, a
  card file on storage that cannot be read, and the bounds of cheats cut short.
- Not looked through: the renderers' code (the hunts before did), netplay, achievements, the
  Sinden and disc drive code, video and frame generation.
- ASan with the recompiler and `tests/run_tests.sh` ends in the recompiler's own SIGSEGV, before
  these changes too: `FE_CPU=Interpreter` there.

## Ideas not taken up yet

Offered to the owner and not asked for, or found in OGBox and not ported:

- Loading screens skipped (the idea of goosestation-builder's "skip engine", from its README only;
  2026-12-18): per game (by serial), a start and an end condition on the game's memory, written as
  rcheevos conditions, and a frame cap; between them the game runs at full speed with no picture
  and no sound, every frame still emulated, so loads end sooner and nothing is faked. Its rules are
  learned by a "trainer" while playing (the player marks loading and play). Not looked into: how
  much time it saves on the PS5, which already runs fast forward. Would be ours from the idea: the
  title has rcheevos (its condition reader) and fast forward; none of its code, rules or format
  copied without a licence that allows it.

- GPU timing of the presenter's passes in the boot log (OGBox 2ae7417, 20600bb).
- Dual Analog joystick mode; core pinning; Mesa's single-file/database shader cache (needs timing
  on the console).
- From OGBox, not ported yet:
  - Debanding (8723618): its thresholds are for the Xbox's 16- and 32-bit colour (2 and 5 levels
    of 255); the PlayStation's 5-bit channels step by about 8 levels, so the values need finding
    again on test gradients, and the pass belongs in `look_signal.frag` (the picture at its own
    size, before scaling).
  - Lanczos-2 down-sampling for pictures larger than the screen (96e7ec4; `look_down.frag` is an
    even average now), as a choice.
  - A dead zone set for each stick and the triggers (88d9998): the one setting is round now (build
    27), for both sticks.
  - The rumble strength's test buzz (05f29b3): the strength is there (build 27), without it.

To do (the owner, 2026-11-30), the Sinden Lightgun after issue #1: the tester, who cannot send a
boot log, saw the console announce a keyboard and then "disconnected" (most likely the gun's
keyboard and mouse taken from the system by `sinden_ps5.cpp`, as designed) and took it for a
failure; whether the aim works is not known. From Sinden's wiki page for DuckStation (2025-04-28):
on a PC its own software tracks the border and moves the mouse; the trigger is the left mouse
button, the pump the right one, and DuckStation's setup has Front Left and Front Right send the keys
a and b (player 2: c and d) and binds the pump to "Fire Offscreen".
- Done in build 30, checked on the PC only (`ps5/tests/sinden-aim`), not yet on a console: the
  status page (Settings, Controllers, Lightgun, "Sinden Lightgun status"; with the camera's view,
  the buttons as an input test and a calibration), the manual's and the setting's text on the
  keyboard and "disconnected" notices, the pump as a shot off the screen, the keys a/c and b/d as
  the GunCon's A and B. On the console: the status page with a real gun (does the camera's view
  look right, is the border found from the player's distance, is the border's level under 230),
  then the calibration and a GunCon game's own calibration screen.
- Found by the PC test and fixed (build 30): a held off-screen shot reached the game for one
  frame only (the core set the trigger from its own released state, then the reload pressed it
  only when the reload changed); now the trigger is held while the reload is.
- The Konami Justifier (about half the lightgun games on that page need it; SwanStation's core
  has only the GunCon and the mouse): written from the hardware's documentation, not DuckStation's
  code. The largest of these.

## Decisions on record

- **Nothing taken from hpsx64 (sourceforge.net/projects/hpsx64)** (2026-12-18, the owner asked):
  a PlayStation emulator of its own (GPL-3.0, Windows, x64), but in its newest source (v0510) the
  GPU, MDEC, SPU, CD-ROM, timer, DMA, SIO and bus files explain their behaviour by DuckStation's,
  some quoting DuckStation's source. Taking those parts would be deriving from DuckStation's code
  (the owner's rule): only the lines naming DuckStation were looked at, to find that out, and the
  downloaded copy was deleted. Its project pages describe no feature to take as an idea.
- **Nothing taken from goosestation-builder (codeberg.org/hueponik)** (2026-12-18, the owner asked
  what could be used, then to read it): it fetches a pinned DuckStation tarball, patches it
  (`goosify.sh`) and builds a libretro core whose licence it gives as CC-BY-NC-ND-4.0 (no
  derivatives, no redistribution). Read: its README, SKIP_TRAINER.md, Makefile, Dockerfiles,
  dependency scripts, its two RetroArch patches and its Switch shader-compiler scripts. Not read:
  `goosify.sh` and `UPSTREAM_COMMIT` (DuckStation's code: the owner's rule). Its own files are
  build scripts for Linux, Windows, macOS, Android and the Switch around RetroArch, nothing a PS5
  title built with our SDK uses, and their licence is GPL-2.0 with no "or later" stated, which
  could not be copied into a GPL-3.0 title anyway. One idea is listed under "Ideas not taken up
  yet" (its skip engine), to be made our own way if wanted.
- **GameHacking.org's codes are not in a release's libretro-cheats.zip** (2026-12-14, waiting for
  the owner): `make-libretro-cheats.py --gamehacking` can add them, but the site gives no licence to
  pass its codes on, as chtdb's are not carried; `build.sh` does not pass it. A player downloads a
  game's codes on the console instead.
- **The title's own HTTPS client, not libcurl, for GameHacking.org** (2026-12-14): Crux2 uses curl
  with OpenSSL, which it builds for the console; PSSwanStation has neither, and its mbedTLS
  client (cloud saves, RetroAchievements, the update check) does what Crux2's download needs:
  redirects, cookies, timeouts, a size limit.

- **PS5SX2 is named only where its code is** (the owner's decision, 2026-12-13): the USB pad
  decoder copied from it (`ps5/third_party/ps5sx2-usbpad`, swordpdf, GPL-3.0-or-later) and
  `usbpad_ps5.cpp`, which follows its `ProsperoUsbPad.cpp`, keep their credit, here and in
  `licenses/README.txt` and the release's sources; elsewhere (the notifications, downloads, notes
  on USB devices) it is not named.
- **Settings are one board of ten areas, nothing behind an "advanced" page** (the owner's choice of
  the redesign, 2026-11-16). Every row is still made by its builder; `ui_board_table.inc` places it
  and, for the title's own, names it in SwanStation's manner (Title Case, "(Restart)", Enabled and
  Disabled). **SwanStation's options keep SwanStation's names and descriptions word for word**; what
  the title adds goes in a note beside them (`Option::note`), never into the description. A new
  setting gets a line in the table (the PC test fails without one) and, when its default changes, a
  new `def` there.

- **HDR's param.json attribute (0x20000000) is declared only while HDR is on**, from the next
  start, so the TV is not put into HDR for anyone who leaves it off (OGBox declares it always).
  `attribute3` is the display mode's (0x80040 for 120 Hz), unrelated to HDR.
- **Only the title's own sandbox elevator leaves the sandbox** (build 28, on the owner's word, as
  Crux2 and OGBox do): no resident Lapy service is asked and `lapy.elf` is not shipped. An older
  resident Lapy (JB Daemon v1.2, libhijacker's `jailbreak()`) writes the root without counting it,
  the crash build 27 fixed in the elevator, and the title could not tell which answered.
- **The sandbox elevator's protocol stays version 1**: Lapy's helper spoke it. Its "applied the old
  way" status is 12, because the title's own timeout is 11 (never sent).
- **The old "destroyed buffer waits" Mesa patch is not carried**: PS5_Mesa main's fix (f5610fe)
  covers it.
- **No pipeline cache file of the emulator's** (`SWANSTATION_NO_PIPELINE_FILE`): RADV's shader
  cache is the only one, sparing the console's storage. Not until it holds something, though: on the
  console it never did (an owner's log, 2026-12-22: no index after months of use), for Mesa's
  `__normal_user()` wants the real and effective ids the same, and leaving the sandbox leaves the
  groups apart. `platform::earlyInit` sets the group back (Crux2's finding and fix) and logs the ids.
  To see on the console: "vulkan: ids:", then at the second start folders used above 0.
- **No session links in commits**: from build 27 on, the commits carry only the Co-Authored-By
  trailer (the unpushed build 27 commits were rewritten on the owner's word).
- **A close waits for the file the sync is copying; Circle does not cut it short** (OGBox lets
  Circle leave only its cache drives' last bytes, which the game copies again). On an SMB share a
  file is replaced by removing the old one and renaming the new one into place, and a folder's
  lists (the share's `.psswanstation-sync`, `data/sync/<name>.state`) are written when it stops:
  leaving in between could leave the share without the file, which another console then takes
  for a removal. A share that stops answering in the middle of a file is waited for until the
  request times out (`RequestSeconds`, 60 s); not tried.

## Waiting for the owner

- The pushed history of `ps5-port` (69 commits up to build 26) still carries `Claude-Session:`
  trailers. Removing them means rewriting published commits and a force-push: only on his word.
- mbedTLS is on 3.6.8 (the 3.6 LTS line); 4.x exists and has not been tried.
