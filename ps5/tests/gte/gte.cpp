// gte.cpp LOG: the geometry engine on its own (src/core/gte.cpp is built in here), against a recording
// of a console: every register before and after each command, as ps1-tests' gte-fuzz writes it.
//
// SPDX-FileCopyrightText: 2026 Press5elect
// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../../src/core/gte.cpp"
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

Settings g_settings;
Settings::Settings() = default;
HostInterface* g_host_interface;
namespace CPU {
State g_state;
}
namespace PGXP {
void GTE_PushSXYZ2f(float, float, float, uint32_t) {}
int GTE_NCLIP_valid(uint32_t, uint32_t, uint32_t) { return 0; }
float GTE_NCLIP() { return 0; }
}

// One command as the interpreter runs it (way 0) or as the recompiler does (1).
static bool Run(uint32_t bits, int way, const uint32_t* before, const uint32_t* after, const char* name)
{
  GTE::Reset();
  for (uint32_t i = 0; i < 64; i++)
    GTE::WriteRegister(i, before[i]);
  if (way == 0)
    GTE::ExecuteInstruction(bits);
  else
  {
    TickCount ticks = -1;
    const GTE::InstructionImpl impl = GTE::GetInstructionImpl(bits, &ticks);
    if (!impl || ticks < 0)
      return false;
    impl(GTE::Instruction{bits});
  }
  for (uint32_t i = 0; i < 64; i++)
  {
    const uint32_t got = GTE::ReadRegister(i);
    if (got == after[i])
      continue;
    if (name)
      std::printf("BAD  %s, r[%u]: %08X, console %08X\n", name, i, got, after[i]);
    return false;
  }
  return true;
}

int main(int argc, char** argv)
{
  std::FILE* f = (argc > 1) ? std::fopen(argv[1], "r") : nullptr;
  if (!f)
    return 2;

  // The last commands of the recording are 00h, called 40h there, without their operand bits: it did
  // nothing for them.
  bool unnamed = false;
  uint32_t before[64], after[64], number = 0;
  unsigned tests = 0, wrong = 0;
  std::map<std::string, unsigned> bad;
  char line[256], name[16] = "";
  unsigned command = 0, sf = 0, lm = 0, tx = 0, vx = 0, mx = 0, index, value;
  while (std::fgets(line, sizeof(line), f))
  {
    if (std::strstr(line, "GTE 0x40 ---"))
      unnamed = true;
    if (std::sscanf(line, "Test %u", &number) == 1)
      continue;
    if (std::sscanf(line, "> r[%u] = 0x%x", &index, &value) == 2 && index < 64)
      before[index] = value;
    else if (std::sscanf(line, "GTE 0x%x %15s (sf=%u, lm=%u, tx=%u, vx=%u, mx=%u)", &command, name, &sf, &lm, &tx, &vx,
                         &mx) == 7)
      continue;
    else if (std::sscanf(line, "< r[%u] = 0x%x", &index, &value) == 2 && index < 64)
    {
      after[index] = value;
      if (index != 63)
        continue;

      if (unnamed)
      {
        for (int way = 0; way < 2; way++)
        {
          const bool good = Run(0, way, before, after, nullptr);
          tests++;
          wrong += !good;
          bad["command 00h"] += !good;
        }
        continue;
      }

      const uint32_t bits = (sf << 19) | (mx << 17) | (vx << 15) | (tx << 13) | (lm << 10) | (command & 0x3f);
      // As the interpreter runs it, then as the recompiler does.
      for (int way = 0; way < 2; way++)
      {
        tests++;
        const bool good = Run(bits, way, before, after, (bad[name] < 2) ? name : nullptr);
        bad[name] += !good;
        wrong += !good;
      }
    }
  }
  std::fclose(f);
  // Every command there can be has something to call: the recompiler calls it whatever the game wrote.
  for (uint32_t c = 0; c < 64; c++)
  {
    TickCount ticks = -1;
    if (!GTE::GetInstructionImpl(c, &ticks) || ticks < 0)
      wrong++, bad["nothing to call"]++;
  }
  for (const auto& [n, c] : bad)
    c ? std::printf("%s: %u wrong\n", n.c_str(), c) : 0;
  if (tests == 0)
    return std::puts("no test in the recording"), 2;
  wrong ? std::printf("%u commands, %u wrong\n", tests, wrong) : std::printf("%u commands, all as on the console\n", tests);
  return wrong != 0;
}
