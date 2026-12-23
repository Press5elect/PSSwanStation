// PSSwanStation - texture packs of texpage-*.png and texupload-*.png pictures.
//
// Such a pack names each picture
//   texpage-P<4|8>-<texture hash>-<palette hash>-<W>x<H>-<X>-<Y>-<W>x<H>-P<first>-<last>.png
// where the second size and the offset before it are a rectangle of a
// texture page, in texels (X and Y from the page's corner). As the texpage
// hash finder learned on the console (ps5/docs/dev/texpage-audit.md):
//   texture hash   XXH3-64 of the rectangle's halfwords in video memory, row
//                  by row, from halfword X * bits / 16 of the page to
//                  (X + W) * bits / 16 (both rounded down)
//   palette hash   XXH3-64 of the palette's entries first to last (or, as
//                  older packs made it, as many entries from entry 0)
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
// a texture window, or texels or palette drawn by the GPU); a shape within a
// rectangle (or off it by at most 2 texels a side) whose texels no name there
// gives says that, with its palette's hash and whether a name there has it
// ("Texpage texture not in the pack").
//
// A name's rectangle can be larger than the texels its shapes read (a pack
// made in another emulator names 50 x 49 for a 48 x 48 portrait), and then its
// texture hash depends on what lies next to them in video memory: the same
// picture under several names, one for each neighbour its maker saw. So when
// a name matched a shape, the texels that shape read (its palette with them)
// are kept as that name's: a later shape reading the same texels with the
// same palette, wherever they lie, shows the same picture, its rectangle
// placed as it was then ("Texpage picture shown by the texels it matched
// before"). For as long as the game runs.
//
// And, as the owner chose, by palette: when neither matches, a shape within a
// named rectangle, with a palette the pack names in rectangles of that size
// (there or elsewhere: a character in another slot), shows the picture that
// more than half (at least 2) of the pack's names of that palette (hash and
// range), depth and rectangle size share, file for file, whatever texels lie
// there ("Texpage picture shown by its palette"). A pack that gives one
// picture for a palette across several texel states (portraits) says the
// palette is the picture's; one name, or names that disagree, do not.
// Each group's files are read once, when first asked.
//
// Names with STP4 or STP8 in place of P4 or P8 are of textures drawn
// semi-transparent. Their pictures say which pixels are: those whose alpha is
// not full; only 0,0,0,0 is transparent. (Elsewhere the console's own texel
// says it.)
//
// The other kind of name, texupload-..., has the same fields, but its first
// size is of an upload to video memory (halfwords x rows), the offset is
// within that upload, and the texture hash is of all the upload's halfwords as
// the CPU sent them. Where the upload lies is known only when it comes
// (NoteTexupload); its rectangles are then followed there, each by a hash of
// its own texels, as other parts of the upload may be written over since. The
// places are kept in the pack's folder for a state loaded in a later run
// (TextureReplacements::KeepTexuploadsSeen).
//
// The picture goes into the texture blocks' atlas (gpu_hw_texture_blocks.cpp),
// in as many 256 x 256 slots as it needs (at most 4 x 4: a picture larger than
// 1024 is made smaller, keeping its shape; its sides are made multiples of
// 4). Its vertices tell the fragment shader (batch_texture_blocks.glslinc):
//
//   replacement        bit 31     a picture
//                      bit 28     a texpage- picture (not blocks)
//                      bits 0-7   its first slot (row * 16 + column)
//                      bit 8      an STP picture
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
constexpr uint32_t MAX_UPLOAD_PLACES = 16384;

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

// The pack's names with the same depth, palette (hash and range) and rectangle size.
uint64_t PaletteGroupKey(uint64_t palette_hash, uint32_t bits, uint32_t first, uint32_t last, uint32_t width,
                         uint32_t height)
{
  const uint64_t parts[4] = {palette_hash, (uint64_t(bits) << 32) | (first << 16) | last,
                             (uint64_t(width) << 32) | height, 0x7061676570616Cull};
  return XXH3_64bits(parts, sizeof(parts));
}
uint64_t PaletteGroupKey(const TextureReplacements::TexpageName& n)
{
  return PaletteGroupKey(n.palette_hash, n.bits, n.palette_first, n.palette_last, n.rect_width, n.rect_height);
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

const char* KindOf(const TextureReplacements::TexpageName& n)
{
  if (n.stp)
    return n.upload ? "texupload-ST" : "texpage-ST";
  return n.upload ? "texupload-" : "texpage-";
}

// An upload, by its size (halfwords x rows) and the hash of its halfwords.
uint64_t UploadKey(uint32_t width, uint32_t height, uint64_t hash)
{
  const uint64_t parts[2] = {hash, (uint64_t(width) << 32) | height};
  return XXH3_64bits(parts, sizeof(parts));
}
} // namespace

