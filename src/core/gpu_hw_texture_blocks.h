// PSSwanStation - HD texture packs by the texture cache's blocks: the
// renderer's state (gpu_hw_texture_blocks.cpp).
//
// SPDX-FileCopyrightText: 2026 Press5elect
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "gpu_hw.h"
#include <array>
#include <unordered_map>
#include <unordered_set>
#include <vector>

struct GPU_HW::TextureBlockState
{
  // Video memory is followed in tiles of 32 x 32 halfwords, and what the GPU
  // drew in segments of 16 halfwords of a row.
  static constexpr uint32_t TILE = 32, TILES_X = VRAM_WIDTH / TILE, TILES_Y = VRAM_HEIGHT / TILE;
  static constexpr uint32_t SEGMENT = 16, SEGMENTS_X = VRAM_WIDTH / SEGMENT;

  // Video memory as the CPU wrote it (uploads, fills, copies, read backs).
  std::vector<uint16_t> vram = std::vector<uint16_t>(VRAM_WIDTH * VRAM_HEIGHT, 0);
  // When each tile last changed (a counter).
  std::array<uint32_t, TILES_X * TILES_Y> tile_epoch{};
  // For each row, a bit a segment: the GPU drew into it since its contents
  // were last known here. By rows, not tiles: a palette is one row, and its
  // upload never covers a whole tile, so a tile once drawn into kept every
  // block using a palette there from its pack until the pack was reloaded.
  std::array<uint64_t, VRAM_HEIGHT> row_drawn{};
  uint32_t epoch = 1;
  bool logged_relearned = false; // a drawn row known again from a write less than a tile tall
  bool logged_replaced = false;  // the first block replaced

  // A block as the GPU reads it: its mode and place, and its palette's.
  struct Block
  {
    uint32_t epoch;   // when the hash was taken
    uint64_t hash;
    bool valid;       // the block was known (not drawn by the GPU)
    bool has_pack;    // the pack has a picture of it
  };
  std::unordered_map<uint64_t, Block> blocks;

  // The atlas: which picture each slot holds, when it was last used.
  struct Slot
  {
    uint64_t key = 0; // (bits << 56) ^ hash, 0 when empty
    uint64_t last_use = 0;
    uint32_t flush_serial = ~0u;
    uint16_t picture_width = 0, picture_height = 0; // a texpage- picture's, in its first slot
  };
  // A picture may take several slots (texpage- pictures, up to 4 x 4): each holds its key.
  std::array<Slot, TEXTURE_BLOCK_SLOTS> slots{};
  std::unordered_map<uint64_t, uint8_t> resident; // a picture's (first) slot
  std::unordered_map<uint64_t, bool> failed; // pictures that would not load
  uint64_t use_counter = 0;

  // texpage- pictures (gpu_hw_texture_pages.cpp): the pack's named rectangles by depth
  // ([0] 4 bits, [1] 8 bits), each with the names that use it; and hashes of the video
  // memory they name, kept until a tile under them changes.
  struct TexpageRect
  {
    uint32_t u, v, width, height; // texels of the page
    std::vector<uint32_t> names;   // indices into the pack's names
  };
  std::vector<TexpageRect> texpage_rects[2];
  // texupload- pictures: the names of each upload (by its size and hash), and where in video memory
  // the rectangles they name were uploaded, by depth and the 64 x 256 page they start in. A place
  // shows its picture while its texels are those of the upload.
  struct TexuploadPlace
  {
    uint32_t name;
    uint32_t x, y;      // the rectangle's corner: x in texels of its depth, y in rows of video memory
    uint64_t texels;    // hash of the halfwords it lies in, as uploaded
  };
  std::unordered_map<uint64_t, std::vector<uint32_t>> texupload_names;
  std::vector<uint32_t> texupload_sizes;  // (width << 16) | height
  std::array<std::vector<TexuploadPlace>, 32> texupload_places[2];
  uint32_t texupload_num_places = 0;
  uint32_t texupload_look = ~0u; // pages (a bit each) whose corner may hold an upload not seen here
  uint64_t texupload_looked = 0; // when a state was last loaded (Common::Timer::Value)
  uint32_t texpage_generation = 0;
  struct Hashed
  {
    uint32_t epoch; // when the hash was taken (0: never)
    uint64_t hash;
    bool valid; // not drawn by the GPU
  };
  std::unordered_map<uint64_t, Hashed> texpage_textures, texpage_palettes, texupload_textures;
  // The names whose pictures were shown (each said once in the log, the first 100), and a count
  // said when the game stops.
  std::unordered_set<uint32_t> texpage_shown;
  std::unordered_set<uint64_t> texpage_why_not; // (name << 8) | reason, said once
  std::unordered_set<uint64_t> texpage_unknown; // texels not in the pack, said once a rectangle and hash
  std::unordered_map<uint64_t, uint32_t> texpage_unknown_said; // lines said for each rectangle (at most 4)
  // The texels a shape read when a name matched it, as name: a shape reading the same texels
  // (and palette) shows the name's picture too, whatever lies around them in the named
  // rectangle. By a hash of depth, size and texels.
  struct TexpageLearned
  {
    uint32_t name;
    uint32_t du, dv; // where the texels read lie in the name's rectangle
    uint64_t palette_hash;
  };
  std::unordered_multimap<uint64_t, TexpageLearned> texpage_learned;
  std::unordered_set<uint64_t> texpage_learned_sizes; // (bits << 32) | (width << 16) | height
  std::unordered_map<uint64_t, Hashed> texpage_areas;  // hashes of the texels shapes read
  std::unordered_set<uint32_t> texpage_shown_learned;
  // The pack's names by depth, palette (hash and range) and rectangle size; and, once asked, the
  // name whose picture more than half of them (at least 2) have, -1 when none: such a picture is
  // that palette's in those rectangles, whatever texels lie there.
  struct TexpagePaletteGroup
  {
    std::vector<uint32_t> names;
    int picture = -1;
    uint32_t agree = 0;
    bool decided = false;
  };
  std::unordered_map<uint64_t, TexpagePaletteGroup> texpage_palette_groups;
  std::unordered_set<uint64_t> texpage_shown_by_palette;
  ~TextureBlockState();
};
