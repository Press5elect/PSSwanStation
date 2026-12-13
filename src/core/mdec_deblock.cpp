// PSSwanStation - MDEC deblocking (see mdec_deblock.h).
//
// SPDX-FileCopyrightText: 2026 Press5elect
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The filter is this title's own. Its idea is the textbook one for block
// transform coding (an edge is filtered only where both sides are smooth
// and the step across it is small enough to be a coding artefact rather
// than a picture edge, with the limits following the quantizer; compare the
// adaptive loop filters of H.263 Annex J and H.264): here the step left
// after removing the local slope is spread as an even ramp over n pixels
// each side. The MDEC codes colour at half resolution (one 8x8 Cr and Cb
// block per 16x16 macroblock), so colour can only jump at macroblock edges:
// with chroma_aware the edges inside a macroblock are filtered in
// brightness only and the colour is left alone there.
#include "mdec_deblock.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace MDECDeblock {
namespace {

Config s_config;
Stats s_stats;

// ---------------------------------------------------------------- macroblocks seen
constexpr uint32_t TABLE_SIZE = 8192;   // power of two
constexpr uint32_t TABLE_PROBE = 8;
constexpr uint32_t TABLE_WINDOW = 4096; // macroblocks a hash stays valid for (more than a 640x480 picture)

struct Entry
{
  uint64_t hash;
  uint32_t serial; // 0: empty
  uint8_t qscale;
  uint8_t depth24;
};
std::array<Entry, TABLE_SIZE> s_table{};
uint32_t s_serial = 0;

inline uint64_t Mix(uint64_t h)
{
  h ^= h >> 33;
  h *= 0xFF51AFD7ED558CCDull;
  h ^= h >> 33;
  h *= 0xC4CEB9FE1A85EC53ull;
  h ^= h >> 33;
  return h;
}

struct Hasher
{
  uint64_t h = 0x9E3779B97F4A7C15ull;
  void Add(uint32_t w) { h = (h ^ w) * 0x100000001B3ull; }
  uint64_t Done(bool depth24) const { return Mix(h ^ (depth24 ? 0x24ull : 0x15ull)); }
};

bool IsLive(const Entry& e)
{
  return e.serial != 0 && (s_serial - e.serial) < TABLE_WINDOW;
}

const Entry* Find(uint64_t hash)
{
  const uint32_t start = static_cast<uint32_t>(hash) & (TABLE_SIZE - 1);
  for (uint32_t i = 0; i < TABLE_PROBE; i++)
  {
    const Entry& e = s_table[(start + i) & (TABLE_SIZE - 1)];
    if (IsLive(e) && e.hash == hash)
      return &e;
  }
  return nullptr;
}

// The hash of one 16x16 tile of an upload, the way the MDEC put the same
// pixels out: row by row, two halfwords a word.
uint64_t TileHash(const uint16_t* data, uint32_t stride, uint32_t tile_x, uint32_t tile_y, bool depth24)
{
  const uint32_t row_halfwords = depth24 ? 24 : 16;
  const uint16_t* p = data + (tile_y * 16) * stride + tile_x * row_halfwords;
  Hasher hs;
  for (uint32_t row = 0; row < 16; row++, p += stride)
    for (uint32_t i = 0; i < row_halfwords; i += 2)
      hs.Add(static_cast<uint32_t>(p[i]) | (static_cast<uint32_t>(p[i + 1]) << 16));
  return hs.Done(depth24);
}

// ---------------------------------------------------------------- the picture being filtered
// Planes of 8-bit values with room for 4 pixels of the previous upload to the
// left or above (read only: those pixels are already in video memory).
constexpr int HALO = 4;
std::vector<int16_t> s_plane[3];
std::vector<uint8_t> s_qtiles; // quantizer scale per tile of the upload
std::vector<uint8_t> s_qhalo;  // per tile of the previous picture along the halo
size_t s_tw = 0;
int s_pw = 0, s_ph = 0;  // picture with halo
int s_ox = 0, s_oy = 0;  // where the upload starts in it

// Recent pictures filtered, by their edges with the next ones: the last
// HALO columns and rows, and the quantizer of the tiles along them.
struct Recent
{
  bool valid = false;
  bool depth24 = false;
  uint32_t x = 0, y = 0, w = 0, h = 0;  // halfwords
  int pw = 0, ph = 0;                   // pixels
  std::vector<int16_t> right[3];        // ph rows of HALO
  std::vector<int16_t> bottom[3];       // HALO rows of pw
  std::vector<uint8_t> q_right, q_bottom;
};
constexpr uint32_t RECENT = 64;
std::array<Recent, RECENT> s_recent;
uint32_t s_recent_next = 0;

// The newest recent picture that ends where this one starts, to its left or above.
const Recent* FindNeighbour(bool depth24, uint32_t x, uint32_t y, uint32_t w, uint32_t h, bool want_left)
{
  for (uint32_t i = 1; i <= RECENT; i++)
  {
    const Recent& r = s_recent[(s_recent_next + RECENT - i) % RECENT];
    if (!r.valid || r.depth24 != depth24)
      continue;
    if (want_left ? (r.x + r.w == x && r.y == y && r.h == h) : (r.y + r.h == y && r.x == x && r.w == w))
      return &r;
  }
  return nullptr;
}

inline int16_t& At(int c, int x, int y)
{
  return s_plane[c][static_cast<size_t>(y) * s_pw + x];
}

struct Limits
{
  int alpha;  // largest step across an edge that is filtered
  int beta;   // largest step between neighbours on either side (smoothness)
  int n;      // pixels changed each side, at most
};

Limits EdgeLimits(uint8_t q)
{
  static constexpr int ALPHA[3] = {8, 14, 24};
  static constexpr int BETA[3] = {3, 4, 6};
  static constexpr int SPAN[3] = {1, 2, 3};
  const int s = std::min<int>(s_config.strength, 2);
  Limits l{ALPHA[s], BETA[s], SPAN[s]};
  if (s_config.adaptive)
  {
    if (q == 0) // unquantized blocks have no coding steps
      return Limits{0, 0, 0};
    // The step a block edge can show grows with the quantizer scale; the
    // limits above are for a scale of 10 and follow it from there. Chosen by
    // measurement (ps5/tests/mdec-deblock, scales 2 to 24, both MDEC
    // routines, 15-bit and 24-bit): the pivot and floors that removed the
    // most block grid while costing the least PSNR on finely coded pictures.
    l.alpha = std::clamp((l.alpha * q + 5) / 10, (l.alpha + 1) / 2, l.alpha * 3);
    l.beta = std::clamp((l.beta * (q + 10) + 10) / 20, (l.beta + 1) / 2, l.beta * 2);
  }
  // 15-bit pictures get the same limits: any allowance for their steps of 8
  // smoothed real detail (measured with both MDEC routines).
  return l;
}

// One line across an edge: v[0..7] = p3 p2 p1 p0 | q0 q1 q2 q3. Changes it
// in place; returns whether anything changed.
bool RampLine(int* v, const Limits& lim, bool p_frozen)
{
  const int p0 = v[3], p1 = v[2], q0 = v[4], q1 = v[5];
  const int step = q0 - p0;
  if (lim.n == 0 || std::abs(step) >= lim.alpha || std::abs(p1 - p0) >= lim.beta || std::abs(q1 - q0) >= lim.beta)
    return false;
  // The step less what the slope on both sides would give anyway.
  const int d2 = 2 * step - ((p0 - p1) + (q1 - q0));  // twice the excess
  if (d2 == 0)
    return false;
  int n = 1;
  while (n < lim.n && std::abs(v[3 - n] - v[3 - n + 1]) < lim.beta && std::abs(v[4 + n] - v[4 + n - 1]) < lim.beta)
    n++;
  const int den = p_frozen ? (n + 1) : (2 * n + 1);
  bool changed = false;
  for (int k = 0; k < n; k++)
  {
    // excess * (n - k) / den, rounded to nearest
    const int num = d2 * (n - k);
    const int c = (num >= 0) ? (num + den) / (2 * den) : -((-num + den) / (2 * den));
    if (c == 0)
      continue;
    changed = true;
    if (!p_frozen)
      v[3 - k] += c;
    v[4 + k] -= c;
  }
  return changed;
}

inline int Luma(int r, int g, int b)
{
  return (77 * r + 150 * g + 29 * b + 128) >> 8;
}

inline bool Passes(int p1, int p0, int q0, int q1, const Limits& lim)
{
  return std::abs(q0 - p0) < lim.alpha && std::abs(p1 - p0) < lim.beta && std::abs(q1 - q0) < lim.beta;
}

// Filters one line of pixels across an edge. (x, y) is the first pixel past
// the edge (q0); stride steps across it (1 across x, s_pw across y).
bool FilterLine(int x, int y, int stride, const Limits& lim, bool macroblock_edge, bool p_frozen)
{
  if (lim.n == 0)
    return false;
  int16_t* base[3];
  for (int c = 0; c < 3; c++)
    base[c] = &s_plane[c][static_cast<size_t>(y) * s_pw + x];
  const auto px = [&](int c, int i) -> int { return base[c][(i - 4) * stride]; };  // i: 0..7 = p3..q3

  // Quick look at the two pixels each side nearest the edge: most lines stop here.
  int l4[4];
  for (int i = 0; i < 4; i++)
    l4[i] = Luma(px(0, i + 2), px(1, i + 2), px(2, i + 2));
  bool any;
  if (!s_config.chroma_aware)
  {
    any = false;
    for (int c = 0; c < 3 && !any; c++)
      any = Passes(px(c, 2), px(c, 3), px(c, 4), px(c, 5), lim);
  }
  else
  {
    any = Passes(l4[0], l4[1], l4[2], l4[3], lim);
    for (int c = 0; c < 3 && !any && macroblock_edge; c++)
      any = Passes(px(c, 2) - l4[0], px(c, 3) - l4[1], px(c, 4) - l4[2], px(c, 5) - l4[3], lim);
  }
  if (!any)
    return false;

  if (s_config.chroma_aware && !macroblock_edge)
  {
    // Inside a macroblock: brightness only, the same change to R, G and B.
    int y8[8], y_new[8];
    for (int i = 0; i < 8; i++)
      y8[i] = y_new[i] = (i >= 2 && i < 6) ? l4[i - 2] : Luma(px(0, i), px(1, i), px(2, i));
    if (!RampLine(y_new, lim, p_frozen))
      return false;
    for (int i = p_frozen ? 4 : 0; i < 8; i++)
    {
      const int d = y_new[i] - y8[i];
      if (d == 0)
        continue;
      for (int c = 0; c < 3; c++)
      {
        int16_t& v = base[c][(i - 4) * stride];
        v = static_cast<int16_t>(std::clamp(v + d, 0, 255));
      }
    }
    return true;
  }

  int rgb[3][8];
  for (int c = 0; c < 3; c++)
    for (int i = 0; i < 8; i++)
      rgb[c][i] = px(c, i);

  bool changed = false;
  int out[3][8];
  std::memcpy(out, rgb, sizeof(out));
  if (!s_config.chroma_aware)
  {
    for (int c = 0; c < 3; c++)
      changed |= RampLine(out[c], lim, p_frozen);
  }
  else
  {
    int y8[8];
    for (int i = 0; i < 8; i++)
      y8[i] = Luma(rgb[0][i], rgb[1][i], rgb[2][i]);
    int y_new[8];
    std::memcpy(y_new, y8, sizeof(y8));
    const bool luma_changed = RampLine(y_new, lim, p_frozen);
    for (int c = 0; c < 3; c++)
    {
      int res[8];
      for (int i = 0; i < 8; i++)
        res[i] = rgb[c][i] - y8[i];
      bool res_changed = false;
      if (macroblock_edge)
      {
        // Colour is coded at half resolution: its steps spread twice as far.
        Limits lc = lim;
        lc.n = std::min(lim.n * 2, HALO);
        res_changed = RampLine(res, lc, p_frozen);
      }
      if (!luma_changed && !res_changed)
        continue;
      for (int i = 0; i < 8; i++)
        out[c][i] = y_new[i] + res[i];
      changed = true;
    }
  }
  if (!changed)
    return false;
  for (int c = 0; c < 3; c++)
    for (int i = p_frozen ? 4 : 0; i < 8; i++)
      base[c][(i - 4) * stride] = static_cast<int16_t>(std::clamp(out[c][i], 0, 255));
  return true;
}

uint8_t TileQ(int px, int py)
{
  // px, py in the picture with halo.
  if (px < s_ox)
    return s_qhalo[std::min<size_t>(static_cast<size_t>(py - s_oy) / 16, s_qhalo.size() - 1)];
  if (py < s_oy)
    return s_qhalo[std::min<size_t>(static_cast<size_t>(px - s_ox) / 16, s_qhalo.size() - 1)];
  return s_qtiles[static_cast<size_t>((py - s_oy) / 16) * s_tw + static_cast<size_t>((px - s_ox) / 16)];
}

void FilterEdges()
{
  const int w = s_pw - s_ox, h = s_ph - s_oy;
  // Edges across x (vertical edges), then across y, as the block coders do.
  for (int pass = 0; pass < 2; pass++)
  {
    const bool vertical = pass == 0;
    const int extent = vertical ? w : h;
    const int origin = vertical ? s_ox : s_oy;
    for (int e = (origin ? 0 : 8); e < extent; e += 8)
    {
      const bool p_frozen = (e == 0);
      const bool mb_edge = (e % 16) == 0;
      const int along = vertical ? h : w;
      int last_q = -1;
      Limits lim{};
      for (int t = 0; t < along; t++)
      {
        const int x = vertical ? (s_ox + e) : (s_ox + t);
        const int y = vertical ? (s_oy + t) : (s_oy + e);
        const int px = vertical ? x - 1 : x, py = vertical ? y : y - 1;
        const uint8_t q = std::max(TileQ(x, y), TileQ(px, py));
        if (q != last_q)
        {
          lim = EdgeLimits(q);
          last_q = q;
        }
        if (FilterLine(x, y, vertical ? 1 : s_pw, lim, mb_edge, p_frozen))
          s_stats.edges_filtered++;
      }
    }
  }
}

} // namespace

