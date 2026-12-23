/* PSSwanStation - grey (4 and 8-bit) MDEC blocks, each of one brightness, by DMA of 32 words and by hand;
 * the status after a table; KON read back.  RAM[4..16]: words that were not what they should be.
 * SPDX-FileCopyrightText: 2026 Press5elect
 * SPDX-License-Identifier: GPL-3.0-or-later */
typedef unsigned int u32; typedef unsigned short u16; typedef unsigned char u8;
__attribute__((section(".params"))) const volatile u32 param_seed = 1;
__attribute__((section(".params"))) const volatile u32 param_mode = 0;
#define IO32(a) (*(volatile u32*)(0xBF800000u + (a)))
#define IO16(a) (*(volatile u16*)(0xBF800000u + (a)))
#define RAM32(a) (*(volatile u32*)(0xA0000000u + (a)))
#define RAM16(a) (*(volatile u16*)(0xA0000000u + (a)))
#define BLOCKS 32
static u32 run(u32 depth, u32 by_hand)
{
  u32 per = depth ? 16 : 8, words = BLOCKS * per, i, wrong = 0, guard;
  for (i = 0; i < BLOCKS; i++)
  {
    /* scale 1, DC only: brightness 128 + DC * 2 / 8 */
    RAM16(0x100000 + i * 4) = 0x0400 | (((i << 3) * 4 - 512) & 0x3FF);
    RAM16(0x100002 + i * 4) = 0xFE00;
  }
  for (i = 0; i < words; i++) RAM32(0x140000 + i * 4) = 0x12345678;
  IO32(0x1824) = 0x80000000u;
  IO32(0x1820) = 0x40000000u;
  for (i = 0; i < 16; i++) IO32(0x1820) = 0x02020202u;
  RAM32(20) = IO32(0x1824) & 0x8000FFFFu;
  IO32(0x1820) = 0x60000000u;
  {
    static const short c[8][8] = {
      { 23170, 23170, 23170, 23170, 23170, 23170, 23170, 23170 }, { 32138, 27245, 18204, 6392, -6393, -18205, -27246, -32139 },
      { 30273, 12539, -12540, -30274, -30274, -12540, 12539, 30273 }, { 27245, -6393, -32139, -18205, 18204, 32138, 6392, -27246 },
      { 23170, -23171, -23171, 23170, 23170, -23171, -23171, 23170 }, { 18204, -32139, 6392, 27245, -27246, -6393, 32138, -18205 },
      { 12539, -30274, 30273, -12540, -12540, 30273, -30274, 12539 }, { 6392, -18205, 27245, -32139, 32138, -27246, 18204, -6393 } };
    const short* p = &c[0][0];
    for (i = 0; i < 32; i++, p += 2) IO32(0x1820) = (u16)p[0] | ((u32)(u16)p[1] << 16);
  }
  IO32(0x1824) = 0x60000000u;
  IO32(0x1820) = 0x20000000u | (depth << 27) | BLOCKS;
  if (by_hand)
  {
    for (i = 0; i < BLOCKS; i++) IO32(0x1820) = RAM32(0x100000 + i * 4);
    for (i = 0; i < words; i++)
    {
      for (guard = 0; guard < 100000 && (IO32(0x1824) & 0x80000000u); guard++) ;
      RAM32(0x140000 + i * 4) = IO32(0x1820);
    }
  }
  else
  {
    IO32(0x10F0) = 0x07654321u | 0x88u;
    IO32(0x1090) = 0x140000; IO32(0x1094) = 32 | ((words / 32) << 16); IO32(0x1098) = 0x01000200u;
    IO32(0x1080) = 0x100000; IO32(0x1084) = 32 | ((BLOCKS / 32) << 16); IO32(0x1088) = 0x01000201u;
    for (guard = 0; guard < 400000 && (IO32(0x1098) & 0x01000000u); guard++) ;
    if (IO32(0x1098) & 0x01000000u) wrong += 0x10000;
  }
  for (i = 0; i < words; i++)
  {
    u32 v = RAM32(0x140000 + i * 4), b = (i / per) << 3, w = depth ? b : (b + 8) >> 4;
    if (!depth && w > 15) w = 15;
    w = depth ? w * 0x01010101u : w * 0x11111111u;
    if (v != w) { if (!wrong) { RAM32(28) = i; RAM32(32) = v; RAM32(36) = w; } wrong++; }
  }
  return wrong;
}
void test_main(void)
{
  u32 i;
  for (i = 0; i < 64; i++) RAM32(i * 4) = 0;
  RAM32(4) = run(1, 0);
  RAM32(8) = run(0, 0);
  RAM32(12) = run(1, 1);
  RAM32(16) = run(0, 1);
  IO16(0x1DAA) = 0xC000;
  IO16(0x1D88) = 1;
  for (i = 0; i < 400; i++) IO32(0x1824); /* more than two samples' time */
  RAM32(24) = IO16(0x1D88);
  RAM32(0) = 0xC0FFEE;
  for (;;) ;
}