// The pack's names, once a pack.
void GPU_HW::SyncTexpageNames()
{
  TextureBlockState& s = *m_texture_blocks;
  const auto& names = g_texture_replacements.GetTexpageNames();
  const uint32_t generation = g_texture_replacements.GetGeneration();
  if (s.texpage_generation == generation)
    return;
  s.texpage_generation = generation;
  s.texpage_textures.clear();
  s.texpage_palettes.clear();
  s.texpage_areas.clear();
  s.texpage_unknown.clear();
  s.texpage_unknown_said.clear();
  s.texpage_learned.clear();
  s.texpage_learned_sizes.clear();
  for (auto& rects : s.texpage_rects)
    rects.clear();
  s.texpage_palette_groups.clear();
  s.texpage_shown_by_palette.clear();
  s.texupload_names.clear();
  s.texupload_sizes.clear();
  s.texupload_textures.clear();
  for (auto& depth : s.texupload_places)
    for (auto& page : depth)
      page.clear();
  s.texupload_num_places = 0;
  s.texupload_look = ~0u;
  for (uint32_t i = 0; i < names.size(); i++)
  {
    const TextureReplacements::TexpageName& n = names[i];
    if (n.upload)
    {
      s.texupload_names[UploadKey(n.source_width, n.source_height, n.texture_hash)].push_back(i);
      const uint32_t size = (n.source_width << 16) | n.source_height;
      if (std::find(s.texupload_sizes.begin(), s.texupload_sizes.end(), size) == s.texupload_sizes.end())
        s.texupload_sizes.push_back(size);
      continue;
    }
    if (n.offset_x + n.rect_width > 256 || n.offset_y + n.rect_height > 256)
      continue; // not within a page
    if (!n.stp)
      s.texpage_palette_groups[PaletteGroupKey(n)].names.push_back(i);
    auto& rects = s.texpage_rects[n.bits == 8 ? 1 : 0];
    auto it = std::find_if(rects.begin(), rects.end(), [&n](const TextureBlockState::TexpageRect& r) {
      return r.u == n.offset_x && r.v == n.offset_y && r.width == n.rect_width && r.height == n.rect_height;
    });
    if (it == rects.end())
      it = rects.insert(rects.end(), {n.offset_x, n.offset_y, n.rect_width, n.rect_height, {}});
    it->names.push_back(i);
  }

  // Where uploads of these names lay before (another run of the game).
  for (const TextureReplacements::TexuploadSeen& t : g_texture_replacements.GetTexuploadsSeen())
  {
    const auto uploaded = s.texupload_names.find(UploadKey(t.upload_width, t.upload_height, t.upload_hash));
    if (uploaded == s.texupload_names.end() || t.upload_x >= VRAM_WIDTH || t.upload_y >= VRAM_HEIGHT ||
        t.upload_x + t.upload_width > VRAM_WIDTH || t.upload_y + t.upload_height > VRAM_HEIGHT)
      continue;
    for (const uint32_t i : uploaded->second)
    {
      const TextureReplacements::TexpageName& n = names[i];
      if (n.bits == t.bits && n.offset_x == t.offset_x && n.offset_y == t.offset_y && n.rect_width == t.rect_width &&
          n.rect_height == t.rect_height)
        AddTexuploadPlace(i, t.upload_x, t.upload_y, t.texels);
    }
  }
}

