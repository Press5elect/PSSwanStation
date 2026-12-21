// PSSwanStation - the texpage hash finder's state (gpu_hw_texpage_finder.cpp).
//
// SPDX-FileCopyrightText: 2026 Press5elect
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "common/timer.h"
#include "gpu_hw.h"
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

struct GPU_HW::TexpageFinderState
{
  uint32_t generation = 0;
  // By depth: [0] 4 bits, [1] 8 bits.
  std::unordered_set<uint64_t> texture_hashes[2], palette_hashes[2];
  std::vector<std::pair<uint32_t, uint32_t>> source_sizes[2];   // as named
  std::vector<std::pair<uint32_t, uint32_t>> palette_ranges[2]; // first, last
  std::vector<uint32_t> names[2];                               // indices into the pack's names, by depth
  // A page (depth, place) or palette (depth, place) and the newest tile
  // epoch it was looked at for; contents already looked at, by their XXH3.
  std::unordered_map<uint64_t, uint32_t> page_epoch, palette_epoch;
  std::unordered_set<uint64_t> contents_seen, palettes_seen;
  // What matched (once each), and how often each way of hashing matched.
  std::unordered_set<uint64_t> textures_found, palettes_found, reported;
  std::unordered_map<std::string, uint32_t> found_by;
  uint32_t pages = 0, palettes = 0, uploads = 0, sweeps = 0, lines = 0, unmatched_logged = 0, unmatched = 0;
  // The raw capture (TextureReplacements::WriteTexpageFinderCapture): files written.
  uint32_t captured_pages = 0, captured_palettes = 0;
  bool capture_said = false;
  Common::Timer::Value last_count = 0;
  std::string Summary() const;
  ~TexpageFinderState();
  bool changed = false;
  Common::Timer::Value window_start = 0, last_summary = 0;
  uint32_t window_pages = 0, window_sweeps = 0;
};
