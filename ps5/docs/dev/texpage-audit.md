# `texpage-` texture packs: source audit and plan (2026-12-21)

Phase 1 of the owner's request "DuckStation Texpage Texture Replacement Support". Nothing in the
code has been changed for it yet. Read: PSSwanStation's own sources only. Not read: any DuckStation
code or documentation (the owner's rule), save the one public description the owner allowed (below).

## What the request names, and what is here

The request lists `src/core/gpu_hw_texture_cache.{cpp,h}`. PSSwanStation has no such file: it is
SwanStation's 2021 core, which samples textures straight from video memory in the fragment shader
and has no texture cache of the kind those names belong to. What it has instead:

| File | What it is |
|---|---|
| `src/core/texture_replacements.{cpp,h}` | SwanStation's GPL loader: `vram-write-<32 hex>.png`, and PSSwanStation's `block-<4\|8\|15>-<16 hex>.png` |
| `src/core/gpu_hw_texture_blocks.{cpp,h}` | PSSwanStation's own texture blocks (2026, ours): CPU shadow of video memory, block hashing, atlas slots |
| `src/core/gpu_hw.cpp`, `gpu_hw_vulkan.cpp` | the batch path: `LookupTextureBlocks()` per primitive, `UploadTextureBlock()` into the atlas |
| `src/core/gpu_hw_shadergen.cpp` (+ `batch_texture_blocks.glslinc`) | the fragment shader that samples the atlas in place of video memory |
| `src/libretro/libretro_core_options.h` | `TextureReplacements_EnableVRAMWriteReplacements`, `_EnableTextureBlocks`, `_DumpTextureBlocks`, `_PreloadTextures` |
| `ps5/src/...` | the PS5 front end: settings board and per-game settings (`data/game-options/<serial>.cfg`), `textures/<serial>/` |

## The six questions

1. **Block replacement** (`block-*`, ours). A block is the GPU texture cache's unit (psx-spx):
   64x64 texels at 4 bits, 32x64 at 8 bits, 32x32 at 15 bits. Its hash is XXH3-64 over the block's
   halfwords row by row, then its palette's (16 or 256 entries). The hash is ours, made up for our
   own dumps, so packs for it are dumped by PSSwanStation itself.
2. **VRAM write replacement** (`vram-write-*`, SwanStation's). XXH3-128 over a CPU upload's
   halfwords (`GetVRAMWriteHash`). A match blits the picture into the upscaled video memory
   (`BlitVRAMReplacementTexture`), so it needs a resolution scale above 1x. It cannot follow a
   palette.
3. **Lifecycle and invalidation.** `TextureBlockState` keeps a CPU copy of video memory (uploads,
   fills, copies and read-backs go into it). It keeps an epoch per 32x32 tile and, per row, a bit for
   each 16-halfword segment the GPU drew into. A block whose tile epoch changed is hashed again; one
   in drawn rows (render-to-texture) is never replaced. A palette upload makes its row known again
   (`0bc89f4`). Save states and resets rebuild the state.
4. **P4, P8 and palettes.** `m_draw_mode.mode_reg.texture_mode` (0 = 4-bit, 1 = 8-bit, 2 = 15-bit),
   the page from `texture_page_x/y`, the palette (CLUT) position from the primitive's palette word,
   and the texture window. Blocks are keyed by mode, place and palette position.
5. **Vulkan upload.** One 4096x4096 RGBA8 atlas of 255 slots of 256x256 (`TEXTURE_BLOCK_ATLAS_SIZE`,
   `TEXTURE_BLOCK_SLOT_SIZE`), written with `UpdateFromBuffer` on the frame's own command buffer
   (no extra queue, device or submission). LRU slot reuse is guarded by a flush serial, so a slot
   is not overwritten while a batch still uses it. Pictures are resized to 256x256 on load.
6. **Where page-based replacement would go.** Beside `LookupTextureBlocks()`: per primitive, find a
   texpage entry whose rectangle holds the primitive's UV range, and give the shader the entry's
   resource and its rectangle in place of a block slot. The block system's shadow memory, epochs and
   drawn-row tracking can be shared. Two things don't fit as they stand:
   - the slots are 256x256, while this pack's pictures are much larger;
   - a block lookup only covers primitives within 2x2 blocks.
   So texpage needs its own resources (a texture per entry, or larger atlas pages) and its own
   descriptor binding.

## What blocks Phase 2

A `texpage-` name, as the pack's files give it:

    texpage-P8-038C3EB890AA0FDD-CDF0505B740473E4-128x256-0-128-256x128-P0-255.png
            |  |                |                |       |     |       |
            |  texture hash     palette hash     source  offset rect   palette range
            mode                (64-bit each)    size

The field meanings above come from the names' structure and the request. **How the two hashes are
computed is written nowhere that may be read:**
- not in the pack (pictures only, no readme or config);
- not on its maker's page ("made for DuckStation texture replacement");
- not in the GPL fork of before the licence change (which knows only `vram-write-`).

Without that definition no picture can be matched. The rest of the format (the source size, the
rectangle, the palette range) has no meaning without it either: what the "source" is (an upload? a
page?) and which bytes were hashed are the same question.

It can be learned from evidence, without DuckStation's code, from the pack and the game together.
Run the game; for each 4- or 8-bit page it draws, compute the hashes that the names' fields
suggest, and see whether they equal names in the pack. Candidates:
- XXH3-64 (the hash this lineage uses, as `vram-write-` shows) and XXH64, seed 0;
- over the CPU upload the texture came from, its rectangle, or the page's;
- the palette over the named range.

A candidate that gives the pack's names for many different pages is the definition. Then Phase 2
follows. If none does, the work stops and is recorded; no hash is assumed.

### What the format's public description adds (read 2026-12-21, with the owner's leave)

The owner supplied a saved copy of the public page that introduced this replacement scheme, and
allowed it to be read. Only its prose description of the file names and options was used; no code
was read or copied, and the copy was deleted. It says:
- The upload form is `texupload-P4-<texture hash>-<palette hash>-<W>x<H>-<X>-<Y>-<W>x<H>-P<a>-<b>`.
  The first size is the original CPU upload (VRAM write), the offset is into that upload, and the
  texture hash is of the upload's data (the indices).
- `texpage-` names come from a per-game "dump texture pages" mode: whole 256x256 texel pages instead
  of uploads. So in a `texpage-` name the source is the page (P4: 64x256 halfwords, P8: 128x256),
  which is what this pack's names show.
- The palette hash covers only the named range `P<a>-<b>`. A "reduce palette range" option derives
  that range from the smallest and largest index the texture uses.
- Direct (16-bit) textures have no palette fields. Replacements may be PNG, JPEG or WebP.
- A per-game `config.yaml` holds the options; aliases are described there but marked not implemented.

It does not name the hash function. The finder already tries the page as hashed bytes (W read as
halfwords) and palette ranges, with XXH3-64, XXH64 and both halves of XXH3-128, so it needs no
change; the console run still decides which, if any, matches.

## `texupload-` names (2026-12-23)

Issue 9's follow-up gave two such names with a console log that had both hashes of one of them.
The game's title screen, run on the PC with every upload's hash printed, settled the rest:
- **Texture hash: XXH3-64 of the whole upload**, as the CPU sent it (before the mask bit is set),
  not of the named rectangle: the font sheet's name (64x252, rectangle 252x108 at 0,0) has the hash
  of all 252 rows. For the 75x150 picture, rectangle and upload are the same texels.
- **Palette hash**: as in `texpage-` names (the font sheet's: entries 0-3).
- The upload can be long before the texture is first drawn from (the font 1700 frames before), and
  other parts of it can be written over in between (the cursor's sheet), so the hash cannot be
  taken from video memory when it is needed. `NoteTexupload` looks at each upload of a size the
  pack names, and keeps where its rectangles lie with a hash of their own texels; a shape is shown
  the picture while those texels are there. The places are kept in the pack's folder
  (`texupload-places.txt`) for a state loaded in a later run; without it, only an upload at a
  page's corner that is still whole is found again.
- Seen on the console (build33-test2): the title picture and the font. Not the cursor: its name is
  of the third kind, `texpage-STP4-`, in the pack's second part (then downloaded outside the
  repository, for its names and to test with; 10 of its 114 names are STP). Its texture hash is the
  one `NoteTexupload` had for that rectangle.

## STP names (2026-12-23)

`texpage-`/`texupload-` with `STP4`/`STP8`: a texture drawn semi-transparent when it was dumped;
the hashes are as for P4/P8. The picture's alpha is no coverage: full is an opaque texel, anything
less a semi-transparent one (dumped as 128; the packs have 110 and more), and 0,0,0,0 the
transparent texel. `ReadSTPPicture` (batch_texture_blocks.glslinc) judges each pixel by itself, so
that no edge between something and nothing is taken for semi-transparent. Of an STP and a plain
name of the same texels, a shape has the one of its own kind. STP names take no part in "by
palette". On the PC with the pack's pictures the title screen shows all three.

## What the console showed (2026-12-21)

Second console run (build32-test3, the issue's whole pack, 252 names: 2 of 4 bits, 250 of 8 bits;
the game's opening, a field and its menu). Every match is one way:
- **Palette hash: XXH3-64 of the named entries** `P<a>-<b>`, little-endian halfwords. Ten
  different palette hashes found: nine 8-bit (entries 0-255, as 256x1 uploads and as palettes
  drawn with), and one 4-bit over entries 0-14. That one is 30 bytes, where XXH3-128's low half
  differs from XXH3-64, and only XXH3-64 gave it.
- **Texture hash: XXH3-64 of the named rectangle** within the page (offset and size from the
  name), its rows of `ceil(W * bits / 16)` halfwords. Three different textures: a 4-bit 32x32 at
  0,224 and two 8-bit 50x49 at 0,56 and 0,152, on two pages. Not the page, not the upload.
- X counts texels. The third run (build32-test4) matched the same three textures only (X 0), but
  the pack's own names decide it: of the 41 names with X other than 0, all lie within the
  256-texel page with X as texels, 24 of them ending exactly at texel 256 (X 170 and 86 wide, X
  192 and 64 wide, ...); with X as halfwords 32 of them would run past the page. No name of the
  252 runs past the page as texels.

So most of the pack's names were simply not on screen in that run; the way is the same for all
that were. Phase 2 can start on this definition, X being settled by the next run.

## Done (2026-12-21)

Phases 2-4 as below, with these differences: no new setting (the pictures are shown while "HD
Texture Packs" is on, as the other packs are; it is off at first); the pictures go into the
texture blocks' atlas, in up to 4 x 4 slots, rather than a texture each; a primitive is
replaced only when all of its texture coordinates lie within one named rectangle (one that
reads across two keeps the console's texels). Tests: `ps5/tests/texpage-pictures`. The console
is next.

## What the reference emulator's texture cache does (read 2026-12-21)

The owner gave DuckStation's hardware texture cache source to read (its code is not copied
here; this is what it does, in our words):

- A sub-page name's texture hash is XXH3-64 of the rectangle's halfwords, from X * bits / 16 to
  (X + W) * bits / 16, both rounded down (we had the right edge rounded up: it differs only when
  the rectangle does not end on a halfword; no name in the issue's pack does). Now as it does.
- A palette range not starting at 0 also matches its older hash: as many entries from entry 0.
  Now as it does.
- It matches as strictly as we do: the whole named rectangle as video memory holds it. So the
  portraits whose neighbours differ from the pack maker's are not replaced there either; ours
  showing them by the texels a name matched before goes beyond it.
- It composes every matching name's picture onto the whole texture page (for that page and
  palette), and draws sample that: a shape reading part of a rectangle, or across two, shows the
  pictures' parts. Ours shows a picture only for a shape within one rectangle. Not done.
- Names `texpage-STP4-` / `STP8-` (semi-transparent) are drawn with their alpha inverted. Ours
  did not read them; it does since 2026-12-23 ("STP names" above).

## Plan, once the hashes are known

1. `texture_replacements.cpp`: parse `texpage-` names (all fields kept as given, recursive scan of
   `textures/<serial>/`), a separate index beside `vram-write-` and `block-`.
2. `gpu_hw_texture_pages.{cpp,h}` (new, ours): a lookup per primitive on the shared shadow memory.
   The source's hash is cached by epoch, so it is hashed again only when its tiles change. The
   palette hash is cached by row epoch.
3. Vulkan: a texture per loaded entry (any size, so different scales on one page work), created and
   uploaded on the frame's command buffer, kept for the run (LRU-limited by memory), with its own
   descriptor. Primitives with no entry use the existing path unchanged.
4. Shader: sample the entry's texture at the primitive's UV within the entry's rectangle. Outside
   it, or with no match, the original texels are used.
5. Setting "Enable DuckStation Texpage Replacements", default off, global and per game (the board).
6. Tests: a parser test of all 229 names; synthetic pages (P4, P8, two entries on one page, two
   scales, a partly covered page, a palette swap, a re-upload); a save-state load on the PC build.
   Then the console.