// A name's rectangle of an upload at x, y, its halfwords there hashing to this.
void GPU_HW::AddTexuploadPlace(uint32_t name, uint32_t x, uint32_t y, uint64_t texels)
{
  TextureBlockState& s = *m_texture_blocks;
  const TextureReplacements::TexpageName& n = g_texture_replacements.GetTexpageNames()[name];
  const uint32_t per_halfword = 16 / n.bits;
  const TextureBlockState::TexuploadPlace place{name, x * per_halfword + n.offset_x, y + n.offset_y, texels};
  auto& places = s.texupload_places[n.bits == 8 ? 1 : 0][(place.y / 256) * 16 + place.x / per_halfword / 64];
  const bool known = std::any_of(places.begin(), places.end(), [&place](const TextureBlockState::TexuploadPlace& p) {
    return p.name == place.name && p.x == place.x && p.y == place.y && p.texels == place.texels;
  });
  if (known)
    return;
  if (s.texupload_num_places >= MAX_UPLOAD_PLACES)
  {
    // A game sending its uploads to ever new places: from here on again.
    for (auto& depth : s.texupload_places)
      for (auto& page : depth)
        page.clear();
    s.texupload_num_places = 0;
  }
  places.push_back(place);
  s.texupload_num_places++;
}

// An upload of a size the pack's texupload- names have, just written to video memory: when its
// halfwords as the CPU sent them give a name's hash, where the rectangles of its names lie now.
void GPU_HW::NoteTexupload(uint32_t x, uint32_t y, uint32_t width, uint32_t height, const uint16_t* data,
                           bool set_mask)
{
  if (x + width > VRAM_WIDTH || y + height > VRAM_HEIGHT)
    return;
  SyncTexpageNames();
  TextureBlockState& s = *m_texture_blocks;
  const uint64_t hash = XXH3_64bits(data, size_t(width) * height * sizeof(uint16_t));
  const auto uploaded = s.texupload_names.find(UploadKey(width, height, hash));
  if (uploaded == s.texupload_names.end())
    return;

  std::vector<uint16_t> texels;
  std::vector<TextureReplacements::TexuploadSeen> seen;
  for (const uint32_t i : uploaded->second)
  {
    // The halfwords the rectangle lies in, as video memory has them after this upload.
    const TextureReplacements::TexpageName& n = g_texture_replacements.GetTexpageNames()[i];
    const uint32_t per_halfword = 16 / n.bits;
    const uint32_t first = n.offset_x / per_halfword;
    const uint32_t count = (n.offset_x + n.rect_width + per_halfword - 1) / per_halfword - first;
    texels.resize(size_t(count) * n.rect_height);
    for (uint32_t row = 0; row < n.rect_height; row++)
      for (uint32_t col = 0; col < count; col++)
        texels[size_t(row) * count + col] =
          data[size_t(n.offset_y + row) * width + first + col] | static_cast<uint16_t>(set_mask ? 0x8000u : 0u);
    const uint64_t texels_hash = XXH3_64bits(texels.data(), texels.size() * sizeof(uint16_t));
    AddTexuploadPlace(i, x, y, texels_hash);
    seen.push_back({hash, width, height, x, y, n.bits, n.offset_x, n.offset_y, n.rect_width, n.rect_height,
                    texels_hash});
  }
  g_texture_replacements.KeepTexuploadsSeen(seen);
}

