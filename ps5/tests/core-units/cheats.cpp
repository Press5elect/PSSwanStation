// The F6 cheat lines (several conditions, ELSE IF, ELSE): which parts run.
// The emulator's cheats.cpp, on a memory of its own.
//
// SPDX-FileCopyrightText: 2026 Press5elect
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/cheats.h"
#include "core/controller.h"
#include "core/cpu_core.h"
#include "core/system.h"
#include <cstdio>
#include <cstring>

static uint8_t memory[0x200000];

namespace CPU {
bool SafeReadMemoryByte(uint32_t at, uint8_t* value) { *value = memory[at & 0x1fffff]; return true; }
bool SafeReadMemoryHalfWord(uint32_t at, uint16_t* value) { std::memcpy(value, memory + (at & 0x1ffffe), 2); return true; }
bool SafeReadMemoryWord(uint32_t at, uint32_t* value) { std::memcpy(value, memory + (at & 0x1ffffc), 4); return true; }
bool SafeWriteMemoryByte(uint32_t at, uint8_t value) { memory[at & 0x1fffff] = value; return true; }
bool SafeWriteMemoryHalfWord(uint32_t at, uint16_t value) { std::memcpy(memory + (at & 0x1ffffe), &value, 2); return true; }
bool SafeWriteMemoryWord(uint32_t at, uint32_t value) { std::memcpy(memory + (at & 0x1ffffc), &value, 4); return true; }
} // namespace CPU
namespace System {
Controller* GetController(uint32_t) { return nullptr; }
uint32_t GetFrameNumber() { return 1; }
} // namespace System

static int failures;

static uint16_t word(uint32_t at)
{
  uint16_t value;
  std::memcpy(&value, memory + at, 2);
  return value;
}

// The memory is all zeros: a condition "D0002000 0000" holds, "D0002000 0001" does not.
static void run(const char* name, const char* code, uint16_t first, uint16_t second, uint16_t after)
{
  std::memset(memory, 0, sizeof(memory));
  CheatCode cheat;
  cheat.enabled = true;
  if (!CheatList::ParseLibretroCheat(&cheat, code))
  {
    std::printf("  FAIL  %s: not read\n", name);
    failures++;
    return;
  }
  cheat.instructions.shrink_to_fit(); // a read past the end is one past what was allocated
  cheat.Apply();
  const bool ok = word(0x10000) == first && word(0x10010) == second && word(0x10020) == after;
  std::printf("  %s  %s: %04x %04x %04x\n", ok ? "ok  " : "FAIL", name, word(0x10000), word(0x10010), word(0x10020));
  failures += !ok;
}

