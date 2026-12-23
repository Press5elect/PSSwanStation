// PGXP's arithmetic on its own: src/core/pgxp.cpp is built in here.
//
// With whole numbers there is no fraction to keep, so what PGXP works out for an instruction must be
// what the CPU works out. With fractions the result must be near the exact one.
//
// SPDX-FileCopyrightText: 2026 Press5elect
// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../../src/core/pgxp.cpp"
#include <cstdio>
#include <functional>
#include <random>
#include <vector>

Settings g_settings;
Settings::Settings() = default;
namespace Bus { uint32_t g_ram_mask = RAM_2MB_MASK; }

using namespace PGXP;

static uint32_t Instr(uint32_t s, uint32_t t, uint32_t d, uint32_t shamt = 0)
{
  return (s << 21) | (t << 16) | (d << 11) | (shamt << 6);
}

static PGXP_value Whole(uint32_t v)
{
  PGXP_value p{};
  p.x = static_cast<int16_t>(v);
  p.y = static_cast<int16_t>(v >> 16);
  p.flags = VALID_01;
  p.value = v;
  return p;
}

static bool Is(const PGXP_value& p, uint32_t v)
{
  if (p.value != v)
    return false;
  if ((p.flags & VALID_01) != VALID_01)
    return true; // the CPU's own value is used
  return p.x == static_cast<float>(static_cast<int16_t>(v)) && p.y == static_cast<float>(static_cast<int16_t>(v >> 16));
}

static int s_wrong = 0;

struct Op
{
  const char* name;
  std::function<uint32_t(uint32_t, uint32_t, uint32_t)> run; // runs PGXP on r1, r2 to r3; the CPU's result
  bool immediate;
};

static void Report(const char* name, uint32_t bad, uint32_t total, const char* first)
{
  if (bad)
    s_wrong++;
  std::printf("%-4s %-34s %u of %u wrong%s%s\n", bad ? "BAD" : "ok", name, bad, total, bad ? ", first " : "", bad ? first : "");
}

