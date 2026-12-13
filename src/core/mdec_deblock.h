// PSSwanStation - MDEC deblocking: smooths the 8x8 block edges of movie
// pictures the MDEC decoded, where they reach video memory.
//
// SPDX-FileCopyrightText: 2026 Press5elect
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The MDEC writes its pictures to main RAM; the game then copies them to
// video memory itself (GP0 A0), usually a 16-pixel-wide column at a time.
// The decode is left exactly as it is. Each colour macroblock the MDEC puts
// out (15-bit or 24-bit) is remembered by a hash of its bytes, with its
// quantizer scale. When a copy to video memory is made only of such
// macroblocks, on a 16x16 grid from its corner, it is a movie picture: only
// then are its block edges filtered, in the copy, before it reaches video
// memory. Anything else (textures, pictures the game drew, a movie the game
// changed after decoding) is never touched.
#pragma once
#include <cstdint>

namespace MDECDeblock {

struct Config
{
  bool enabled = false;
  uint8_t strength = 1;      // 0 low, 1 medium, 2 high
  bool adaptive = true;      // thresholds follow each macroblock's quantizer scale
  bool chroma_aware = true;  // edges inside a macroblock filtered in brightness only
};

void SetConfig(const Config& config);
const Config& GetConfig();

// Whether anything is to be done (the MDEC and the GPU ask before any work).
bool IsEnabled();

// Forgets what was seen (system reset, state loaded).
void Reset();

// A colour macroblock as the MDEC put it out: 128 words at 15-bit, 192 at 24-bit.
void NoteMacroblock(const uint32_t* words, uint32_t word_count, bool depth24, uint8_t qscale);

// A copy to video memory of width x height halfwords at x, y. Returns true
// when it was a movie picture and its edges were filtered in place.
bool FilterUpload(uint16_t* data, uint32_t x, uint32_t y, uint32_t width, uint32_t height);

// Counters for the log and the tests.
struct Stats
{
  uint64_t macroblocks_noted = 0;
  uint64_t uploads_filtered = 0;
  uint64_t uploads_skipped = 0;  // a first tile matched but not every tile did
  uint64_t edges_filtered = 0;   // line segments changed
};
const Stats& GetStats();

} // namespace MDECDeblock
