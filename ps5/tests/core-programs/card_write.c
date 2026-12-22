/* PSSwanStation - a sector written to the memory card in port 1, with its checksum and with a wrong one: the card's last
 * byte says which (psx-spx, "Memory Card Read/Write Commands").
 * SPDX-FileCopyrightText: 2026 Press5elect
 * SPDX-License-Identifier: GPL-3.0-or-later */
typedef unsigned int u32; typedef unsigned char u8; typedef unsigned short u16;
__attribute__((section(".params"))) const volatile u32 param_seed = 1;
__attribute__((section(".params"))) const volatile u32 param_mode = 0;
#define JOY_DATA (*(volatile u8*)0xBF801040u)
#define JOY_STAT (*(volatile u32*)0xBF801044u)
#define JOY_MODE (*(volatile u16*)0xBF801048u)
#define JOY_CTRL (*(volatile u16*)0xBF80104Au)
#define JOY_BAUD (*(volatile u16*)0xBF80104Eu)
#define RAM32(a) (*(volatile u32*)(0xA0000000u + (a)))

static u32 swap(u32 out)
{
  u32 i, in;
  while (!(JOY_STAT & 1)) ;
  JOY_DATA = out;
  while (!(JOY_STAT & 2)) ;
  in = JOY_DATA;
  for (i = 0; i < 400; i++) (void)JOY_STAT; /* the card's /ACK, past */
  JOY_CTRL = 0x1013;
  return in;
}
static u32 write_sector(u32 sector, u32 seed, u32 wrong)
{
  u32 i, sum = (sector >> 8) ^ (sector & 0xFF), last;
  JOY_CTRL = 0x1003;
  for (i = 0; i < 400; i++) (void)JOY_STAT;
  swap(0x81); swap(0x57); swap(0); swap(0); swap(sector >> 8); swap(sector & 0xFF);
  for (i = 0; i < 128; i++) { const u32 b = (seed + i * 7) & 0xFF; sum ^= b; swap(b); }
  swap(sum ^ wrong);
  RAM32(0x20) = swap(0);
  RAM32(0x24) = swap(0);
  last = swap(0);
  JOY_CTRL = 0;
  for (i = 0; i < 400; i++) (void)JOY_STAT;
  return last;
}
void test_main(void)
{
  JOY_CTRL = 0x40; JOY_MODE = 0x0D; JOY_BAUD = 0x88; JOY_CTRL = 0;
  RAM32(4) = write_sector(0x155, 1, 0);
  RAM32(8) = write_sector(0x156, 2, 0x10);
  RAM32(12) = write_sector(0x157, 3, 0);
  RAM32(0) = 0xC0FFEE;
  for (;;) ;
}
