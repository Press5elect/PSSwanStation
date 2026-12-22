/* PSSwanStation - the drive's Init (0Ah) and Getstat (01h, mode 1): each interrupt it raises, noted in RAM.
 * SPDX-FileCopyrightText: 2026 Press5elect
 * SPDX-License-Identifier: GPL-3.0-or-later */
typedef unsigned int u32; typedef unsigned char u8;
__attribute__((section(".params"))) const volatile u32 param_seed = 1;
__attribute__((section(".params"))) const volatile u32 param_mode = 0;
#define CD(a) (*(volatile u8*)(0xBF801800u + (a)))
#define RAM32(a) (*(volatile u32*)(0xA0000000u + (a)))
/* logs every interrupt: RAM[4+8i]=type|resp<<8, RAM[8+8i]=loop count */
void test_main(void)
{
  u32 n = 0, t = 0, r;
  for (r = 0; r < 64; r++) RAM32(r * 4) = 0;
  CD(0) = 1; CD(2) = 0x1F; CD(3) = 0x1F;
  CD(0) = 0; CD(1) = param_mode ? 0x01 : 0x0A;
  for (;;)
  {
    CD(0) = 1;
    r = CD(3) & 7;
    if (r)
    {
      if (n < 20) { RAM32(4 + n * 8) = r | (CD(1) << 8); RAM32(8 + n * 8) = t; }
      n++;
      CD(0) = 1; CD(3) = 0x07;
      RAM32(0) = n;
    }
    t++;
  }
}
