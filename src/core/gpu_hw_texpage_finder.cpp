// PSSwanStation - a finder for the hashes in texpage-*.png names.
//
// Packs made for newer DuckStation releases name each picture
//   texpage-P<4|8>-<texture hash>-<palette hash>-<W>x<H>-<X>-<Y>-<W>x<H>-P<first>-<last>.png
// with two 64-bit hashes whose making nothing public by the packs' makers
// explains (ps5/docs/dev/texpage-audit.md). Before any picture can be
// matched, that has to be learned from the game and the pack together. This
// is the experiment, and nothing else: it replaces nothing. With such names
// in the game's texture folder, it hashes what the game shows in the ways the
// names' fields suggest, and writes in the log each hash that equals one in
// the pack, with the way that made it. (What it learned is what
// gpu_hw_texture_pages.cpp shows the pictures by; it is on now only while
// "Write Out Texture Blocks" is, to tell why a pack's pictures are not shown.)
//
//   CPU uploads   each upload's halfwords as given (W x H)
//   pages         when a 4- or 8-bit page is drawn from: the named source
//                 sizes from the page's corner, W read as halfwords and as
//                 texels; and, once for each new content of a page, each
//                 name's rectangle within it (its offset and size)
//   palettes      the palette a draw uses, over each named range of entries
//
// each with XXH3-64, XXH64 (seed 0), and the low and high halves of XXH3-128,
// over the little-endian halfwords, row by row. A way that gives the pack's
// hashes for many different textures is how they are made; one match alone
// proves nothing. Video memory is read from the texture blocks' copy of it
// (gpu_hw_texture_blocks.cpp), which this keeps on while there are names.
// It starts with the copy of video memory, at the game's first textured
// draw: uploads before that are not seen as uploads (what they put in video
// memory is, as pages and palettes). For long inputs XXH3-64 and XXH3-128's
// low half are the same number, so those two ways cannot be told apart there.
// The work is limited (pages and sweeps a second), and the log to 400 lines; a summary
// every 5 seconds while something new was found, every 30 seconds anyway, and
// when the game stops.
//
// With "Write Out Texture Blocks" on as well, each new content of a page it
// looks at, and each new palette, is also written raw (little-endian
// halfwords, row by row) to dump/texpage-finder/ in the game's texture
// folder, listed in index.txt there, so that other ways of hashing can be
// tried away from the console: at most 300 pages and 3000 palettes a game.
//
// SPDX-FileCopyrightText: 2026 Press5elect
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gpu_hw_texpage_finder.h"
#include "common/log.h"
#include "gpu_hw_texture_blocks.h"
#include "texture_replacements.h"
#include "xxhash.h"
#include <algorithm>
#include <cinttypes>
#include <cstdio>
Log_SetChannel(GPU_HW);

namespace {
constexpr uint32_t MAX_LINES = 400;
constexpr uint32_t PAGES_PER_SECOND = 60, SWEEPS_PER_SECOND = 4;
constexpr uint32_t MAX_CAPTURED_PAGES = 300, MAX_CAPTURED_PALETTES = 3000, MAX_NAMES_LISTED = 300;

struct Hashes
{
  uint64_t value[4];
};
const char* const HASH_NAMES[4] = {"XXH3-64", "XXH64", "XXH3-128 low", "XXH3-128 high"};

Hashes HashAll(const uint16_t* data, size_t halfwords)
{
  const size_t bytes = halfwords * sizeof(uint16_t);
  const XXH128_hash_t wide = XXH3_128bits(data, bytes);
  return {{XXH3_64bits(data, bytes), XXH64(data, bytes, 0), wide.low64, wide.high64}};
}

// A rectangle of the copy of video memory, its columns wrapping at the right
// edge as the GPU's do; false when it runs off the bottom.
bool ReadRect(const std::vector<uint16_t>& vram, uint32_t x, uint32_t y, uint32_t w, uint32_t h,
              std::vector<uint16_t>& out)
{
  if (w == 0 || h == 0 || w > VRAM_WIDTH || y + h > VRAM_HEIGHT)
    return false;
  out.resize(static_cast<size_t>(w) * h);
  for (uint32_t row = 0; row < h; row++)
    for (uint32_t col = 0; col < w; col++)
      out[static_cast<size_t>(row) * w + col] = vram[(y + row) * VRAM_WIDTH + (x + col) % VRAM_WIDTH];
  return true;
}

uint32_t HalfwordsOf(uint32_t texels, uint32_t bits)
{
  return (texels * bits + 15) / 16;
}
} // namespace

