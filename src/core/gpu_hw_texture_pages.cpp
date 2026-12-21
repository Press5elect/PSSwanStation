// PSSwanStation - texture packs of texpage-*.png pictures.
//
// Such a pack names each picture
//   texpage-P<4|8>-<texture hash>-<palette hash>-<W>x<H>-<X>-<Y>-<W>x<H>-P<first>-<last>.png
// where the second size and the offset before it are a rectangle of a
// texture page, in texels (X and Y from the page's corner). As the texpage
// hash finder learned on the console (ps5/docs/dev/texpage-audit.md):
//   texture hash   XXH3-64 of the rectangle's halfwords in video memory, row
//                  by row, ceil(W * bits / 16) halfwords a row from halfword
//                  X * bits / 16 of the page
//   palette hash   XXH3-64 of the palette's entries first to last
// both little-endian, as the CPU wrote them.
//
// A primitive drawn with a 4- or 8-bit texture, no texture window, and
// texture coordinates all within one named rectangle of its page (for a
// polygon, its far edges counted as within: a polygon does not read the
// texels at its far coordinates), whose
// texels and palette (neither drawn by the GPU) give a name's two hashes,
// shows that name's picture: its texels sample the picture where they lie in
// the rectangle. Every other primitive is drawn as before (texture blocks
// next, then the console's texels). A name whose texels a shape reads but
// that is not shown for it says why in the log, once a name and reason
// ("Texpage picture not shown": another palette, texels beyond the rectangle,
// a texture window, or texels or palette drawn by the GPU).
//
// The picture goes into the texture blocks' atlas (gpu_hw_texture_blocks.cpp),
// in as many 256 x 256 slots as it needs (at most 4 x 4: a picture larger than
// 1024 is made smaller, keeping its shape; its sides are made multiples of
// 4). Its vertices tell the fragment shader (batch_texture_blocks.glslinc):
//
//   replacement        bit 31     a picture
//                      bit 28     a texpage- picture (not blocks)
//                      bits 0-7   its first slot (row * 16 + column)
//                      bits 12-19 its width / 4 - 1
//                      bits 20-27 its height / 4 - 1
//   replacement_slots  bits 0-7   the rectangle's X, bits 8-15 its Y,
//                      bits 16-23 its width - 1, bits 24-31 its height - 1
//
// SPDX-FileCopyrightText: 2026 Press5elect
// SPDX-License-Identifier: GPL-3.0-or-later

#include "common/log.h"
#include "gpu_hw_texture_blocks.h"
#include "stb_image_resize.h"
#include "texture_replacements.h"
#include "xxhash.h"
#include <algorithm>
#include <cinttypes>
#include <cstring>
Log_SetChannel(GPU_HW);

namespace {
constexpr uint32_t MAX_PICTURE = 1024; // 4 x 4 slots

// Whether the GPU drew into any of these rows' halfwords [x, x + width).
// (State: GPU_HW::TextureBlockState, which is the renderer's own.)
template<typename State>
bool Drawn(const State& s, uint32_t x, uint32_t y, uint32_t width, uint32_t height)
{
  uint64_t touched = 0;
  for (uint32_t sx = x / State::SEGMENT; sx <= (x + width - 1) / State::SEGMENT; sx++)
    touched |= uint64_t(1) << (sx % State::SEGMENTS_X);
  for (uint32_t row = y; row < y + height; row++)
    if (s.row_drawn[row % VRAM_HEIGHT] & touched)
      return true;
  return false;
}

// The newest change of the tiles under these rows' halfwords [x, x + width).
template<typename State>
uint32_t Latest(const State& s, uint32_t x, uint32_t y, uint32_t width, uint32_t height)
{
  uint32_t latest = 0;
  for (uint32_t ty = y / State::TILE; ty <= (y + height - 1) / State::TILE; ty++)
    for (uint32_t tx = x / State::TILE; tx <= (x + width - 1) / State::TILE; tx++)
      latest = std::max(latest, s.tile_epoch[(ty % State::TILES_Y) * State::TILES_X + tx % State::TILES_X]);
  return latest;
}

// XXH3-64 of a rectangle of the copy of video memory, its columns wrapping at
// the right edge as the GPU's do.
uint64_t HashRect(const std::vector<uint16_t>& vram, uint32_t x, uint32_t y, uint32_t width, uint32_t height)
{
  std::vector<uint16_t> data(static_cast<size_t>(width) * height);
  for (uint32_t row = 0; row < height; row++)
    for (uint32_t col = 0; col < width; col++)
      data[static_cast<size_t>(row) * width + col] = vram[(y + row) * VRAM_WIDTH + (x + col) % VRAM_WIDTH];
  return XXH3_64bits(data.data(), data.size() * sizeof(uint16_t));
}
} // namespace

