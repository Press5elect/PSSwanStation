/* PSSwanStation - what the console's screen shows: a program for display.py.
 *
 * After a few frames of white a grey 24-bit picture, as a movie's, with red in video memory to the
 * right of it and under it, for 150 frames. Then a green 15-bit picture, whose
 * display goes off after 70 frames for 80 (GP1(03h)): a black picture, by
 * psx-spx. Then a white one, and a movie across the edge of video memory. Each upload takes some 25 frames, run from the BIOS.
 *
 * SPDX-FileCopyrightText: 2026 Press5elect
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
typedef unsigned int u32;

__attribute__((section(".params"))) const volatile u32 param_seed = 1;
__attribute__((section(".params"))) const volatile u32 param_mode = 0;

#define IO32(a) (*(volatile u32 *)(0xBF800000u + (a)))
#define GP0(v) (IO32(0x1810) = (v))
#define GP1(v) (IO32(0x1814) = (v))

static void wait_gpu(void)
{
	while (!(IO32(0x1814) & 0x04000000u))
	{
	}
}

/* Words a, b, c over and over, along the lines of a block a multiple of six
 * wide: any 16 bits, which a fill cannot write. */
static void put(int x, int y, int w, int h, u32 a, u32 b, u32 c)
{
	const u32 pairs[3] = {a | b << 16, c | a << 16, b | c << 16};
	int i, k = 0;
	GP0(0xA0000000u);
	GP0(((u32)y << 16) | (u32)x);
	GP0(((u32)h << 16) | (u32)w);
	for (i = 0; i < w * h / 2; i++)
	{
		while (!(IO32(0x1814) & 0x10000000u))
		{
		}
		GP0(pairs[k]);
		k = k == 2 ? 0 : k + 1;
	}
	wait_gpu();
}

static void frames(int n)
{
	while (n-- > 0)
	{
		IO32(0x1070) = ~1u;
		while (!(IO32(0x1070) & 1u))
		{
		}
	}
}

void test_main(void)
{
	GP1(0x00000000u);
	GP1(0x04000001u);
	GP1(0x05000000u);
	/* Mode 1 starts 13 pixels to the left of what a screen shows: an odd number is cut off. */
	const u32 left = param_mode == 1 ? 0x260u - 13 * 8 : 0x260u;
	GP1(0x06000000u | left | ((left + 320 * 8) << 12));
	GP1(0x07000000u | 0x10u | ((0x10u + 240) << 10));
	/* First a white one, wider: the software renderer's texture keeps what it had. */
	GP1(0x08000003u);
	GP0(0x02FFFFFFu);
	GP0(0);
	GP0((240u << 16) | 640u);
	wait_gpu();
	GP1(0x03000000u);
	frames(4);
	GP1(0x03000001u);
	GP1(0x08000011u);
	put(0, 0, 480, 240, 0x8080, 0x8080, 0x8080);
	put(480, 0, 60, 256, 0x00FF, 0xFF00, 0x0000);
	put(0, 240, 480, 16, 0x00FF, 0xFF00, 0x0000);
	GP1(0x03000000u);
	frames(150);
	GP1(0x08000001u);
	put(0, 0, 330, 240, 0x03E0, 0x03E0, 0x03E0);
	frames(70);
	GP1(0x03000001u);
	frames(80);
	GP1(0x03000000u);
	frames(70);
	/* White, then a movie that goes on from video memory's right edge to its left, red 0xC1, green
	 * 0x42 and blue 0x23, none of which has only its upper five bits. */
	GP1(0x03000001u);
	GP0(0x02FFFFFFu);
	GP0(0);
	GP0((256u << 16) | 640u);
	wait_gpu();
	GP1(0x03000000u);
	frames(80);
	GP1(0x03000001u);
	GP1(0x05000000u | 704u);
	GP1(0x08000011u);
	put(704, 0, 480, 240, 0x42C1, 0xC123, 0x2342);
	GP1(0x03000000u);
	for (;;)
	{
	}
}
