/* PSSwanStation - rare cases of the processor and registers: an interrupt let in for a moment, a load in
 * flight before lwl/lwr, coprocessors that are switched off, and what registers read back.
 * SPDX-FileCopyrightText: 2026 Press5elect
 * SPDX-License-Identifier: GPL-3.0-or-later */
typedef unsigned int u32;
typedef unsigned short u16;
__attribute__((section(".params"))) const volatile u32 param_seed = 1;
__attribute__((section(".params"))) const volatile u32 param_mode = 0;
#define IO16(a) (*(volatile u16*)(0xBF800000u + (a)))
#define IO32(a) (*(volatile u32*)(0xBF800000u + (a)))
#define RAM32(a) (*(volatile u32*)(0xA0000000u + (a)))
#define COUNT RAM32(0x7F0)
#define CAUSE RAM32(0x7F4)

/* At 80000080h: count, keep CAUSE, take software interrupts back, return (for an interrupt: to where it was;
 * for the others: behind the instruction). */
__asm__(".pushsection .text\n.set push\n.set noreorder\n.set noat\n.globl handler\nhandler:\n"
        "lui $k0,0xA000\nlw $k1,0x7F0($k0)\nnop\naddiu $k1,$k1,1\nsw $k1,0x7F0($k0)\n"
        "mfc0 $k1,$13\nnop\nsw $k1,0x7F4($k0)\nandi $k1,$k1,0x7C\n"
        "mfc0 $k0,$14\nbeqz $k1,1f\nnop\naddiu $k0,$k0,4\n1:\nmtc0 $zero,$13\nnop\njr $k0\n.word 0x42000010\n"
        ".globl handler_end\nhandler_end:\n.set pop\n.popsection\n");
extern const u32 handler[], handler_end[];

#define CODE 0x10000u
static u32 pos;
static void put(u32 word) { RAM32(CODE + pos * 4) = word; pos++; }
static u32 run(u32 a0, u32 a1)
{
  u32 result;
  __asm__ volatile("move $4,%1\n\tmove $5,%2\n\tmove $25,%3\n\tjalr $25\n\tnop\n\tmove %0,$2" : "=r"(result)
                   : "r"(a0), "r"(a1), "r"(0xA0000000u | CODE)
                   : "$2", "$3", "$4", "$5", "$8", "$9", "$10", "$11", "$25", "$31", "memory");
  return result;
}
static void set_sr(u32 v) { __asm__ volatile("mtc0 %0,$12\n\tnop\n\tnop" : : "r"(v)); }

#define MTC0(t, d) (0x40800000u | ((t) << 16) | ((d) << 11))
#define JR_RA 0x03E00008u

void test_main(void)
{
  u32 i, out = 4;
  for (i = 0; handler + i < handler_end; i++)
    RAM32(0x80 + i * 4) = handler[i];
  set_sr(0);
  /* 1: a software interrupt waiting; interrupts on for two instructions, and off again. */
  COUNT = 0;
  pos = 0;
  put(0x34080100u);             /* ori t0,0,100h */
  put(MTC0(8, 13));             /* CAUSE: software interrupt 0 */
  put(0); put(0);
  put(0x34090101u);             /* ori t1,0,101h */
  put(MTC0(9, 12));             /* SR: on */
  put(0); put(0);
  put(MTC0(0, 12));             /* SR: off */
  put(0); put(0);
  put(JR_RA); put(0x34020001u);
  run(0, 0);
  RAM32(out) = COUNT; out += 4;
  /* the same from CAUSE, with interrupts on */
  COUNT = 0;
  pos = 0;
  put(0x34090101u); put(MTC0(9, 12)); put(0); put(0);
  put(0x34080100u); put(MTC0(8, 13)); put(0); put(0);
  put(MTC0(0, 13)); put(0);     /* taken back: too late */
  put(MTC0(0, 12)); put(0);
  put(JR_RA); put(0);
  run(0, 0);
  RAM32(out) = COUNT; out += 4;
  /* 2: jr with lw a0 in its delay slot, to lwl/lwr by a0: the first uses the old a0, the second the new. */
  RAM32(0x600) = 0x11223344u; RAM32(0x610) = 0xA0000620u; RAM32(0x620) = 0x55667788u;
  pos = 0;
  put(0x3C080000u | 0xA001u);   /* lui t0,A001h */
  put(0x35080014u);             /* ori t0,t0,14h */
  put(0x00001021u);             /* v0 = 0 */
  put(0x01000008u);             /* jr t0 */
  put(0x8CA40000u);             /* lw a0,0(a1) */
  put(0x88820000u);             /* 14h: lwl v0,0(a0) */
  put(0x98820001u);             /* lwr v0,1(a0) */
  put(0);
  put(JR_RA); put(0);
  RAM32(out) = run(0xA0000600u, 0xA0000610u); out += 4;
  /* 3: coprocessor instructions, off (an exception, its number in CAUSE) and on (nothing). */
  {
    static const u32 code[4] = {0xE0000000u, 0x44000000u, 0x4C000000u, 0xEC000000u}; /* swc0 cop1 cop3 swc3 */
    static const u32 unit[4] = {0, 1, 3, 3};
    u32 off = 0, on = 0;
    for (i = 0; i < 4; i++)
    {
      pos = 0;
      put(code[i] | (i == 0 || i == 3 ? (4u << 21) : 0)); put(0); put(JR_RA); put(0);
      COUNT = 0; CAUSE = 0;
      set_sr(0);
      run(0xA0000700u, 0);
      off = (off << 8) | (COUNT << 4) | ((((CAUSE >> 2) & 31) == 11) << 3) | (((CAUSE >> 28) & 3) == unit[i]);
      COUNT = 0;
      set_sr(1u << (28 + unit[i]));
      run(0xA0000700u, 0);
      set_sr(0);
      on = (on << 8) | COUNT;
    }
    RAM32(out) = off; out += 4;
    RAM32(out) = on; out += 4;
  }
  /* 4: registers, as a console reads them back. */
  IO16(0x104A) = 0x3F3Fu & ~0x40u; RAM32(out) = IO16(0x104A); out += 4;
  IO16(0x104A) = 0x40; IO16(0x1048) = 0x5678; RAM32(out) = IO16(0x1048); out += 4;
  IO16(0x105A) = 0x1F3Fu; RAM32(out) = IO16(0x105A); out += 4;
  IO16(0x105A) = 0x40; IO16(0x1058) = 0x5678; RAM32(out) = IO16(0x1058); out += 4;
  IO32(0x1824) = 0x80000000u; RAM32(out) = IO32(0x1824); out += 4;
  IO32(0x1814) = 0; RAM32(out) = IO32(0x1814) & 0x7FFFFFFFu; out += 4;
  IO32(0x1814) = 0x10000007u; RAM32(out) = IO32(0x1810); out += 4;
  IO32(0x1814) = 0x10000008u; RAM32(out) = IO32(0x1810); out += 4;
  IO32(0x1810) = 0xE4000000u | (512u << 10) | 5; IO32(0x1814) = 0x10000004u; RAM32(out) = IO32(0x1810); out += 4;
  RAM32(0) = 0xC0FFEE;
  for (;;) ;
}
