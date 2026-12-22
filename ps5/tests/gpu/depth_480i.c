/*
 * PSSwanStation - PGXP's depth buffer from one picture to the next (depth_480i.py):
 * 480 interlaced lines, one buffer, a drawing area that never changes. In the
 * first pictures a near square stands on the left; later only a farther one is
 * drawn there, which must show. On the right, a near square and then a farther
 * one over it in every picture: the near one must stay (the depth buffer works).
 *
 * SPDX-FileCopyrightText: 2026 Press5elect
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
typedef unsigned int u32;

#define IO32(a) (*(volatile u32 *)(0xBF800000u + (a)))
/* ctc2 and mtc2 from $8, as words: the assembler has them for later processors only. */
#define TO_GTE(op, value, reg) \
	do { register u32 v __asm__("$8") = (u32)(value); \
	__asm__ volatile(".word " #op " | 8 << 16 | " #reg " << 11\n nop\n nop" : : "r"(v)); } while (0)
#define CTC2(value, reg) TO_GTE(0x48C00000, value, reg)
#define MTC2(value, reg) TO_GTE(0x48800000, value, reg)

__attribute__((section(".params"))) const volatile u32 params[2] = {1, 0};

static u32 *const list = (u32 *)0x80100000u;

/* A square of the given colour, half a side of 40 pixels, its middle at (x, 240), at a distance. */
static u32 *square(u32 *p, u32 colour, int x, int distance)
{
	u32 *packet = p, *next = p + 6;
	int half = 40 * distance / 1000;
	int i;
	p[1] = 0x28000000u | colour;
	CTC2(x << 16, 24);
	CTC2(240 << 16, 25);
	CTC2(distance, 7);
	for (i = 0; i < 4; i++)
	{
		int vx = (i & 1) ? half : -half, vy = (i & 2) ? half : -half;
		MTC2((u32)vy << 16 | (vx & 0xFFFF), 0);
		MTC2(0, 1);
		__asm__ volatile("nop\n nop\n .word 0x4A180001\n nop\n nop\n swc2 $14, 0(%0)\n nop" : : "r"(p + 2 + i) : "memory");
	}
	packet[0] = 5u << 24 | ((u32)next & 0xFFFFFFu);
	return next;
}

void test_main(void)
{
	u32 frame, sr;
	__asm__ volatile("mfc0 %0, $12\n nop" : "=r"(sr));
	sr |= 0x40000000u;
	__asm__ volatile("mtc0 %0, $12\n nop\n nop\n nop" : : "r"(sr));
	CTC2(0x1000, 0);
	CTC2(0, 1);
	CTC2(0x1000, 2);
	CTC2(0, 3);
	CTC2(0x1000, 4);
	CTC2(0, 5);
	CTC2(0, 6);
	CTC2(1000, 26); /* the distance at which a unit is a pixel */

	IO32(0x1814) = 0;
	IO32(0x1814) = 0x08000025; /* 320 x 480, interlaced */
	IO32(0x1814) = 0x03000000;
	IO32(0x1814) = 0x04000002;
	IO32(0x10F0) = 0x07654321 | 0x800;
	IO32(0x1810) = 0xE1000400;
	IO32(0x1810) = 0xE3000000;
	IO32(0x1810) = 0xE4000000 | 479 << 10 | 319;
	IO32(0x1810) = 0xE5000000;
	for (frame = 0;; frame++)
	{
		u32 *p = list;
		p = square(p, (frame < 30) ? 0x0000FF : 0xFF0000, 80, (frame < 30) ? 1000 : 1200);
		p = square(p, 0x00FF00, 240, 1000);
		p = square(p, 0xFF0000, 240, 1200);
		*p = 0x00FFFFFF;
		IO32(0x1070) = ~1u;
		while (!(IO32(0x1070) & 1))
			;
		IO32(0x10A0) = (u32)list & 0xFFFFFFu;
		IO32(0x10A4) = 0;
		IO32(0x10A8) = 0x01000401;
		while (IO32(0x10A8) & 0x01000000)
			;
	}
}
