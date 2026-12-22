/* The root counters, the CPU's multiplier and divider, timed on the core, run in place of the BIOS.
 *
 * What is expected is psx-spx's: "Timers" (Reset and Wrap) and "CPU Specifications" (the multiply and divide
 * opcodes' execution time). Timed code is written to RAM and runs from the instruction cache, a cycle for each
 * instruction. The checks are in tests/check_timing.py.
 *
 * SPDX-FileCopyrightText: 2026 Press5elect
 * SPDX-License-Identifier: GPL-3.0-or-later */
typedef unsigned int u32;

__attribute__((section(".params"))) const volatile u32 param_seed = 1;
__attribute__((section(".params"))) const volatile u32 param_mode = 0;

#define IO32(a) (*(volatile u32*)(0xBF800000u + (a)))
#define RAM32(a) (*(volatile u32*)(0xA0000000u + (a)))
#define COUNT(n) IO32(0x1100u + (n) * 16)
#define MODE(n) IO32(0x1104u + (n) * 16)
#define TARGET(n) IO32(0x1108u + (n) * 16)
#define I_STAT IO32(0x1070)

#define CODE 0x10000u

enum { ZERO = 0, V0 = 2, A0 = 4, T0 = 8, T1 = 9, T2 = 10, T3 = 11, T4 = 12, RA = 31 };
#define MFHI(d) (((u32)(d) << 11) | 0x10)
#define MFLO(d) (((u32)(d) << 11) | 0x12)
#define ALU3(s, t, f) (((u32)(s) << 21) | ((u32)(t) << 16) | (f))
#define LUI(t, i) (0x3C000000u | ((u32)(t) << 16) | ((i) & 0xFFFF))
#define ORI(t, s, i) (0x34000000u | ((u32)(s) << 21) | ((u32)(t) << 16) | ((i) & 0xFFFF))
#define LW(t, o, b) (0x8C000000u | ((u32)(b) << 21) | ((u32)(t) << 16) | ((o) & 0xFFFF))
#define SW(t, o, b) (0xAC000000u | ((u32)(b) << 21) | ((u32)(t) << 16) | ((o) & 0xFFFF))
#define JR_RA 0x03E00008u

static u32 pos;
static void put(u32 word) { RAM32(CODE + pos * 4) = word; pos++; }

/* A store to a cache address (0 included), out of the compiler's sight. */
static inline void store_zero(u32 address)
{
  __asm__ volatile("sw $zero, 0(%0)" : : "r"(address) : "memory");
}

static inline void set_sr(u32 v)
{
  __asm__ volatile("mtc0 %0, $12\n\tnop\n\tnop" : : "r"(v));
}

/* The BIOS's flush (psx-spx, Memory Control, BCC): the tags cleared with the
 * cache isolated and TAG set, then every code word. Runs from the ROM, which
 * is never cached. */
static void flush_icache(void)
{
  volatile u32* const bcc = (volatile u32*)0xFFFE0130u;
  *bcc = 0x804u; /* TAG | IS1 */
  set_sr(0x10000u); /* IsC */
  for (u32 i = 0; i < 0x1000u; i += 16)
    store_zero(i);
  set_sr(0);
  *bcc = 0x800u; /* IS1 */
  set_sr(0x10000u);
  for (u32 i = 0; i < 0x1000u; i += 4)
    store_zero(i);
  set_sr(0);
  *bcc = 0x0001E988u; /* as the BIOS leaves it */
}

/* Counter 2 around `op`, `between` instructions, `read`; the second call is timed, all of it in the cache.
 * A branch in between ends the recompiler's block there. */
__attribute__((noinline)) static u32 timed(u32 op, u32 rs, u32 rt, u32 between, u32 read, u32 branch)
{
  u32 (*const call)(void) = (u32 (*)(void))(0x80000000u | CODE);
  pos = 0;
  put(LUI(T0, rs >> 16)); put(ORI(T0, T0, rs));
  put(LUI(T1, rt >> 16)); put(ORI(T1, T1, rt));
  put(LUI(T2, 0xBF80)); put(ORI(T2, T2, 0x1120));
  put(0);
  put(SW(ZERO, 4, T2)); /* mode: the system clock, counting from 0 */
  put(op);
  if (branch) { put(0x10000001u); put(0); } /* b to the next but one */
  for (u32 i = 0; i < between; i++) put(0);
  put(read);
  put(LW(V0, 0, T2));
  put(0);
  put(JR_RA); put(0);
  flush_icache();
  (void)call();
  (void)call();
  return call() & 0xFFFF;
}

