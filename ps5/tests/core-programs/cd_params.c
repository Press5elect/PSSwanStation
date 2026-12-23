/* PSSwanStation - commands to the drive with too many parameters, a track that is not BCD, and Test 05h.
 * RAM[4 + 4n]: how many bytes were answered, and for a refused one its interrupt and reason.
 * SPDX-FileCopyrightText: 2026 Press5elect
 * SPDX-License-Identifier: GPL-3.0-or-later */
typedef unsigned int u32; typedef unsigned short u16; typedef unsigned char u8;
__attribute__((section(".params"))) const volatile u32 param_seed = 1;
__attribute__((section(".params"))) const volatile u32 param_mode = 0;
#define CD(a) (*(volatile u8*)(0xBF801800u + (a)))
#define RAM32(a) (*(volatile u32*)(0xA0000000u + (a)))
#define slot RAM32(0x80)
static void send(u32 command, u32 count, u32 p0, u32 p1, u32 p2, u32 p3)
{
  u32 p[4], i, type, answers = 0, first = 0, second = 0;
  p[0] = p0; p[1] = p1; p[2] = p2; p[3] = p3;
  CD(0) = 0;
  for (i = 0; i < count; i++) CD(2) = p[i];
  CD(1) = command;
  CD(0) = 1;
  do type = CD(3) & 7; while (!type);
  while (CD(0) & 0x20)
  {
    u32 b = CD(1);
    if (answers == 0) first = b; else if (answers == 1) second = b;
    answers++;
  }
  CD(0) = 1; CD(3) = 0x5F;
  (void)first;
  RAM32(4 + slot * 4) = (type == 5) ? (second << 16) | (answers << 8) | type : answers;
  slot++;
}
void test_main(void)
{
  u32 i;
  for (i = 0; i < 64; i++) RAM32(i * 4) = 0;
  CD(0) = 1; CD(2) = 0x1F; CD(3) = 0x5F;
  for (i = 0; i < 400000; i++) CD(0);
  send(0x01, 1, 0, 0, 0, 0);
  send(0x0E, 2, 0, 0, 0, 0);
  send(0x02, 4, 0, 2, 0, 0);
  send(0x03, 2, 1, 1, 0, 0);
  send(0x02, 3, 0, 2, 0, 0);
  send(0x14, 1, 0x0A, 0, 0, 0);
  send(0x14, 1, 0x01, 0, 0, 0);
  send(0x19, 1, 0x05, 0, 0, 0);
  RAM32(0) = 0xC0FFEE;
  for (;;) ;
}