bool GPU_HW::TexpageFinderWanted() const
{
  // Now that texpage- pictures are shown (gpu_hw_texture_pages.cpp), a diagnosis: on while
  // texture blocks are also written out.
  return g_texture_replacements.HasTexpageNames() && g_texture_replacements.DumpingTextureBlocks();
}

void GPU_HW::UpdateTexpageFinder()
{
  if (!TexpageFinderWanted() || !m_texture_blocks_active)
  {
    m_texpage_finder.reset();
    return;
  }
  const uint32_t generation = g_texture_replacements.GetGeneration();
  if (m_texpage_finder && m_texpage_finder->generation == generation)
    return;

  m_texpage_finder = std::make_unique<TexpageFinderState>();
  TexpageFinderState& f = *m_texpage_finder;
  f.generation = generation;
  const auto& names = g_texture_replacements.GetTexpageNames();
  for (uint32_t i = 0; i < names.size(); i++)
  {
    const TextureReplacements::TexpageName& n = names[i];
    if (n.upload)
      continue; // (what their hashes are of is known: gpu_hw_texture_pages.cpp)
    const int d = n.bits == 8 ? 1 : 0;
    f.texture_hashes[d].insert(n.texture_hash);
    f.palette_hashes[d].insert(n.palette_hash);
    f.names[d].push_back(i);
    const std::pair<uint32_t, uint32_t> size(n.source_width, n.source_height);
    if (std::find(f.source_sizes[d].begin(), f.source_sizes[d].end(), size) == f.source_sizes[d].end())
      f.source_sizes[d].push_back(size);
    const std::pair<uint32_t, uint32_t> range(n.palette_first, n.palette_last);
    if (std::find(f.palette_ranges[d].begin(), f.palette_ranges[d].end(), range) == f.palette_ranges[d].end())
      f.palette_ranges[d].push_back(range);
  }
  f.window_start = f.last_summary = f.last_count = Common::Timer::GetValue();
  Log_InfoPrintf("Texpage hash finder on: %zu names (%zu of 4 bits, %zu of 8 bits); %zu+%zu source sizes, "
                 "%zu+%zu palette ranges. It replaces nothing.",
                 f.names[0].size() + f.names[1].size(), f.names[0].size(), f.names[1].size(), f.source_sizes[0].size(),
                 f.source_sizes[1].size(), f.palette_ranges[0].size(), f.palette_ranges[1].size());
  for (uint32_t i = 0; i < names.size() && i < MAX_NAMES_LISTED; i++)
  {
    const TextureReplacements::TexpageName& n = names[i];
    if (n.upload)
      continue;
    Log_InfoPrintf("Texpage hash finder: name %u: P%u %016" PRIX64 " %016" PRIX64 " %ux%u %u,%u %ux%u P%u-%u", i + 1,
                   n.bits, n.texture_hash, n.palette_hash, n.source_width, n.source_height, n.offset_x, n.offset_y,
                   n.rect_width, n.rect_height, n.palette_first, n.palette_last);
  }
}

std::string GPU_HW::TexpageFinderState::Summary() const
{
  std::string ways;
  for (const auto& it : found_by)
    ways += "; " + it.first + ": " + std::to_string(it.second);
  char text[384];
  std::snprintf(text, sizeof(text),
                "%zu of %zu texture hashes and %zu of %zu palette hashes found (%u pages, %u palettes, %u uploads, %u "
                "sweeps looked at; %u pages matched nothing; %u pages and %u palettes captured)",
                textures_found.size(), texture_hashes[0].size() + texture_hashes[1].size(), palettes_found.size(),
                palette_hashes[0].size() + palette_hashes[1].size(), pages, palettes, uploads, sweeps, unmatched,
                captured_pages, captured_palettes);
  return text + ways;
}