/* Counter 2 read back to back, with a target it goes back to 0 at. */
__attribute__((noinline)) static void steps(u32 target, u32 out, u32 write_count)
{
  u32 (*const call)(void) = (u32 (*)(void))(0x80000000u | CODE);
  /* one read for each delay, as reads take cycles of their own */
  for (u32 delay = 0; delay < 24; delay++)
  {
    pos = 0;
    put(LUI(T2, 0xBF80)); put(ORI(T2, T2, 0x1120));
    put(ORI(T3, ZERO, target)); put(ORI(T4, ZERO, 8)); put(SW(T3, 8, T2));
    put(ORI(T3, ZERO, write_count));
    if (write_count) { put(SW(T4, 4, T2)); put(SW(T3, 0, T2)); }
    else { put(0); put(SW(T4, 4, T2)); }
    for (u32 i = 0; i < delay; i++) put(0);
    put(LW(V0, 0, T2));
    put(0);
    put(JR_RA); put(0);
    flush_icache();
    (void)call();
    (void)call();
    RAM32(out + delay * 4) = call() & 0xFFFF;
  }
}

/* How often counter `n` asks for its interrupt while counter `ref` counts lines. */
static u32 interrupts(u32 n, u32 mode, u32 target, u32 lines, u32 touch)
{
  u32 count = 0, last = 0, passed = 0;
  MODE(1) = 0x100; /* lines */
  TARGET(n) = target;
  MODE(n) = mode;
  I_STAT = ~(1u << (4 + n));
  while (passed < lines)
  {
    const u32 now = COUNT(1) & 0xFFFF;
    passed += (now - last) & 0xFFFF;
    last = now;
    if (touch) (void)COUNT(n);
    if (I_STAT & (1u << (4 + n))) { I_STAT = ~(1u << (4 + n)); count++; }
  }
  return count;
}

static const u32 operands[8] = {0x7FF, 0x800, 0xFFFFF, 0x100000, 0x7FFFFFFF, 0xFFFFF800, 0xFFF00000, 0x80000000};

void test_main(void)
{
  u32 out = 0x1000;
  for (u32 i = 0; i < 0x400; i++) RAM32(0x1000 + i * 4) = 0;

  /* 0x1000: 4 rows of 8 operands: mult, multu; no operation at all; then with the branch */
  for (u32 r = 0; r < 4; r++)
    for (u32 i = 0; i < 8; i++, out += 4)
      RAM32(out) = timed(ALU3(T0, T1, (r & 1) ? 0x19 : 0x18), operands[i], 0x12345678u, 0, MFLO(V0 + 1), r >> 1);
  /* 0x1080: div, divu, at 0, 10, 35, 36, 40 instructions; 0x10A8 the same with mfhi and the branch */
  static const u32 gaps[5] = {0, 10, 35, 36, 40};
  for (u32 r = 0; r < 4; r++)
    for (u32 i = 0; i < 5; i++, out += 4)
      RAM32(out) = timed(ALU3(T0, T1, (r & 1) ? 0x1B : 0x1A), 1000, 7, gaps[i], (r >> 1) ? MFHI(V0 + 1) : MFLO(V0 + 1), r >> 1);
  /* 0x10D0: mult of 0x123 (6 cycles) at 0..9 instructions */
  for (u32 i = 0; i < 10; i++, out += 4)
    RAM32(out) = timed(ALU3(T0, T1, 0x19), 0x123, 0x12345678u, i, MFLO(V0 + 1), 0);
  /* 0x10F8: a nop for the operation, without and with the branch */
  RAM32(out) = timed(0, 1, 1, 0, MFLO(V0 + 1), 0); out += 4;
  RAM32(out) = timed(0, 1, 1, 0, MFLO(V0 + 1), 1); out += 4;

  steps(1, 0x1200, 0);
  steps(5, 0x1260, 0);
  steps(9, 0x12C0, 4);

  /* A free counter's period: read once, wait for whole turns of it, by lines (3413 video cycles, 2172.6 of the
   * CPU's): done by counting interrupts instead, which adds up over turns. */
  RAM32(0x1400) = interrupts(2, 0x58, 5000, 2000, 0);  /* back to 0 at 5000 */
  RAM32(0x1404) = interrupts(2, 0x50, 0, 2000, 0);     /* target 0: once a turn */
  RAM32(0x1408) = interrupts(2, 0x50, 0, 2000, 1);     /* the same, its count read all the time */
  RAM32(0x140C) = interrupts(2, 0x60, 1000, 2000, 1);  /* at FFFFh */

  /* The free period itself: the count read, 40 interrupts at one value, against counter 0 on the same clock with
   * its own turns: both start together, the second goes back to 0 at 0x7FFE (a period of 0x8000 with the two
   * cycles it stays there), so the difference between them stays as it is when a free turn is 0x10000. */
  TARGET(0) = 0x7FFE;
  MODE(0) = 0x08;
  MODE(2) = 0;
  for (u32 k = 0, n = 0; k < 2; k++)
  {
    u32 last = 0, turns = 0;
    const u32 want = k ? 64 : 1;
    while (turns < want)
    {
      const u32 now = COUNT(2) & 0xFFFF;
      if (now < last) turns++;
      last = now;
    }
    const u32 a = COUNT(0) & 0xFFFF, b = COUNT(2) & 0xFFFF;
    RAM32(0x1500 + n * 4) = (b - a) & 0x7FFF;
    n++;
  }
  RAM32(0) = 0xC0FFEEu;
  for (;;)
    ;
}