void SetConfig(const Config& config)
{
  const bool was = s_config.enabled;
  s_config = config;
  if (was != config.enabled)
    Reset();
}

const Config& GetConfig()
{
  return s_config;
}

bool IsEnabled()
{
  return s_config.enabled;
}

void Reset()
{
  s_table.fill(Entry{});
  s_serial = 0;
  for (Recent& r : s_recent)
    r.valid = false;
  s_recent_next = 0;
}

const Stats& GetStats()
{
  return s_stats;
}

void NoteMacroblock(const uint32_t* words, uint32_t word_count, bool depth24, uint8_t qscale)
{
  if (!s_config.enabled || word_count != (depth24 ? 192u : 128u))
    return;
  Hasher hs;
  for (uint32_t i = 0; i < word_count; i++)
    hs.Add(words[i]);
  const uint64_t hash = hs.Done(depth24);

  if (++s_serial == 0)
    s_serial = 1;
  const uint32_t start = static_cast<uint32_t>(hash) & (TABLE_SIZE - 1);
  Entry* slot = nullptr;
  for (uint32_t i = 0; i < TABLE_PROBE; i++)
  {
    Entry& e = s_table[(start + i) & (TABLE_SIZE - 1)];
    if (!IsLive(e) || e.hash == hash)
    {
      slot = &e;
      break;
    }
    if (!slot || (s_serial - e.serial) > (s_serial - slot->serial))
      slot = &e;
  }
  slot->hash = hash;
  slot->serial = s_serial;
  slot->qscale = qscale;
  slot->depth24 = depth24 ? 1 : 0;
  s_stats.macroblocks_noted++;
}