GPU_HW::TexpageFinderState::~TexpageFinderState()
{
  Log_InfoPrintf("Texpage hash finder, at the end: %s", Summary().c_str());
}

namespace {
// A hash that is one of the pack's, made one way: said once for that way
// (the same hash made another way is said again), and counted for it.
bool Found(GPU_HW::TexpageFinderState& f, std::unordered_set<uint64_t>& found, uint64_t hash, const std::string& way)
{
  found.insert(hash);
  if (!f.reported.insert(hash ^ std::hash<std::string>{}(way)).second)
    return false;
  f.changed = true;
  f.found_by[way]++;
  return true;
}

bool Report(GPU_HW::TexpageFinderState& f, const std::unordered_set<uint64_t>& wanted,
            std::unordered_set<uint64_t>& found, const Hashes& h, const char* kind, const std::string& where)
{
  bool any = false;
  for (int i = 0; i < 4; i++)
  {
    if (wanted.count(h.value[i]) == 0)
      continue;
    any = true;
    if (!Found(f, found, h.value[i], std::string(kind) + " by " + HASH_NAMES[i] + " of " + where.substr(0, where.find(' '))))
      continue;
    if (f.lines < MAX_LINES)
    {
      f.lines++;
      Log_InfoPrintf("Texpage hash finder: %s hash %016" PRIX64 " is in the pack: %s of %s", kind, h.value[i],
                     HASH_NAMES[i], where.c_str());
    }
  }
  return any;
}
} // namespace

void GPU_HW::TexpageFinderUpload(uint32_t x, uint32_t y, uint32_t width, uint32_t height, const void* data)
{
  if (!m_texpage_finder || width == 0 || height == 0)
    return;
  TexpageFinderState& f = *m_texpage_finder;
  f.uploads++;
  const Hashes h = HashAll(static_cast<const uint16_t*>(data), static_cast<size_t>(width) * height);
  char where[96];
  std::snprintf(where, sizeof(where), "upload %ux%u at %u,%u", width, height, x, y);
  Report(f, f.texture_hashes[0], f.textures_found, h, "texture (4 bits)", where);
  Report(f, f.texture_hashes[1], f.textures_found, h, "texture (8 bits)", where);
  Report(f, f.palette_hashes[0], f.palettes_found, h, "palette (4 bits)", where);
  Report(f, f.palette_hashes[1], f.palettes_found, h, "palette (8 bits)", where);
}

