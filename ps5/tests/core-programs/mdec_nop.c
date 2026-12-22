/* PSSwanStation - a command word of zero to the MDEC, then a quantisation table: the MDEC takes it.
 * SPDX-FileCopyrightText: 2026 Press5elect
 * SPDX-License-Identifier: GPL-3.0-or-later */
typedef unsigned int u32;
__attribute__((section(".params"))) const volatile u32 param_seed = 1;
__attribute__((section(".params"))) const volatile u32 param_mode = 0;
#define IO32(a) (*(volatile u32*)(0xBF800000u + (a)))
#define RAM32(a) (*(volatile u32*)(0xA0000000u + (a)))
void test_main(void)
{
  int i, k;
  IO32(0x1824) = 0x80000000u;
  RAM32(0) = IO32(0x1824);
  IO32(0x1820) = 0;            /* command 0, no parameters */
  RAM32(4) = IO32(0x1824);
  IO32(0x1820) = 0x40000000u;  /* set quant table, 16 words */
  RAM32(8) = IO32(0x1824);
  for (i = 0; i < 16; i++) IO32(0x1820) = 0x01010101u;
  for (k = 0; k < 100000; k++) IO32(0x1824);
  RAM32(12) = IO32(0x1824);
  /* control: same without the zero word */
  IO32(0x1824) = 0x80000000u;
  IO32(0x1820) = 0x40000000u;
  RAM32(16) = IO32(0x1824);
  for (i = 0; i < 16; i++) IO32(0x1820) = 0x01010101u;
  RAM32(20) = IO32(0x1824);
  RAM32(24) = 0xC0FFEE;
  for (;;) ;
}
