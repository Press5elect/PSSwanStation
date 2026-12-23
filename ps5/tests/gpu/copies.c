/* PSSwanStation - a texture page drawn into while it is in use, and video memory copied straight after
 * it was drawn, over and over; the software renderer and Vulkan must leave the same video memory.
 * SPDX-FileCopyrightText: 2026 Press5elect
 * SPDX-License-Identifier: GPL-3.0-or-later */
typedef unsigned int u32;
__attribute__((section(".params"))) const volatile u32 param_seed = 1;
__attribute__((section(".params"))) const volatile u32 param_mode = 0;
#define IO32(a) (*(volatile u32*)(0xBF800000u + (a)))
#define GP0(v) (IO32(0x1810) = (v))
#define GP1(v) (IO32(0x1814) = (v))
static void ready(void) { while (!(IO32(0x1814) & 0x04000000u)); }
static u32 xy(int x, int y) { return ((u32)y << 16) | ((u32)x & 0xFFFFu); }
static void area(int x0, int y0, int x1, int y1)
{
  ready();
  GP0(0xE3000000u | (u32)x0 | ((u32)y0 << 10));
  GP0(0xE4000000u | (u32)x1 | ((u32)y1 << 10));
}
static void rect(u32 bgr, int x, int y, int w, int h, int semi)
{
  ready();
  GP0((semi ? 0x62000000u : 0x60000000u) | bgr); GP0(xy(x, y)); GP0(xy(w, h));
}
static void copy(int x, int y, int tx, int ty, int w, int h)
{
  ready();
  GP0(0x80000000u); GP0(xy(x, y)); GP0(xy(tx, ty)); GP0(xy(w, h));
}
/* a sprite of the 15-bit page at 512,0 */
static void sprite(int x, int y, int u, int v, int w, int h)
{
  ready();
  GP0(0x65808080u); GP0(xy(x, y)); GP0((u32)(u | (v << 8))); GP0(xy(w, h));
}
void test_main(void)
{
  int i;
  GP1(0); GP1(0x03000000u); GP1(0x05000000u); GP1(0x08000001u);
  GP1(0x06C60260u); GP1(0x07040010u);
  ready(); GP0(0x02402010u); GP0(xy(0, 0)); GP0(xy(1008, 511));
  GP0(0xE1000000u | 0x100u | (1u << 9 & 0) | 0x400u | 8u); /* 15-bit page at 512,0; drawing allowed */
  GP0(0xE2000000u); GP0(0xE5000000u); GP0(0xE6000000u);
  for (i = 0; i < 24; i++)
  {
    const int x = (i % 8) * 40, y = (i / 8) * 80;
    /* into the page, the cache cleared, and out of it: what was just drawn */
    area(512, 0, 767, 255);
    rect((u32)(i * 9 + 8) | 0x402000u, 512 + i, i, 32, 32, 0);
    ready(); GP0(0x01000000u);
    area(0, 0, 1023, 512); /* (512: below the last line, not above the first) */
    sprite(x, y, i, i, 32, 32);
    /* half-transparent over it, and copied at once; the copy is drawn over and copied again */
    rect(0x204060u, x + 4, y + 4, 24, 24, 1);
    copy(x, y, 320 + x / 2, 256 + y / 2, 16, 32);
    rect(0x804020u, 320 + x / 2, 256 + y / 2, 8, 16, 1);
    copy(320 + x / 2, 256 + y / 2, 768 + x / 2, y / 2, 16, 32);
    /* B-F without a texture, several over each other */
    ready(); GP0(0xE1000000u | 0x100u | (2u << 5) | 0x400u | 8u);
    rect(0x101010u, x, y + 40, 30, 30, 1); rect(0x201008u, x + 8, y + 44, 16, 16, 1); rect(0x080808u, x + 10, y + 46, 8, 8, 1);
    ready(); GP0(0xE1000000u | 0x100u | 0x400u | 8u);
  }
  for (;;) ;
}