void GPU_HW::TexpageFinderDraw()
{
  if (!m_texpage_finder)
    return;
  const uint32_t mode = static_cast<uint32_t>(m_draw_mode.mode_reg.texture_mode.GetValue()) & 3u;
  if (mode > 1)
    return;
  TexpageFinderState& f = *m_texpage_finder;
  const TextureBlockState& s = *m_texture_blocks;
  const int d = static_cast<int>(mode);
  const uint32_t bits = mode == 0 ? 4 : 8;
  const uint32_t page_x = m_draw_mode.texture_page_x, page_y = m_draw_mode.texture_page_y;
  const uint32_t clut_x = m_draw_mode.texture_palette_x, clut_y = m_draw_mode.texture_palette_y;
  const uint32_t T = TextureBlockState::TILE;

  const Common::Timer::Value now = Common::Timer::GetValue();
  if (now - f.window_start >= Common::Timer::ConvertSecondsToValue(1.0))
  {
    f.window_start = now;
    f.window_pages = f.window_sweeps = 0;
  }
  const bool new_found = f.changed && now - f.last_summary >= Common::Timer::ConvertSecondsToValue(5.0);
  if ((new_found || now - f.last_count >= Common::Timer::ConvertSecondsToValue(30.0)) && f.lines < MAX_LINES)
  {
    f.changed = false;
    f.last_summary = f.last_count = now;
    f.lines++;
    Log_InfoPrintf("Texpage hash finder: so far %s", f.Summary().c_str());
  }

  // The page: when one of its tiles changed since it was last looked at.
  const uint32_t page_width = bits == 4 ? 64 : 128; // halfwords of 256 texels
  uint32_t latest = 0;
  for (uint32_t ty = page_y / T; ty < std::min((page_y + 256) / T, TextureBlockState::TILES_Y); ty++)
    for (uint32_t tx = page_x / T; tx < (page_x + page_width) / T; tx++)
      latest = std::max(latest, s.tile_epoch[ty * TextureBlockState::TILES_X + tx % TextureBlockState::TILES_X]);
  const uint64_t page_key = (static_cast<uint64_t>(bits) << 32) | (page_x << 16) | page_y;
  uint32_t& page_seen = f.page_epoch[page_key];
  if ((page_seen == 0 || page_seen < latest) && f.window_pages < PAGES_PER_SECOND)
  {
    page_seen = std::max(latest, 1u);
    f.window_pages++;
    f.pages++;
    std::vector<uint16_t> rect;
    bool any = false;
    for (const auto& size : f.source_sizes[d])
    {
      for (int as_texels = 0; as_texels < 2; as_texels++)
      {
        const uint32_t w = as_texels ? HalfwordsOf(size.first, bits) : size.first;
        if (as_texels && w == size.first)
          continue;
        if (!ReadRect(s.vram, page_x, page_y, w, size.second, rect))
          continue;
        char where[112];
        std::snprintf(where, sizeof(where), "page %ux%u (W as %s) at %u,%u", w, size.second,
                      as_texels ? "texels" : "halfwords", page_x, page_y);
        any |= Report(f, f.texture_hashes[d], f.textures_found, HashAll(rect.data(), rect.size()),
                      bits == 4 ? "texture (4 bits)" : "texture (8 bits)", where);
      }
    }

    // Once for each new content of the page: every name's rectangle in it.
    if (ReadRect(s.vram, page_x, page_y, page_width, std::min(256u, VRAM_HEIGHT - page_y), rect))
    {
      const uint64_t content = XXH3_64bits(rect.data(), rect.size() * sizeof(uint16_t)) ^ page_key;
      if (f.window_sweeps < SWEEPS_PER_SECOND && f.contents_seen.insert(content).second)
      {
        f.window_sweeps++;
        f.sweeps++;
        if (f.captured_pages < MAX_CAPTURED_PAGES)
        {
          char file[64], line[96];
          std::snprintf(file, sizeof(file), "g%u-page-%u-%u-%u-%u.bin", f.generation, bits, page_x, page_y,
                        f.captured_pages + 1);
          std::snprintf(line, sizeof(line), "%ux%u halfwords, drawn with the palette at %u,%u", page_width,
                        static_cast<uint32_t>(rect.size() / page_width), clut_x, clut_y);
          if (g_texture_replacements.WriteTexpageFinderCapture(file, rect.data(), rect.size() * sizeof(uint16_t), line))
          {
            f.captured_pages++;
            if (!f.capture_said)
            {
              f.capture_said = true;
              Log_InfoPrintf("Texpage hash finder: pages and palettes written raw to dump/texpage-finder/ "
                             "(\"Write Out Texture Blocks\" is on)");
            }
          }
        }
        const auto& names = g_texture_replacements.GetTexpageNames();
        std::vector<uint16_t> sub;
        for (const uint32_t i : f.names[d])
        {
          const TextureReplacements::TexpageName& n = names[i];
          // The rectangle's X as texels (made halfwords by the depth) and, where
          // that differs, as halfwords: which one the names mean is what a match
          // at an X other than 0 tells.
          for (int x_as_halfwords = 0; x_as_halfwords < 2; x_as_halfwords++)
          {
            const uint32_t x_halfwords = x_as_halfwords ? n.offset_x : n.offset_x * bits / 16;
            if (x_as_halfwords && x_halfwords == n.offset_x * bits / 16)
              continue;
            // (As texels, the row ends at halfword (X + W) * bits / 16, rounded down.)
            const uint32_t row_halfwords = x_as_halfwords ? HalfwordsOf(n.rect_width, bits) :
                                                            (n.offset_x + n.rect_width) * bits / 16 - x_halfwords;
            if (row_halfwords == 0 ||
                !ReadRect(s.vram, page_x + x_halfwords, page_y + n.offset_y, row_halfwords, n.rect_height, sub))
              continue;
            const Hashes h = HashAll(sub.data(), sub.size());
            const char* const x_unit = n.offset_x == 0 ? "" : x_as_halfwords ? " (X as halfwords)" : " (X as texels)";
            for (int k = 0; k < 4; k++)
            {
              if (h.value[k] != n.texture_hash)
                continue;
              any = true;
              if (!Found(f, f.textures_found, h.value[k],
                         std::string("texture by ") + HASH_NAMES[k] + " of the named rectangle" + x_unit))
                continue;
              if (f.lines < MAX_LINES)
              {
                f.lines++;
                Log_InfoPrintf("Texpage hash finder: texture hash %016" PRIX64 " is in the pack: %s of the rectangle "
                               "%ux%u at %u,%u%s of the %u-bit page at %u,%u",
                               h.value[k], HASH_NAMES[k], n.rect_width, n.rect_height, n.offset_x, n.offset_y, x_unit,
                               bits, page_x, page_y);
              }
            }
          }
        }
      }
    }
    if (!any)
      f.unmatched++;
    if (!any && f.unmatched_logged < 8 && f.lines < MAX_LINES)
    {
      f.unmatched_logged++;
      f.lines++;
      Log_InfoPrintf("Texpage hash finder: the %u-bit page at %u,%u (palette at %u,%u) matched no name", bits, page_x,
                     page_y, clut_x, clut_y);
    }
  }

  // The palette, over each named range of entries.
  const uint32_t entries = bits == 4 ? 16 : 256;
  uint32_t clut_latest = 0;
  for (uint32_t tx = clut_x / T; tx <= (clut_x + entries - 1) / T; tx++)
    clut_latest = std::max(clut_latest, s.tile_epoch[(clut_y / T) * TextureBlockState::TILES_X + tx % TextureBlockState::TILES_X]);
  const uint64_t clut_key = (static_cast<uint64_t>(bits) << 32) | (clut_x << 16) | clut_y;
  uint32_t& clut_seen = f.palette_epoch[clut_key];
  if (clut_seen != 0 && clut_seen >= clut_latest)
    return;
  clut_seen = std::max(clut_latest, 1u);
  std::vector<uint16_t> palette;
  if (!ReadRect(s.vram, clut_x, clut_y, entries, 1, palette))
    return;
  if (!f.palettes_seen.insert(XXH3_64bits(palette.data(), palette.size() * 2) ^ clut_key).second)
    return;
  f.palettes++;
  if (f.captured_palettes < MAX_CAPTURED_PALETTES)
  {
    char file[64], line[64];
    std::snprintf(file, sizeof(file), "g%u-clut-%u-%u-%u-%u.bin", f.generation, bits, clut_x, clut_y,
                  f.captured_palettes + 1);
    std::snprintf(line, sizeof(line), "%u entries", entries);
    if (g_texture_replacements.WriteTexpageFinderCapture(file, palette.data(), palette.size() * sizeof(uint16_t), line))
      f.captured_palettes++;
  }
  for (const auto& range : f.palette_ranges[d])
  {
    char where[96];
    std::snprintf(where, sizeof(where), "palette entries %u-%u at %u,%u", range.first, range.second, clut_x, clut_y);
    Report(f, f.palette_hashes[d], f.palettes_found, HashAll(palette.data() + range.first, range.second - range.first + 1),
           bits == 4 ? "palette (4 bits)" : "palette (8 bits)", where);
  }
}
