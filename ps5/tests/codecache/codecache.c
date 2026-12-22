/* PSSwanStation - programs that change themselves: code is written to memory,
 * called, written over and called again. What each call gives is left in the
 * first line of video memory, two pixels a number, for codecache.py. All of it
 * runs uncached (KSEG1), so that the console's instruction cache, which it
 * would have to clear, has no part in it.
 *
 * SPDX-FileCopyrightText: 2026 Press5elect
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
typedef unsigned int u32;

__attribute__((section(".params"))) const volatile u32 param_seed = 1;
__attribute__((section(".params"))) const volatile u32 param_mode = 0;

#define MEM(a) (*(volatile u32 *)(a))
#define GP0(v) (MEM(0xBF801810u) = (v))
/* With time for what was written to get there before it is fetched. */
#define CALL(a) (settle(), ((u32(*)(void))(a))())

#define NOP 0u
#define RETURN 0x03E00008u               /* jr ra */
#define GIVE(n) (0x24020000u | (n))      /* addiu v0, zero, n */
#define ADD(n) (0x24420000u | (n))       /* addiu v0, v0, n */
#define JUMP(a) (0x08000000u | (((a) >> 2) & 0x03FFFFFFu))

#define RAM 0xA0000000u
#define MIRROR 0x200000u

static u32 count;

static void out(u32 v)
{
	GP0(0xA0000000u);
	GP0(count);
	GP0(0x00010002u);
	GP0(v);
	while (!(MEM(0xBF801814u) & 0x04000000u))
	{
	}
	count += 2;
}

static void settle(void)
{
	__asm__ volatile("nop\n nop\n nop\n nop" : : : "memory");
}

static void function(u32 at, u32 n)
{
	MEM(at) = RETURN;
	MEM(at + 4) = GIVE(n);
}

void test_main(void)
{
	u32 i, at, sum, mirrored;

	MEM(0xBF801060u) = 0x00000B88u;
	MEM(RAM + 0x1000u) = 0;
	MEM(RAM + 0x1000u + MIRROR) = 1;
	mirrored = MEM(RAM + 0x1000u);

	/* 0: as games load code over other code. */
	at = RAM + 0x10000u;
	function(at, 1);
	sum = CALL(at);
	function(at, 2);
	out(sum * 16 + CALL(at));

	/* 1: called at a mirror of the memory it is written to. */
	at = RAM + 0x12000u;
	function(at, 3);
	if (mirrored)
	{
		sum = CALL(at + MIRROR);
		function(at, 4);
		out(sum * 16 + CALL(at + MIRROR));
	}
	else
		out(0);

	/* 2: written and called above the first 2 MB (a mirror, or memory of its own with 8 MB). */
	at = RAM + 0x414000u;
	function(at, 5);
	sum = CALL(at);
	function(at, 6);
	out(sum * 16 + CALL(at));

	/* 3: a jump in a jump's delay slot. One instruction runs at the first one's target. */
	at = RAM + 0x16000u;
	MEM(at) = JUMP(at + 0x8000u);
	MEM(at + 4) = JUMP(at + 0x100u);
	MEM(at + 0x100u) = RETURN;
	MEM(at + 0x104u) = NOP;
	MEM(at + 0x8000u) = GIVE(7);
	sum = CALL(at);
	MEM(at + 0x8000u) = GIVE(8);
	out(sum * 16 + CALL(at));

	/* 4: over the edge of a page, one side changed often, then the other. */
	at = RAM + 0x20FF8u;
	MEM(at + 4) = NOP;
	MEM(at + 8) = RETURN;
	MEM(at + 12) = ADD(100);
	sum = 0;
	for (i = 0; i < 40; i++)
	{
		MEM(at) = GIVE(i);
		sum += CALL(at);
	}
	out(sum);

	/* 5 */
	MEM(at + 12) = ADD(200);
	sum = CALL(at);
	MEM(at + 12) = ADD(300);
	out(sum + CALL(at));

	/* 6: code up to a page's end, the next page data. */
	at = RAM + 0x23FF8u;
	function(at, 9);
	sum = 0;
	for (i = 0; i < 50; i++)
	{
		MEM(at + 8) = i;
		sum += CALL(at) + MEM(at + 8);
	}
	out(sum);

	/* 7: the first page of a mirror is the memory's first page. */
	at = RAM + 0x800u;
	MEM(at) = 0x1234u;
	sum = MEM(at + MIRROR);
	MEM(at + MIRROR) = 0x4321u;
	out(MEM(at) == 0x4321u && sum == 0x1234u ? 1 : MEM(at) == 0x1234u ? 2 : 3);

	/* 8: code at the very end of the memory. */
	at = RAM + 0x1FFFF8u;
	function(at, 10);
	sum = CALL(at);
	function(at, 11);
	out(sum * 16 + CALL(at));

	/* 9: memory 2 MB above code that has run: the same, or with 8 MB its own. */
	at = RAM + 0x28000u;
	MEM(at + MIRROR + 0x40u) = 0x11u;
	function(at, 12);
	sum = CALL(at);
	MEM(at + 0x40u) = 0x22u;
	sum += CALL(at);
	out(sum * 256 + MEM(at + MIRROR + 0x40u));

	for (;;)
	{
	}
}