bool GPU_HW::LookupTexpage(uint32_t min_u, uint32_t max_u, uint32_t min_v, uint32_t max_v, bool polygon,
                           bool texture_window, uint32_t* replacement, uint32_t* replacement_slots)
{
  const uint32_t mode = static_cast<uint32_t>(m_draw_mode.mode_reg.texture_mode.GetValue()) & 3u;
  if (mode > 1 || max_u < min_u || max_v < min_v || max_u > 255 || max_v > 255)
    return false;
  TextureBlockState& s = *m_texture_blocks;
  const auto& names = g_texture_replacements.GetTexpageNames();

  // The pack's rectangles, once a pack.
  const uint32_t generation = g_texture_replacements.GetGeneration();
  if (s.texpage_generation != generation)
  {
    s.texpage_generation = generation;
    s.texpage_textures.clear();
    s.texpage_palettes.clear();
    for (auto& rects : s.texpage_rects)
      rects.clear();
    for (uint32_t i = 0; i < names.size(); i++)
    {
      const TextureReplacements::TexpageName& n = names[i];
      if (n.offset_x + n.rect_width > 256 || n.offset_y + n.rect_height > 256)
        continue; // not within a page
      auto& rects = s.texpage_rects[n.bits == 8 ? 1 : 0];
      auto it = std::find_if(rects.begin(), rects.end(), [&n](const TextureBlockState::TexpageRect& r) {
        return r.u == n.offset_x && r.v == n.offset_y && r.width == n.rect_width && r.height == n.rect_height;
      });
      if (it == rects.end())
        it = rects.insert(rects.end(), {n.offset_x, n.offset_y, n.rect_width, n.rect_height, {}});
      it->names.push_back(i);
    }
  }

  const uint32_t bits = mode == 0 ? 4 : 8;
  const uint32_t page_x = m_draw_mode.texture_page_x, page_y = m_draw_mode.texture_page_y;
  const uint32_t clut_x = m_draw_mode.texture_palette_x, clut_y = m_draw_mode.texture_palette_y;
  int found = -1;
  for (const TextureBlockState::TexpageRect& r : s.texpage_rects[mode])
  {
    // A shape reading any texel of the rectangle: its hashes are taken (they are kept), so that
    // a name it matches but is not shown for can say why.
    if (max_u < r.u || min_u >= r.u + r.width || max_v < r.v || min_v >= r.v + r.height)
      continue;
    if (page_y + r.v + r.height > VRAM_HEIGHT)
      continue;
    // Within it. A polygon's far coordinates are edges it does not read: a rectangle ending there
    // counts (a sprite gives its last texels).
    const uint32_t edge = polygon ? 1 : 0;
    const bool within =
      min_u >= r.u && max_u < r.u + r.width + edge && min_v >= r.v && max_v < r.v + r.height + edge;

    // The rectangle's texels: hashed again when a tile under them changed.
    const uint32_t x = page_x + r.u * bits / 16, y = page_y + r.v;
    const uint32_t width = (r.width * bits + 15) / 16;
    const uint64_t tkey = (uint64_t(mode) << 63) | (uint64_t(page_x) << 52) | (uint64_t(page_y) << 42) |
                          (uint64_t(r.u) << 34) | (uint64_t(r.v) << 26) | (uint64_t(r.width - 1) << 18) |
                          (uint64_t(r.height - 1) << 10);
    TextureBlockState::Hashed& texels = s.texpage_textures[tkey];
    const uint32_t texels_latest = Latest(s, x, y, width, r.height);
    if (texels.epoch == 0 || texels.epoch < texels_latest)
    {
      texels.epoch = std::max(s.epoch, 1u);
      texels.valid = !Drawn(s, x, y, width, r.height);
      texels.hash = HashRect(s.vram, x, y, width, r.height);
    }

    for (const uint32_t i : r.names)
    {
      const TextureReplacements::TexpageName& n = names[i];
      if (n.texture_hash != texels.hash || clut_x + n.palette_last >= VRAM_WIDTH)
        continue;
      // The palette's named entries, likewise.
      const uint32_t first = clut_x + n.palette_first, count = n.palette_last - n.palette_first + 1;
      const uint64_t pkey = (uint64_t(mode) << 63) | (uint64_t(clut_x) << 40) | (uint64_t(clut_y) << 24) |
                            (uint64_t(n.palette_first) << 8) | n.palette_last;
      TextureBlockState::Hashed& palette = s.texpage_palettes[pkey];
      const uint32_t palette_latest = Latest(s, first, clut_y, count, 1);
      if (palette.epoch == 0 || palette.epoch < palette_latest)
      {
        palette.epoch = std::max(s.epoch, 1u);
        palette.valid = !Drawn(s, first, clut_y, count, 1);
        palette.hash = HashRect(s.vram, first, clut_y, count, 1);
      }

      // Its texels are the name's: shown, or why not.
      int reason = -1;
      char why[160];
      if (palette.hash != n.palette_hash)
      {
        reason = 0;
        std::snprintf(why, sizeof(why), "the palette at %u,%u is another (its hash %016" PRIX64 ")", clut_x, clut_y,
                      palette.hash);
      }
      else if (!within)
      {
        reason = 1;
        std::snprintf(why, sizeof(why), "the shape reads texels %u-%u x %u-%u, beyond the rectangle", min_u, max_u,
                      min_v, max_v);
      }
      else if (texture_window)
      {
        reason = 2;
        std::snprintf(why, sizeof(why), "drawn with a texture window");
      }
      else if (!texels.valid || !palette.valid)
      {
        reason = 3;
        std::snprintf(why, sizeof(why), "its %s drawn by the GPU", !texels.valid ? "texels were" : "palette was");
      }
      if (reason < 0)
      {
        found = static_cast<int>(i);
        break;
      }
      if (s.texpage_why_not.insert((uint64_t(i) << 8) | static_cast<uint32_t>(reason)).second &&
          s.texpage_why_not.size() <= 200)
      {
        Log_InfoPrintf("Texpage picture not shown: texpage-P%u-%016" PRIX64 "-%016" PRIX64 "-...-%u-%u-%ux%u (page "
                       "%u,%u): %s",
                       n.bits, n.texture_hash, n.palette_hash, n.offset_x, n.offset_y, n.rect_width, n.rect_height,
                       page_x, page_y, why);
      }
    }
    if (found >= 0)
      break;
  }
  if (found < 0)
    return false;
  const TextureReplacements::TexpageName& n = names[found];

  // Its picture's slots in the atlas, uploading it there when it is not.
  const uint64_t key = (uint64_t(0xF1) << 56) | static_cast<uint32_t>(found);
  constexpr uint32_t PER_ROW = TEXTURE_BLOCK_ATLAS_SIZE / TEXTURE_BLOCK_SLOT_SIZE;
  uint32_t first_slot, picture_width, picture_height;
  const auto resident = s.resident.find(key);
  if (resident != s.resident.end())
  {
    first_slot = resident->second;
    picture_width = s.slots[first_slot].picture_width;
    picture_height = s.slots[first_slot].picture_height;
  }
  else
  {
    if (s.failed.count(key))
      return false;
    TextureReplacementTexture picture;
    if (!g_texture_replacements.LoadTexpage(static_cast<size_t>(found), &picture))
    {
      s.failed.emplace(key, true);
      return false;
    }
    // At most 1024 a side, keeping its shape; sides multiples of 4.
    const uint32_t longest = std::max(picture.GetWidth(), picture.GetHeight());
    const double scale = longest > MAX_PICTURE ? double(MAX_PICTURE) / longest : 1.0;
    picture_width = std::max(4u, static_cast<uint32_t>(picture.GetWidth() * scale) / 4 * 4);
    picture_height = std::max(4u, static_cast<uint32_t>(picture.GetHeight() * scale) / 4 * 4);
    std::vector<uint32_t> pixels(static_cast<size_t>(picture_width) * picture_height);
    if (picture_width == picture.GetWidth() && picture_height == picture.GetHeight())
    {
      for (uint32_t row = 0; row < picture_height; row++)
        std::memcpy(&pixels[static_cast<size_t>(row) * picture_width],
                    reinterpret_cast<const uint8_t*>(picture.GetPixels()) + row * picture.GetByteStride(),
                    picture_width * sizeof(uint32_t));
    }
    else if (!stbir_resize_uint8(reinterpret_cast<const unsigned char*>(picture.GetPixels()),
                                 static_cast<int>(picture.GetWidth()), static_cast<int>(picture.GetHeight()),
                                 static_cast<int>(picture.GetByteStride()),
                                 reinterpret_cast<unsigned char*>(pixels.data()), static_cast<int>(picture_width),
                                 static_cast<int>(picture_height), 0, 4))
    {
      s.failed.emplace(key, true);
      return false;
    }

    const uint32_t cols = (picture_width + TEXTURE_BLOCK_SLOT_SIZE - 1) / TEXTURE_BLOCK_SLOT_SIZE;
    const uint32_t rows = (picture_height + TEXTURE_BLOCK_SLOT_SIZE - 1) / TEXTURE_BLOCK_SLOT_SIZE;
    const int allocated = AllocateTextureAtlasSlots(cols, rows, key);
    if (allocated < 0)
      return false;
    first_slot = static_cast<uint32_t>(allocated);
    const bool uploaded =
      UploadTextureAtlasRect((first_slot % PER_ROW) * TEXTURE_BLOCK_SLOT_SIZE,
                             (first_slot / PER_ROW) * TEXTURE_BLOCK_SLOT_SIZE, picture_width, picture_height,
                             pixels.data());
    // (Making the atlas the first time sends the batch to the GPU.)
    if (!m_batch_current_vertex_ptr)
      EnsureVertexBufferSpaceForCurrentCommand();
    if (!uploaded)
      return false;
    for (uint32_t row = 0; row < rows; row++)
      for (uint32_t col = 0; col < cols; col++)
        s.slots[first_slot + row * PER_ROW + col].key = key;
    s.slots[first_slot].picture_width = static_cast<uint16_t>(picture_width);
    s.slots[first_slot].picture_height = static_cast<uint16_t>(picture_height);
    s.resident.emplace(key, static_cast<uint8_t>(first_slot));
  }

  // Used now: all its slots (none given up while this batch may read them).
  const uint64_t use = ++s.use_counter;
  for (uint32_t i = 0; i < TEXTURE_BLOCK_SLOTS; i++)
  {
    if (s.slots[i].key == key)
    {
      s.slots[i].last_use = use;
      s.slots[i].flush_serial = m_flush_serial;
    }
  }
  if (s.texpage_shown.insert(static_cast<uint32_t>(found)).second && s.texpage_shown.size() <= 100)
  {
    Log_InfoPrintf("Texpage picture shown: texpage-P%u-%016" PRIX64 "-%016" PRIX64 "-...-%u-%u-%ux%u (page %u,%u, "
                   "palette %u,%u; %zu so far)",
                   n.bits, n.texture_hash, n.palette_hash, n.offset_x, n.offset_y, n.rect_width, n.rect_height, page_x,
                   page_y, clut_x, clut_y, s.texpage_shown.size());
  }

  *replacement = 0x80000000u | 0x10000000u | first_slot | ((picture_width / 4 - 1) << 12) |
                 ((picture_height / 4 - 1) << 20);
  *replacement_slots = n.offset_x | (n.offset_y << 8) | ((n.rect_width - 1) << 16) | ((n.rect_height - 1) << 24);
  return true;
}

GPU_HW::TextureBlockState::~TextureBlockState()
{
  if (!texpage_shown.empty())
    Log_InfoPrintf("Texpage pictures shown: %zu different", texpage_shown.size());
}