int main()
{
  Initialize();
  std::mt19937 rng(1);
  const uint32_t edge[] = {0, 1, 2, 5, 0x7F, 0x80, 0xFF, 0x100, 0x7FFF, 0x8000, 0x8001, 0xFFFF, 0x10000, 0x10001, 0x18000,
                           0x7FFFFFFF, 0x80000000, 0x80000001, 0xFFFF0000, 0xFFFF7FFF, 0xFFFF8000, 0xFFFFFFFE, 0xFFFFFFFF,
                           0x00800080, 0x01400078, 0xFF38FFC4};
  const auto S = [](uint32_t v) { return static_cast<int32_t>(v); };
  const auto SX = [](uint32_t v) { return static_cast<uint32_t>(static_cast<int32_t>(static_cast<int16_t>(v))); };

#define R3(call, native) [&](uint32_t a, uint32_t b, uint32_t im) -> uint32_t { (void)a; (void)b; (void)im; call; return native; }
#define IM(im) (Instr(1, 3, 0) | (im))
  const std::vector<Op> ops = {
    {"add", R3(CPU_ADD(Instr(1, 2, 3), a, b), a + b), false},
    {"sub", R3(CPU_SUB(Instr(1, 2, 3), a, b), a - b), false},
    {"and", R3(CPU_AND_(Instr(1, 2, 3), a, b), a & b), false},
    {"or", R3(CPU_OR_(Instr(1, 2, 3), a, b), a | b), false},
    {"xor", R3(CPU_XOR_(Instr(1, 2, 3), a, b), a ^ b), false},
    {"nor", R3(CPU_NOR(Instr(1, 2, 3), a, b), ~(a | b)), false},
    {"slt", R3(CPU_SLT(Instr(1, 2, 3), a, b), S(a) < S(b)), false},
    {"sltu", R3(CPU_SLTU(Instr(1, 2, 3), a, b), a < b), false},
    {"sllv", R3(CPU_SLLV(Instr(2, 1, 3), a, b), a << (b & 31)), false},
    {"sll", R3(CPU_SLL(Instr(0, 1, 3, b & 31), a), a << (b & 31)), false},
    {"mult, low", R3(CPU_MULT(Instr(1, 2, 0), a, b); CPU_reg[3] = CPU_Lo, a * b), false},
    {"mult, high", R3(CPU_MULT(Instr(1, 2, 0), a, b); CPU_reg[3] = CPU_Hi, uint32_t((int64_t(S(a)) * S(b)) >> 32)), false},
    {"multu, low", R3(CPU_MULTU(Instr(1, 2, 0), a, b); CPU_reg[3] = CPU_Lo, a * b), false},
    {"multu, high", R3(CPU_MULTU(Instr(1, 2, 0), a, b); CPU_reg[3] = CPU_Hi, uint32_t((uint64_t(a) * b) >> 32)), false},
    {"div, remainder",
     R3(CPU_DIV(Instr(1, 2, 0), a, b); CPU_reg[3] = CPU_Hi,
        b == 0 ? a : (a == 0x80000000u && b == ~0u) ? 0u : uint32_t(S(a) % S(b))), false},
    {"divu, remainder", R3(CPU_DIVU(Instr(1, 2, 0), a, b); CPU_reg[3] = CPU_Hi, b == 0 ? a : a % b), false},
    {"addi", R3(CPU_ADDI(IM(im), a), a + SX(im)), true},
    {"andi", R3(CPU_ANDI(IM(im), a), a & im), true},
    {"ori", R3(CPU_ORI(IM(im), a), a | im), true},
    {"xori", R3(CPU_XORI(IM(im), a), a ^ im), true},
    {"slti", R3(CPU_SLTI(IM(im), a), S(a) < S(SX(im))), true},
    {"sltiu", R3(CPU_SLTIU(IM(im), a), a < SX(im)), true},
    {"lui", R3(CPU_LUI(IM(im)), im << 16), true},
  };

  const auto Pick = [&]() -> uint32_t {
    switch (rng() % 4)
    {
      case 0: return edge[rng() % std::size(edge)];
      case 1: return static_cast<uint32_t>(static_cast<int32_t>(rng() % 4096) - 2048);
      case 2: return rng() >> (rng() % 32);
      default: return rng();
    }
  };

  std::printf("Whole numbers: PGXP's result against the CPU's\n");
  for (const Op& op : ops)
  {
    uint32_t bad = 0, total = 0;
    char first[160] = {};
    for (int i = 0; i < 40000; i++)
    {
      const uint32_t a = Pick(), b = Pick(), im = Pick() & 0xFFFF;
      CPU_reg[1] = Whole(a);
      CPU_reg[2] = Whole(b);
      CPU_reg[3] = PGXP_value{};
      const uint32_t want = op.run(a, b, im);
      total++;
      if (!Is(CPU_reg[3], want))
      {
        if (bad++ == 0)
          std::snprintf(first, sizeof(first), "%08X, %08X: %08X, PGXP %08X (%g, %g)", a, op.immediate ? im : b, want,
                        CPU_reg[3].value, CPU_reg[3].x, CPU_reg[3].y);
      }
    }
    Report(op.name, bad, total, first);
  }

  // Quotients and right shifts keep a fraction: compared with the exact result.
  struct Exact { const char* name; std::function<double(uint32_t, uint32_t)> run; bool in_lo; };
  const std::vector<Exact> exact = {
    {"div, quotient", [&](uint32_t a, uint32_t b) { CPU_DIV(Instr(1, 2, 0), a, b);
       return b == 0 ? (S(a) >= 0 ? -1.0 : 1.0) : double(S(a)) / S(b); }, true},
    {"divu, quotient", [&](uint32_t a, uint32_t b) { CPU_DIVU(Instr(1, 2, 0), a, b);
       return b == 0 ? -1.0 : double(a) / b; }, true},
    {"srl", [&](uint32_t a, uint32_t b) { CPU_SRL(Instr(0, 1, 3, b & 31), a); return double(a) / (1u << (b & 31)); }, false},
    {"sra", [&](uint32_t a, uint32_t b) { CPU_SRA(Instr(0, 1, 3, b & 31), a); return double(S(a)) / (1u << (b & 31)); }, false},
    {"srlv", [&](uint32_t a, uint32_t b) { CPU_SRLV(Instr(2, 1, 3), a, b); return double(a) / (1u << (b & 31)); }, false},
    {"srav", [&](uint32_t a, uint32_t b) { CPU_SRAV(Instr(2, 1, 3), a, b); return double(S(a)) / (1u << (b & 31)); }, false},
  };
  for (const Exact& op : exact)
  {
    uint32_t bad = 0, total = 0;
    char first[160] = {};
    for (int i = 0; i < 40000; i++)
    {
      const uint32_t a = Pick(), b = Pick();
      CPU_reg[1] = Whole(a);
      CPU_reg[2] = Whole(b);
      const double want = op.run(a, b);
      const PGXP_value got = op.in_lo ? CPU_Lo : CPU_reg[3];
      total++;
      if ((got.flags & VALID_01) != VALID_01)
        continue;
      const double off = std::remainder(got.y * 65536.0 + f16Unsign(got.x) - want, 4294967296.0);
      if (!(std::fabs(off) < 1.01) || std::floor(got.y) != got.y)
      {
        if (bad++ == 0)
          std::snprintf(first, sizeof(first), "%08X, %08X: %.3f, PGXP (%g, %g)", a, b, want, got.x, got.y);
      }
    }
    Report(op.name, bad, total, first);
  }

  std::printf("A vertex's own path\n");
  const auto Check = [](const char* what, bool good) {
    std::printf("%-4s %s\n", good ? "ok" : "BAD", what);
    s_wrong += !good;
  };
  const uint32_t sxy = 0x00500064; // 80, 100
  const auto Vertex = [&](float fx, float fy) { GTE_PushSXYZ2f(100 + fx, 80 + fy, 1000, sxy); };
  const auto Got = [&](uint32_t addr, uint32_t v, float x, float y, bool with_z) {
    float ox, oy, ow;
    const bool w = GetPreciseVertex(addr, v, static_cast<int16_t>(v), static_cast<int16_t>(v >> 16), 0, 0, &ox, &oy, &ow);
    return std::fabs(ox - x) < 0.01f && std::fabs(oy - y) < 0.01f && w == with_z;
  };
  g_settings.gpu_pgxp_tolerance = -1;

  Vertex(0.25f, 0.5f);
  CPU_SWC2(Instr(0, 14, 0), sxy, 0x80001000);
  Check("the GTE's last vertex, stored", Got(0x1000, sxy, 100.25f, 80.5f, true));
  Vertex(0.25f, 0.5f);
  CPU_SWC2(Instr(0, 15, 0), sxy, 0x80001010);
  Check("the same read as register 15", Got(0x1010, sxy, 100.25f, 80.5f, true));
  Vertex(0.25f, 0.5f);
  CPU_MFC2(Instr(0, 3, 14), sxy, sxy);
  CPU_SW(Instr(0, 3, 0), sxy, 0x80001020);
  Check("the same through a CPU register", Got(0x1020, sxy, 100.25f, 80.5f, true));
  Check("read from another mirror", Got(0x201020, sxy, 100.25f, 80.5f, true));

  Vertex(0.25f, 0.5f);
  CPU_SWC2(Instr(0, 14, 0), sxy, 0x80001030);
  CPU_LHx((0x21u << 26) | Instr(0, 3, 0), 100, 0x80001030);
  CPU_LHx((0x21u << 26) | Instr(0, 4, 0), 80, 0x80001032);
  CPU_SH(Instr(0, 3, 0), 100, 0x80001040);
  CPU_SH(Instr(0, 4, 0), 80, 0x80001042);
  Check("copied by halves", Got(0x1040, sxy, 100.25f, 80.5f, true));

  // y << 16 | (x & 0xFFFF)
  CPU_SLL(Instr(0, 4, 5, 16), 80);
  CPU_ANDI(Instr(3, 6, 0) | 0xFFFF, 100);
  CPU_OR_(Instr(5, 6, 7), 80u << 16, 100);
  CPU_SW(Instr(0, 7, 0), sxy, 0x80001050);
  Check("packed from two halves", Got(0x1050, sxy, 100.25f, 80.5f, true));

  // Fixed point: 100.25 held as 12 bits of fraction, and brought back.
  const auto Put = [](uint32_t reg, float x, float y, uint32_t v) {
    CPU_reg[reg] = PGXP_value{};
    CPU_reg[reg].x = x;
    CPU_reg[reg].y = y;
    CPU_reg[reg].flags = VALID_01;
    CPU_reg[reg].value = v;
  };
  const auto Near = [](uint32_t reg, float x, float y) {
    const PGXP_value& p = CPU_reg[reg];
    return (p.flags & VALID_01) == VALID_01 && std::fabs(p.x - x) < 0.01f && std::fabs(p.y - y) < 0.01f;
  };
  Put(1, 100.25f, 0, 100);
  CPU_SLL(Instr(0, 1, 3, 16), 100);
  CPU_SRA(Instr(0, 3, 4, 4), 100u << 16);
  CPU_SRA(Instr(0, 4, 5, 12), 100u << 12);
  Check("a fraction through sll 16, sra 4, sra 12", Near(5, 100.25f, 0));

  Put(1, 100.5f, 80.5f, sxy);
  CPU_SRL(Instr(0, 1, 3, 1), sxy);
  Check("two coordinates halved at once", Near(3, 50.25f, 40.25f));

  Put(1, 99.75f, 0, 100);
  CPU_reg[2] = Whole(50);
  CPU_DIV(Instr(1, 2, 0), 100, 50);
  CPU_MFHI(Instr(0, 0, 3), 0);
  Check("the remainder at a whole quotient", Near(3, -0.25f, -1));
  CPU_DIV(Instr(1, 2, 0), 100, 0);
  CPU_MFHI(Instr(0, 0, 3), 100);
  Check("the remainder of a division by 0", Near(3, 100, 0));

  Put(1, 5.5f, 0, 5);
  CPU_MTLO(Instr(1, 0, 0), 5);
  CPU_MFLO(Instr(0, 0, 3), 5);
  Check("written to LO and read back", Near(3, 5.5f, 0));

  Vertex(0.25f, 0.5f);
  CPU_MFC2(Instr(0, 3, 14), sxy, sxy);
  CPU_reg[0] = PGXP_value{};
  CPU_ADD(Instr(0, 3, 4), 0, sxy);
  CPU_SW(Instr(0, 4, 0), sxy, 0x80001060);
  Check("moved with addu, 0 first", Got(0x1060, sxy, 100.25f, 80.5f, true));

  Mem[0x1070 >> 2] = Whole(0xFFFBFFFB);
  CPU_LHx((0x25u << 26) | Instr(0, 3, 0), 0xFFFB, 0x80001070);
  Check("an unsigned half", Is(CPU_reg[3], 0xFFFB));
  CPU_LHx((0x21u << 26) | Instr(0, 3, 0), 0xFFFFFFFB, 0x80001070);
  Check("a signed half", Is(CPU_reg[3], 0xFFFFFFFB));

  // The carry between the halves is the CPU's: an X just below 0 has not passed 0 yet.
  Put(1, -0.5f, 10, 0x000AFFFF);
  CPU_reg[2] = Whole(0x00050000);
  CPU_ADD(Instr(1, 2, 3), 0x000AFFFF, 0x00050000);
  Check("add with an X between -1 and 0", Near(3, -0.5f, 15));
  CPU_ADDI(Instr(1, 3, 0) | 0, 0x000AFFFF);
  Check("addi of 0 to it", Near(3, -0.5f, 10));
  Put(1, -5.5f, 10, 0x000AFFFA);
  CPU_ADDI(Instr(1, 3, 0) | 5, 0x000AFFFA);
  Check("addi 5 to an X of -5.5", Near(3, -0.5f, 10));
  Put(1, 0.5f, 32766.5f, 0x7FFE0000);
  CPU_reg[2] = Whole(0x00010000);
  CPU_ADD(Instr(1, 2, 3), 0x7FFE0000, 0x00010000);
  Check("add that stays below 32768", Near(3, 0.5f, 32767.5f));
  Put(1, 5.25f, 0, 5);
  CPU_ANDI(Instr(1, 3, 0) | 0x7FF, 5);
  Check("a mask that changes no bit", Near(3, 5.25f, 0));
  CPU_ANDI(Instr(1, 3, 0) | 0x3, 5);
  Check("and one that does", Near(3, 1, 0));

  // The depth belongs to the halves that brought it.
  const auto half = [&](float x, uint32_t value, bool depth, uint32_t addr) {
    Put(5, x, 0, value);
    CPU_reg[5].z = 7;
    CPU_reg[5].flags = depth ? VALID_012 : VALID_01;
    CPU_SH(Instr(0, 5, 0), static_cast<uint16_t>(value), addr);
  };
  const auto depth = [&](uint32_t addr) { return (Mem[(addr & 0x1FFFFF) >> 2].flags & VALID_2) != 0; };
  Vertex(0.25f, 0.5f);
  CPU_MFC2(Instr(0, 3, 14), sxy, sxy);
  CPU_SW(Instr(0, 3, 0), sxy, 0x80001080);
  half(1.5f, 1, false, 0x80001080);
  Check("one half without depth over a vertex: the depth stays", depth(0x1080));
  half(2.5f, 2, false, 0x80001082);
  Check("both halves: it is gone", !depth(0x1080));
  half(1.5f, 1, true, 0x80001080);
  Check("a half with depth brings it back", depth(0x1080));
  CPU_SW(Instr(0, 3, 0), sxy, 0x80001080);
  CPU_SB(Instr(0, 5, 0), 0x12, 0x80001083);
  CPU_LHx((0x21u << 26) | Instr(0, 4, 0), 100, 0x80001080);
  Check("a byte into the upper half leaves the lower precise", CPU_reg[4].x == 100.25f && (CPU_reg[4].flags & VALID_0) != 0);
  CPU_LHx((0x21u << 26) | Instr(0, 4, 0), 0x1250, 0x80001082);
  Check("and the upper is not", (CPU_reg[4].flags & VALID_0) == 0);

  // The vertex cache holds every place the GTE can give, and no other.
  PGXP_value corner = PGXP_value_zero;
  if (!vertexCache)
    vertexCache = static_cast<PGXP_value*>(std::calloc(VERTEX_CACHE_SIZE, sizeof(PGXP_value)));
  for (int x : {-1024, 1023})
    for (int y : {-1024, 1023})
    {
      corner.x = static_cast<float>(x);
      corner.y = static_cast<float>(y);
      PGXP_CacheVertex(static_cast<int16_t>(x), static_cast<int16_t>(y), corner);
    }
  bool corners = PGXP_GetCachedVertex(1024, 0) == nullptr && PGXP_GetCachedVertex(0, -1025) == nullptr;
  for (int x : {-1024, 1023})
    for (int y : {-1024, 1023})
      corners &= PGXP_GetCachedVertex(static_cast<short>(x), static_cast<short>(y))->x == x &&
                 PGXP_GetCachedVertex(static_cast<short>(x), static_cast<short>(y))->y == y;
  Check("the vertex cache's corners", corners);

  std::printf(s_wrong ? "%d wrong\n" : "all as the CPU's\n", s_wrong);
  return s_wrong != 0;
}
