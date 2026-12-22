/* PSSwanStation - how long the drive takes to say it has paused (09h), at both speeds, and what it answers while it
 * seeks. Counter 1 counts lines.
 * SPDX-FileCopyrightText: 2026 Press5elect
 * SPDX-License-Identifier: GPL-3.0-or-later */
typedef unsigned int u32; typedef unsigned char u8;
__attribute__((section(".params"))) const volatile u32 param_seed = 1;
__attribute__((section(".params"))) const volatile u32 param_mode = 0;
#define CD(a) (*(volatile u8*)(0xBF801800u + (a)))
#define RAM32(a) (*(volatile u32*)(0xA0000000u + (a)))
#define COUNT (*(volatile u32*)0xBF801110u)
#define MODE (*(volatile u32*)0xBF801114u)

/* The next interrupt's type, its two first bytes above it; acknowledged. */
static u32 next(void)
{
  u32 r;
  CD(0) = 1;
  while (!(r = CD(3) & 7)) ;
  r |= CD(1) << 8;
  if (CD(0) & 0x20) r |= CD(1) << 16;
  CD(0) = 1; CD(3) = 0x07;
  return r;
}
static u32 wait_for(u32 type)
{
  u32 r;
  do r = next(); while ((r & 7) != type && (r & 7) != 5);
  return r;
}
static u32 send(u32 command, u32 count, u32 a, u32 b, u32 c)
{
  CD(0) = 0;
  if (count > 0) CD(2) = a;
  if (count > 1) CD(2) = b;
  if (count > 2) CD(2) = c;
  CD(1) = command;
  return next();
}

void test_main(void)
{
  u32 i, r;
  for (i = 0; i < 16; i++) RAM32(i * 4) = 0;
  CD(0) = 1; CD(2) = 0x1F; CD(3) = 0x1F;
  send(0x0A, 0, 0, 0, 0); wait_for(2);
  /* RAM[4], RAM[8]: the lines between the acknowledge and the end, at single and double speed; RAM[12] when paused */
  for (i = 0; i < 3; i++)
  {
    send(0x0E, 1, i == 1 ? 0x80 : 0, 0, 0);
    if (i < 2)
    {
      send(0x02, 3, 0, 2, 0x10);
      send(0x06, 0, 0, 0, 0);
      for (r = 0; r < 3; r++) wait_for(1);
    }
    /* A sector may come between: the acknowledge is the one that counts. */
    r = send(0x09, 0, 0, 0, 0);
    while ((r & 7) == 1) r = next();
    MODE = 0x100;
    RAM32(0x20 + i * 4) = r;
    wait_for(2);
    RAM32(4 + i * 4) = COUNT & 0xFFFF;
  }
  /* RAM[0x2C]: Pause right after SeekL; RAM[0x30]: what the seek ends with; RAM[0x34], [0x38]: Pause sent until taken
   * after a ReadN that has to seek, how often it was refused first */
  send(0x02, 3, 0, 5, 0x40);
  send(0x15, 0, 0, 0, 0);
  RAM32(0x2C) = send(0x09, 0, 0, 0, 0);
  RAM32(0x30) = next();
  send(0x02, 3, 0, 2, 0x10);
  send(0x06, 0, 0, 0, 0);
  for (i = 0; ; i++)
  {
    r = send(0x09, 0, 0, 0, 0);
    while ((r & 7) == 1) r = next();
    if ((r & 7) == 3) break;
  }
  RAM32(0x34) = r;
  RAM32(0x38) = i;
  RAM32(0x3C) = wait_for(2);
  RAM32(0) = 0xC0FFEE;
  for (;;) ;
}