int main()
{
#define TRUE_ONE "F6000000 1F000001 D0002000 0000 "
#define FALSE_ONE "F6000000 1F000001 D0002000 0001 "
#define ELSE "F6000000 E15E0000 "
#define ELSE_IF_TRUE "F6000000 E15E1F01 D0002000 0000 "
#define ELSE_IF_FALSE "F6000000 E15E1F01 D0002000 0001 "
#define A "80010000 1111 "
#define B "80010010 2222 "
#define C "80010020 3333"
#define END "00000000 FFFF "
  run("true, more after it", TRUE_ONE A END C, 0x1111, 0, 0x3333);
  run("false, more after it", FALSE_ONE A END C, 0, 0, 0x3333);
  run("false, nothing after it", FALSE_ONE A "00000000 FFFF", 0, 0, 0);
  run("false, no separator", FALSE_ONE "80010000 1111", 0, 0, 0);
  run("false, ELSE", FALSE_ONE A ELSE B END C, 0, 0x2222, 0x3333);
  run("false, separator, ELSE", FALSE_ONE A END ELSE B END C, 0, 0x2222, 0x3333);
  run("true, ELSE", TRUE_ONE A ELSE B END C, 0x1111, 0, 0x3333);
  run("true, separator, ELSE", TRUE_ONE A END ELSE B END C, 0x1111, 0, 0x3333);
  run("false, ELSE IF true", FALSE_ONE A END ELSE_IF_TRUE B END C, 0, 0x2222, 0x3333);
  run("false, ELSE IF false", FALSE_ONE A END ELSE_IF_FALSE B END C, 0, 0, 0x3333);
  run("false, ELSE IF false, ELSE", FALSE_ONE A ELSE_IF_FALSE A ELSE B END C, 0, 0x2222, 0x3333);
  run("a code after it that begins with F6", FALSE_ONE A END TRUE_ONE B END C, 0, 0x2222, 0x3333);
  // A condition of one line before a code of several: all of its lines, or none.
#define NO "D0002000 0001 "
#define YES "D0002000 0000 "
  run("one line, false, before a slide", NO "50000210 0000 " A C, 0, 0, 0x3333);
  run("one line, true, before a slide", YES "50000210 0000 " A C, 0x1111, 0x1111, 0x3333);
  run("two, false, before a slide", YES NO "50000210 0000 " A C, 0, 0, 0x3333);
  run("one line, false, before a 53", NO "53000210 00000000 " A C, 0, 0, 0x3333);
  run("one line, false, before an F3", NO "F3010000 00000000 " A C, 0, 0, 0x3333);
  run("one line, false, before an F4", NO "F4010000 00010000 " A A A A C, 0, 0, 0x3333);
  // F4: every place that has the bytes, the ones right behind each other and those at the start of the memory too.
  const auto say = [](const char* what, bool ok) {
    std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what);
    failures += !ok;
  };
  const auto apply = [](CheatCode& cheat, const char* code) {
    cheat = CheatCode();
    cheat.enabled = true;
    CheatList::ParseLibretroCheat(&cheat, code);
    cheat.Apply();
  };
  CheatCode cheat;
  std::memset(memory, 0, sizeof(memory));
  std::memset(memory + 0x20, 0x11, 32);
  std::memset(memory + 0x52, 0x11, 16);
  apply(cheat, "F4000100 00000200 11111111 11111111 11111111 11111111 22222222 22222222 22222222 22222222");
  int found = 0;
  for (int i = 0; i < 0x100; i++)
    found += memory[i] == 0x22;
  say("find and replace: 3 of 3 places", found == 48);
  // 51 and 52: registers.
  std::memset(memory, 0, sizeof(memory));
  CheatList::ResetSharedScratchRegisters();
  apply(cheat, "51050001 000000FF 51030102 00000001 51800002 00010000");
  say("51, 03: 8 bits stay 8 bits", word(0x10000) == 0);
  std::memset(memory, 0, sizeof(memory));
  memory[0x2000] = 5;
  apply(cheat, "51850001 00000005 52350001 00002000 80010000 1111 00000000 FFFF 51850001 00000006 52350001 00002000 "
               "80010010 2222 00000000 FFFF 80010020 3333");
  say("52, 35: less or the same", word(0x10000) == 0x1111 && word(0x10010) == 0 && word(0x10020) == 0x3333);
  std::memset(memory, 0, sizeof(memory));
  apply(cheat, "51850003 12345678 D7000000 03000000 80010000 1111 00000000 FFFF 51800003 00010010");
  say("D7 without a count leaves the register", word(0x10000) == 0x1111 && word(0x10010) == 0x5678);
  // A7: put back when it is switched off, and only what is still as it left it.
  std::memset(memory, 0, sizeof(memory));
  memory[0x3000] = memory[0x3010] = memory[0x3020] = 7;
  apply(cheat, "A7003000 00070009 A7003010 00070009 A6003020 00070009");
  const bool written = word(0x3000) == 9 && word(0x3010) == 9 && word(0x3020) == 9;
  memory[0x3010] = 8;
  CheatList::PutBack();
  say("A7 is put back, A6 is not", written && word(0x3000) == 7 && word(0x3010) == 8 && word(0x3020) == 9);
  return failures != 0;
}