bool GPU_HW::LookupTexpage(uint32_t min_u, uint32_t max_u, uint32_t min_v, uint32_t max_v, bool polygon,
                           bool texture_window, uint32_t* replacement, uint32_t* replacement_slots)
{
  const uint32_t mode = static_cast<uint32_t>(m_draw_mode.mode_reg.texture_mode.GetValue()) & 3u;
  if (mode > 1 || max_u < min_u || max_v < min_v || max_u > 255 || max_v > 255)
    return false;
  TextureBlockState& s = *m_texture_blocks;
  const auto& names = g_texture_replacements.GetTexpageNames();

  SyncTexpageNames();

  const uint32_t bits = mode == 0 ? 4 : 8;
  const uint32_t page_x = m_draw_mode.texture_page_x, page_y = m_draw_mode.texture_page_y;
  const uint32_t clut_x = m_draw_mode.texture_palette_x, clut_y = m_draw_mode.texture_palette_y;
  const bool semitransparent = m_render_command.transparency_enable;
  // The texels the shape reads: a polygon not its far coordinates (edges), a sprite all.
  const uint32_t edge = polygon ? 1 : 0;
  const uint32_t read_max_u = max_u > min_u ? max_u - edge : max_u;
  const uint32_t read_max_v = max_v > min_v ? max_v - edge : max_v;

  // A palette's entries first..last at the shape's palette: hashed again when a tile under them
  // changed.
  const auto palette_of = [&](uint32_t first_entry, uint32_t last_entry) -> TextureBlockState::Hashed& {
    const uint32_t first = clut_x + first_entry, count = last_entry - first_entry + 1;
    const uint64_t pkey = (uint64_t(mode) << 63) | (uint64_t(clut_x) << 40) | (uint64_t(clut_y) << 24) |
                          (uint64_t(first_entry) << 8) | last_entry;
    TextureBlockState::Hashed& palette = s.texpage_palettes[pkey];
    const uint32_t palette_latest = Latest(s, first, clut_y, count, 1);
    if (palette.epoch == 0 || palette.epoch < palette_latest)
    {
      palette.epoch = std::max(s.epoch, 1u);
      palette.valid = !Drawn(s, first, clut_y, count, 1);
      palette.hash = HashRect(s.vram, first, clut_y, count, 1);
    }
    return palette;
  };

  // A name's palette entries at the shape's palette: first..last, or (as older packs hashed
  // them) as many from entry 0, whichever gives the name's hash; the first when neither does.
  const auto palette_for = [&](const TextureReplacements::TexpageName& n) -> const TextureBlockState::Hashed& {
    const TextureBlockState::Hashed& named = palette_of(n.palette_first, n.palette_last);
    if (named.hash == n.palette_hash || n.palette_first == 0)
      return named;
    const TextureBlockState::Hashed& older = palette_of(0, n.palette_last - n.palette_first);
    return older.hash == n.palette_hash ? older : named;
  };

  // Why a name's picture is not shown, once a name and reason.
  const auto not_shown = [&](uint32_t name, uint32_t reason, const char* why) {
    if (!s.texpage_why_not.insert((uint64_t(name) << 8) | reason).second || s.texpage_why_not.size() > 200)
      return;
    const TextureReplacements::TexpageName& n = names[name];
    Log_InfoPrintf("Texpage picture not shown: %sP%u-%016" PRIX64 "-%016" PRIX64 "-...-%u-%u-%ux%u (page "
                   "%u,%u): %s",
                   KindOf(n), n.bits, n.texture_hash, n.palette_hash, n.offset_x, n.offset_y, n.rect_width,
                   n.rect_height, page_x, page_y, why);
  };

  // The rectangles of uploads (texupload- names) in this page.
  int upload = -1;
  uint32_t upload_u = 0, upload_v = 0;
  if (!s.texupload_names.empty())
  {
    // Uploads from before the renderer followed them (HD Texture Packs just turned on, a state
    // loaded): looked for once at the page's corner, where most textures go.
    const uint32_t page_index = (page_y / 256) * 16 + page_x / 64;
    if (s.texupload_look & (1u << page_index))
    {
      s.texupload_look &= ~(1u << page_index);
      std::vector<uint16_t> data;
      for (const uint32_t size : s.texupload_sizes)
      {
        const uint32_t width = size >> 16, height = size & 0xFFFFu;
        if (page_x + width > VRAM_WIDTH || page_y + height > VRAM_HEIGHT)
          continue;
        data.resize(size_t(width) * height);
        for (uint32_t row = 0; row < height; row++)
          std::memcpy(&data[size_t(row) * width], &s.vram[(page_y + row) * VRAM_WIDTH + page_x],
                      width * sizeof(uint16_t));
        NoteTexupload(page_x, page_y, width, height, data.data(), false);
      }
    }

    // (An 8-bit page is two of the 64 halfword columns wide.)
    for (uint32_t column = 0; column < bits / 4 && page_x / 64 + column < 16; column++)
    {
      for (const TextureBlockState::TexuploadPlace& place : s.texupload_places[mode][page_index + column])
      {
        const TextureReplacements::TexpageName& n = names[place.name];
        const uint32_t u = place.x - page_x * 16 / bits, v = place.y - page_y;
        // A shape reading any texel of the rectangle.
        if (read_max_u < u || min_u >= u + n.rect_width || read_max_v < v || min_v >= v + n.rect_height ||
            u + n.rect_width > 256 || v + n.rect_height > 256 || clut_x + n.palette_last >= VRAM_WIDTH)
          continue;
        // Of several, the smallest; of those, the one for shapes as transparent as this (STP or not).
        if (upload >= 0)
        {
          const uint32_t size = n.rect_width * n.rect_height;
          const uint32_t best = names[upload].rect_width * names[upload].rect_height;
          if (size > best || (size == best && n.stp != semitransparent))
            continue;
        }

        // Its texels still those of the upload: hashed again when a tile under them changed.
        const uint32_t x = place.x * bits / 16;
        const uint32_t width = ((place.x + n.rect_width) * bits + 15) / 16 - x;
        const uint64_t key = (uint64_t(mode) << 63) | (uint64_t(place.x) << 32) | (uint64_t(place.y) << 20) |
                             ((n.rect_width - 1) << 8) | (n.rect_height - 1);
        TextureBlockState::Hashed& texels = s.texupload_textures[key];
        const uint32_t latest = Latest(s, x, place.y, width, n.rect_height);
        if (texels.epoch == 0 || texels.epoch < latest)
        {
          texels.epoch = std::max(s.epoch, 1u);
          texels.valid = !Drawn(s, x, place.y, width, n.rect_height);
          texels.hash = HashRect(s.vram, x, place.y, width, n.rect_height);
        }
        if (texels.hash != place.texels)
          continue;

        const TextureBlockState::Hashed& palette = palette_for(n);
        const bool within =
          min_u >= u && read_max_u < u + n.rect_width && min_v >= v && read_max_v < v + n.rect_height;
        char why[160];
        if (palette.hash != n.palette_hash)
        {
          // (Another palette may be another name's.)
          if (within)
          {
            std::snprintf(why, sizeof(why), "the palette at %u,%u is another (its hash %016" PRIX64 ")", clut_x,
                          clut_y, palette.hash);
            not_shown(place.name, 0, why);
          }
        }
        else if (!within)
        {
          std::snprintf(why, sizeof(why), "the shape reads texels %u-%u x %u-%u, beyond the rectangle", min_u,
                        read_max_u, min_v, read_max_v);
          not_shown(place.name, 1, why);
        }
        else if (texture_window)
          not_shown(place.name, 2, "drawn with a texture window");
        else if (!texels.valid || !palette.valid)
          not_shown(place.name, 3,
                    !texels.valid ? "its texels were drawn by the GPU" : "its palette was drawn by the GPU");
        else
        {
          upload = static_cast<int>(place.name);
          upload_u = u;
          upload_v = v;
        }
      }
    }
  }

  int found = -1;
  uint32_t found_u = 0, found_v = 0; // the rectangle's corner, for the shader
  bool learned = false;
  uint64_t by_palette_key = 0;
  uint32_t by_palette_u = 0, by_palette_v = 0, by_palette_agree = 0, by_palette_of = 0;
  for (const TextureBlockState::TexpageRect& r : s.texpage_rects[mode])
  {
    // A shape reading any texel of the rectangle.
    if (read_max_u < r.u || min_u >= r.u + r.width || read_max_v < r.v || min_v >= r.v + r.height)
      continue;
    if (page_y + r.v + r.height > VRAM_HEIGHT)
      continue;
    const bool within = min_u >= r.u && read_max_u < r.u + r.width && min_v >= r.v && read_max_v < r.v + r.height;

    // The rectangle's texels: hashed again when a tile under them changed.
    const uint32_t x = page_x + r.u * bits / 16, y = page_y + r.v;
    const uint32_t width = (r.u + r.width) * bits / 16 - r.u * bits / 16;
    if (width == 0)
      continue;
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

    bool any_texels = false;
    for (const uint32_t i : r.names)
    {
      const TextureReplacements::TexpageName& n = names[i];
      if (n.texture_hash != texels.hash || clut_x + n.palette_last >= VRAM_WIDTH)
        continue;
      any_texels = true;
      const TextureBlockState::Hashed& palette = palette_for(n);

      // Its texels are the name's: shown, or why not. (A shape reading only part of the
      // rectangle with another palette is another shape there: nothing said.)
      int reason = -1;
      char why[160];
      if (!within)
      {
        if (palette.hash != n.palette_hash)
          continue;
        reason = 1;
        std::snprintf(why, sizeof(why), "the shape reads texels %u-%u x %u-%u, beyond the rectangle", min_u,
                      read_max_u, min_v, read_max_v);
      }
      else if (palette.hash != n.palette_hash)
      {
        reason = 0;
        std::snprintf(why, sizeof(why), "the palette at %u,%u is another (its hash %016" PRIX64 ")", clut_x, clut_y,
                      palette.hash);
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
        // Of a name for semi-transparent shapes (STP) and one for others, the shape's own.
        if (found < 0 || n.stp == semitransparent)
        {
          found = static_cast<int>(i);
          found_u = r.u;
          found_v = r.v;
        }
        if (n.stp == semitransparent)
          break;
        continue;
      }
      not_shown(i, static_cast<uint32_t>(reason), why);
    }
    if (found >= 0)
      break;

    // Within it, texels no name gives, and the shape's palette (over a range the names there
    // use) one the pack names in rectangles of this size, here or elsewhere: the first such, for
    // the pictures shown by palette (below).
    if (!any_texels && within && texels.valid && !by_palette_key && upload < 0)
    {
      for (const uint32_t i : r.names)
      {
        const TextureReplacements::TexpageName& n = names[i];
        if (clut_x + n.palette_last >= VRAM_WIDTH)
          continue;
        const TextureBlockState::Hashed& named = palette_of(n.palette_first, n.palette_last);
        uint64_t key = PaletteGroupKey(named.hash, bits, n.palette_first, n.palette_last, r.width, r.height);
        bool valid = named.valid;
        if (!s.texpage_palette_groups.count(key) && n.palette_first > 0)
        {
          // (as older packs hashed the range: as many entries from entry 0)
          const TextureBlockState::Hashed& older = palette_of(0, n.palette_last - n.palette_first);
          key = PaletteGroupKey(older.hash, bits, n.palette_first, n.palette_last, r.width, r.height);
          valid = older.valid;
        }
        if (valid && s.texpage_palette_groups.count(key))
        {
          by_palette_key = key;
          by_palette_u = r.u;
          by_palette_v = r.v;
          break;
        }
      }
    }

    // Within the rectangle (or off it by at most 2 texels a side), reading at least a quarter of
    // it, but texels no name gives: said
    // once a rectangle, texels and palette (at most 4 times a rectangle), with the palette's hash and whether a name there has
    // it (the pack made with other texels around, another texture, or another palette).
    // (Not a shape much smaller than the rectangle: under a quarter of it is another texture
    // drawn from within a large one, said for nothing.)
    const bool near = min_u + 2 >= r.u && read_max_u < r.u + r.width + 2 && min_v + 2 >= r.v &&
                      read_max_v < r.v + r.height + 2 &&
                      (read_max_u - min_u + 1) * (read_max_v - min_v + 1) * 4 >= r.width * r.height;
    if (!any_texels && near && upload < 0 && !r.names.empty() && s.texpage_unknown.size() < 200)
    {
      uint32_t with_palette = 0;
      for (const uint32_t i : r.names)
      {
        const TextureReplacements::TexpageName& n = names[i];
        if (clut_x + n.palette_last < VRAM_WIDTH && palette_for(n).hash == n.palette_hash)
          with_palette++;
      }
      const TextureReplacements::TexpageName& first = names[r.names.front()];
      const uint64_t palette_hash =
        clut_x + first.palette_last < VRAM_WIDTH ? palette_of(first.palette_first, first.palette_last).hash : 0;
      const uint64_t said = XXH3_64bits(&tkey, sizeof(tkey)) ^ texels.hash ^ (palette_hash * 0x9E3779B97F4A7C15ull) ^
                            (uint64_t(clut_x) << 48) ^ (uint64_t(clut_y) << 32);
      uint32_t& lines = s.texpage_unknown_said[tkey];
      if (lines < 4 && s.texpage_unknown.insert(said).second)
      {
        lines++;
        Log_InfoPrintf("Texpage texture not in the pack: P%u %u,%u %ux%u of page %u,%u, its hash %016" PRIX64
                       "; the shape reads %u-%u x %u-%u; palette at %u,%u, entries %u-%u hash %016" PRIX64
                       " (%u of the pack's %zu names there have its palette)",
                       bits, r.u, r.v, r.width, r.height, page_x, page_y, texels.hash, min_u, read_max_u, min_v,
                       read_max_v, clut_x, clut_y, first.palette_first, first.palette_last, palette_hash, with_palette,
                       r.names.size());
      }
    }
  }

  if (found < 0 && upload >= 0)
  {
    found = upload;
    found_u = upload_u;
    found_v = upload_v;
  }

  // The texels the shape reads, as hashed for the names that matched them so far (only when they
  // are that size).
  const uint32_t area_w = read_max_u - min_u + 1, area_h = read_max_v - min_v + 1;
  const uint32_t area_x = page_x + min_u * bits / 16, area_y = page_y + min_v;
  const uint32_t area_width = ((read_max_u + 1) * bits + 15) / 16 - min_u * bits / 16;
  const auto area_hash = [&]() -> const TextureBlockState::Hashed& {
    const uint64_t akey = (uint64_t(mode) << 63) | (uint64_t(page_x) << 52) | (uint64_t(page_y) << 42) |
                          (uint64_t(min_u) << 34) | (uint64_t(min_v) << 26) | (uint64_t(area_w - 1) << 18) |
                          (uint64_t(area_h - 1) << 10);
    TextureBlockState::Hashed& area = s.texpage_areas[akey];
    const uint32_t latest = Latest(s, area_x, area_y, area_width, area_h);
    if (area.epoch == 0 || area.epoch < latest)
    {
      area.epoch = std::max(s.epoch, 1u);
      area.valid = !Drawn(s, area_x, area_y, area_width, area_h);
      area.hash = HashRect(s.vram, area_x, area_y, area_width, area_h);
    }
    return area;
  };
  const uint64_t size_key = (uint64_t(bits) << 32) | (area_w << 16) | area_h;
  const auto learned_key = [&](uint64_t texels_hash) {
    const uint64_t parts[2] = {size_key, texels_hash};
    return XXH3_64bits(parts, sizeof(parts));
  };

  if (found >= 0)
  {
    // Matched: what it read is that name's, from now on.
    if (page_y + min_v + area_h <= VRAM_HEIGHT && s.texpage_learned.size() < 4096)
    {
      const TextureBlockState::Hashed& area = area_hash();
      const TextureReplacements::TexpageName& n = names[found];
      const uint64_t lkey = learned_key(area.hash);
      const auto range = s.texpage_learned.equal_range(lkey);
      const bool known = std::any_of(range.first, range.second, [&](const auto& e) {
        return e.second.name == static_cast<uint32_t>(found) && e.second.du == min_u - found_u &&
               e.second.dv == min_v - found_v;
      });
      if (!known)
      {
        s.texpage_learned.emplace(lkey, TextureBlockState::TexpageLearned{static_cast<uint32_t>(found),
                                                                          min_u - found_u, min_v - found_v,
                                                                          n.palette_hash});
        s.texpage_learned_sizes.insert(size_key);
      }
    }
  }
  else if (!texture_window && s.texpage_learned_sizes.count(size_key) && page_y + min_v + area_h <= VRAM_HEIGHT)
  {
    // Not matched: the same texels as a shape a name matched, with its palette, show that name's
    // picture, wherever they are.
    const TextureBlockState::Hashed& area = area_hash();
    if (area.valid)
    {
      const auto range = s.texpage_learned.equal_range(learned_key(area.hash));
      for (auto it = range.first; it != range.second; ++it)
      {
        const TextureBlockState::TexpageLearned& e = it->second;
        const TextureReplacements::TexpageName& n = names[e.name];
        if (min_u < e.du || min_v < e.dv || min_u - e.du + n.rect_width > 256 ||
            min_v - e.dv + n.rect_height > 256 || clut_x + n.palette_last >= VRAM_WIDTH)
          continue;
        const TextureBlockState::Hashed& palette = palette_for(n);
        if (!palette.valid || palette.hash != e.palette_hash)
          continue;
        found = static_cast<int>(e.name);
        found_u = min_u - e.du;
        found_v = min_v - e.dv;
        learned = true;
        break;
      }
    }
  }
  // Neither: a rectangle the shape is within, with a palette the pack names in rectangles of its
  // size, shows the picture more than half (at least 2) of the pack's names of that palette and
  // size have.
  bool by_palette = false;
  if (found < 0 && by_palette_key && !texture_window)
  {
    auto group = s.texpage_palette_groups.find(by_palette_key);
    if (group != s.texpage_palette_groups.end())
    {
      TextureBlockState::TexpagePaletteGroup& g = group->second;
      if (!g.decided)
      {
        g.decided = true;
        std::unordered_map<uint64_t, std::pair<uint32_t, uint32_t>> files; // hash: (count, first name)
        for (const uint32_t i : g.names)
        {
          const uint64_t file = g_texture_replacements.TexpageFileHash(i);
          if (file == 0)
            continue;
          auto it = files.emplace(file, std::make_pair(0u, i)).first;
          it->second.first++;
        }
        for (const auto& f : files)
        {
          if (f.second.first >= 2 && f.second.first * 2 > g.names.size())
          {
            g.picture = static_cast<int>(f.second.second);
            g.agree = f.second.first;
          }
        }
      }
      if (g.picture >= 0)
      {
        found = g.picture;
        found_u = by_palette_u;
        found_v = by_palette_v;
        by_palette = true;
        by_palette_agree = g.agree;
        by_palette_of = static_cast<uint32_t>(g.names.size());
      }
    }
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
  if (by_palette &&
      s.texpage_shown_by_palette.insert((uint64_t(found) << 40) ^ (uint64_t(page_x) << 24) ^
                                        (uint64_t(page_y) << 16) ^ (found_u << 8) ^ found_v).second &&
      s.texpage_shown_by_palette.size() <= 100)
  {
    Log_InfoPrintf("Texpage picture shown by its palette (%u of the pack's %u names of it agree; the texels "
                   "no name's): texpage-P%u-%016" PRIX64 "-%016" PRIX64 "-...-%u-%u-%ux%u, at %u,%u of page %u,%u "
                   "(palette %u,%u)",
                   by_palette_agree, by_palette_of, n.bits, n.texture_hash, n.palette_hash, n.offset_x, n.offset_y,
                   n.rect_width, n.rect_height, found_u, found_v, page_x, page_y, clut_x, clut_y);
  }
  if (!learned && !by_palette && s.texpage_shown.insert(static_cast<uint32_t>(found)).second &&
      s.texpage_shown.size() <= 100)
  {
    Log_InfoPrintf("Texpage picture shown: %sP%u-%016" PRIX64 "-%016" PRIX64 "-...-%u-%u-%ux%u (page %u,%u, "
                   "palette %u,%u; %zu so far)",
                   KindOf(n), n.bits, n.texture_hash, n.palette_hash, n.offset_x, n.offset_y, n.rect_width,
                   n.rect_height, page_x, page_y, clut_x, clut_y, s.texpage_shown.size());
  }
  if (learned && s.texpage_shown_learned.insert((page_x << 20) ^ (page_y << 10) ^ (found_u << 8) ^ found_v ^
                                                (static_cast<uint32_t>(found) << 24)).second &&
      s.texpage_shown_learned.size() <= 100)
  {
    Log_InfoPrintf("Texpage picture shown by the texels it matched before: %sP%u-%016" PRIX64 "-%016" PRIX64
                   "-...-%u-%u-%ux%u, at %u,%u of page %u,%u (palette %u,%u)",
                   KindOf(n), n.bits, n.texture_hash, n.palette_hash, n.offset_x, n.offset_y, n.rect_width,
                   n.rect_height, found_u, found_v, page_x, page_y, clut_x, clut_y);
  }

  *replacement = 0x80000000u | 0x10000000u | first_slot | (n.stp ? 0x100u : 0u) | ((picture_width / 4 - 1) << 12) |
                 ((picture_height / 4 - 1) << 20);
  *replacement_slots = found_u | (found_v << 8) | ((n.rect_width - 1) << 16) | ((n.rect_height - 1) << 24);
  return true;
}

GPU_HW::TextureBlockState::~TextureBlockState()
{
  if (!texpage_shown.empty())
    Log_InfoPrintf("Texpage pictures shown: %zu different", texpage_shown.size());
}