bool FilterUpload(uint16_t* data, uint32_t x, uint32_t y, uint32_t width, uint32_t height)
{
  if (!s_config.enabled || s_serial == 0 || width == 0 || (height % 16) != 0 || height == 0 || x + width > 1024 ||
      y + height > 512)
    return false;

  // Which depth, if any: the first tile decides, every tile must agree.
  bool depth24 = false;
  const Entry* first = nullptr;
  if ((width % 16) == 0)
    first = Find(TileHash(data, width, 0, 0, false));
  if (!first && (width % 24) == 0)
  {
    first = Find(TileHash(data, width, 0, 0, true));
    depth24 = true;
  }
  if (!first)
    return false;

  const uint32_t tw = width / (depth24 ? 24 : 16), th = height / 16;
  s_qtiles.resize(static_cast<size_t>(tw) * th);
  for (uint32_t ty = 0; ty < th; ty++)
  {
    for (uint32_t tx = 0; tx < tw; tx++)
    {
      const Entry* e = (tx == 0 && ty == 0) ? first : Find(TileHash(data, width, tx, ty, depth24));
      if (!e)
      {
        s_stats.uploads_skipped++;
        return false;
      }
      s_qtiles[ty * tw + tx] = e->qscale;
    }
  }
  s_tw = tw;

  // Next to the last picture filtered: its pixels on that side join in, unchanged.
  const Recent* left_of = FindNeighbour(depth24, x, y, width, height, true);
  const Recent* above_of = left_of ? nullptr : FindNeighbour(depth24, x, y, width, height, false);
  const bool left = left_of != nullptr, above = above_of != nullptr;
  const int pw = static_cast<int>(tw) * 16, ph = static_cast<int>(height);
  s_ox = left ? HALO : 0;
  s_oy = above ? HALO : 0;
  s_pw = pw + s_ox;
  s_ph = ph + s_oy;
  for (int c = 0; c < 3; c++)
    s_plane[c].assign(static_cast<size_t>(s_pw) * s_ph, 0);

  // Unpack.
  for (int py = 0; py < ph; py++)
  {
    const uint16_t* row = data + static_cast<size_t>(py) * width;
    const size_t o = static_cast<size_t>(s_oy + py) * s_pw + s_ox;
    int16_t* r = &s_plane[0][o];
    int16_t* g = &s_plane[1][o];
    int16_t* b = &s_plane[2][o];
    if (depth24)
    {
      const uint8_t* bytes = reinterpret_cast<const uint8_t*>(row);
      for (int px = 0; px < pw; px++, bytes += 3)
      {
        r[px] = bytes[0];
        g[px] = bytes[1];
        b[px] = bytes[2];
      }
    }
    else
    {
      for (int px = 0; px < pw; px++)
      {
        const uint16_t v = row[px];
        r[px] = static_cast<int16_t>((v & 0x1F) << 3);
        g[px] = static_cast<int16_t>(((v >> 5) & 0x1F) << 3);
        b[px] = static_cast<int16_t>(((v >> 10) & 0x1F) << 3);
      }
    }
  }
  if (left)
    for (int c = 0; c < 3; c++)
      for (int py = 0; py < ph; py++)
        for (int i = 0; i < HALO; i++)
          At(c, i, py) = left_of->right[c][static_cast<size_t>(py) * HALO + i];
  if (above)
    for (int c = 0; c < 3; c++)
      for (int i = 0; i < HALO; i++)
        for (int px = 0; px < pw; px++)
          At(c, px, i) = above_of->bottom[c][static_cast<size_t>(i) * pw + px];

  // The previous picture's quantizer along the shared edge.
  s_qhalo.clear();
  if (left)
    for (uint32_t ty = 0; ty < th; ty++)
      s_qhalo.push_back(left_of->q_right[ty]);
  if (above)
    for (uint32_t tx = 0; tx < tw; tx++)
      s_qhalo.push_back(above_of->q_bottom[tx]);

  FilterEdges();

  // Pack back into the copy (pixels the filter left alone come out as they went in).
  for (int py = 0; py < ph; py++)
  {
    uint16_t* row = data + static_cast<size_t>(py) * width;
    const size_t o = static_cast<size_t>(s_oy + py) * s_pw + s_ox;
    const int16_t* r = &s_plane[0][o];
    const int16_t* g = &s_plane[1][o];
    const int16_t* b = &s_plane[2][o];
    if (depth24)
    {
      uint8_t* bytes = reinterpret_cast<uint8_t*>(row);
      for (int px = 0; px < pw; px++, bytes += 3)
      {
        bytes[0] = static_cast<uint8_t>(r[px]);
        bytes[1] = static_cast<uint8_t>(g[px]);
        bytes[2] = static_cast<uint8_t>(b[px]);
      }
    }
    else
    {
      const auto e8to5 = [](int c) { return static_cast<uint16_t>(std::min((c + 4) >> 3, 0x1F)); };
      for (int px = 0; px < pw; px++)
        row[px] = static_cast<uint16_t>(e8to5(r[px]) | (e8to5(g[px]) << 5) | (e8to5(b[px]) << 10) | (row[px] & 0x8000));
    }
  }

  // Remember this picture's edges for the next ones.
  Recent& r = s_recent[s_recent_next];
  s_recent_next = (s_recent_next + 1) % RECENT;
  r.valid = true;
  r.depth24 = depth24;
  r.x = x;
  r.y = y;
  r.w = width;
  r.h = height;
  r.pw = pw;
  r.ph = ph;
  for (int c = 0; c < 3; c++)
  {
    r.right[c].resize(static_cast<size_t>(ph) * HALO);
    r.bottom[c].resize(static_cast<size_t>(HALO) * pw);
    for (int py = 0; py < ph; py++)
      for (int i = 0; i < HALO; i++)
        r.right[c][static_cast<size_t>(py) * HALO + i] = At(c, s_ox + pw - HALO + i, s_oy + py);
    for (int i = 0; i < HALO; i++)
      for (int px = 0; px < pw; px++)
        r.bottom[c][static_cast<size_t>(i) * pw + px] = At(c, s_ox + px, s_oy + ph - HALO + i);
  }
  r.q_right.resize(th);
  r.q_bottom.resize(tw);
  for (uint32_t ty = 0; ty < th; ty++)
    r.q_right[ty] = s_qtiles[ty * tw + tw - 1];
  for (uint32_t tx = 0; tx < tw; tx++)
    r.q_bottom[tx] = s_qtiles[(th - 1) * tw + tx];

  s_stats.uploads_filtered++;
  return true;
}

} // namespace MDECDeblock
