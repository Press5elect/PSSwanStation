// A sector of 8-bit XA sound (psx-spx, "XA-ADPCM Header Bytes"): each byte is
// the top of a 16-bit sample. The emulator's cd_xa.cpp.
//
// SPDX-FileCopyrightText: 2026 Press5elect
// SPDX-License-Identifier: GPL-3.0-or-later
#include "common/cd_xa.h"
#include <cstdio>
#include <vector>

static uint8_t value(int chunk, int word, int block)
{
  return static_cast<uint8_t>(chunk * 7 + word * 4 + block * 50);
}

int main()
{
  std::vector<uint8_t> sector(2352);
  sector[15] = 2;
  sector[18] = sector[22] = 0x64; // sound, form 2, real time
  sector[19] = sector[23] = 0x10; // 8 bits, one channel, 37800 Hz
  for (int chunk = 0; chunk < 18; chunk++)
  {
    uint8_t* at = &sector[24 + chunk * 128];
    for (int i = 0; i < 16; i++)
      at[i] = 2; // no filter, shifted right by 2
    for (int word = 0; word < 28; word++)
      for (int block = 0; block < 4; block++)
        at[16 + word * 4 + block] = value(chunk, word, block);
  }
  std::vector<int16_t> samples(4032 * 2);
  int32_t last[4] = {};
  CDXA::DecodeADPCMSector(sector.data(), samples.data(), last);
  int wrong = 0;
  for (int chunk = 0; chunk < 18; chunk++)
    for (int block = 0; block < 4; block++)
      for (int word = 0; word < 28; word++)
        wrong += samples[chunk * 112 + block * 28 + word] != (static_cast<int8_t>(value(chunk, word, block)) * 256) >> 2;
  std::printf("  %s  8-bit XA sound: %d of 2016 samples wrong\n", wrong ? "FAIL" : "ok  ", wrong);
  return wrong != 0;
}
