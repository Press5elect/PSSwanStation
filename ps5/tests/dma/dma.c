/* PSSwanStation - the DMA controller's registers, interrupts and ends of
 * transfers. What each gives is left in the first line of video memory, two
 * pixels a number, for dma.py, which has what psx-spx says of the console (DMA
 * Channels) and what ps1-tests' dma/otc-test read on one.
 *
 * SPDX-FileCopyrightText: 2026 Press5elect
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
typedef unsigned int u32;
typedef unsigned short u16;

__attribute__((section(".params"))) const volatile u32 param_seed = 1;
__attribute__((section(".params"))) const volatile u32 param_mode = 0;

#define IO32(a) (*(volatile u32 *)(0xBF800000u + (a)))
#define IO16(a) (*(volatile u16 *)(0xBF800000u + (a)))
#define RAM(a) (*(volatile u32 *)(0xA0000000u + (a)))
#define GP0(v) (IO32(0x1810) = (v))
#define GP1(v) (IO32(0x1814) = (v))
#define MADR(n) IO32(0x1080 + (n) * 16)
#define BCR(n) IO32(0x1084 + (n) * 16)
#define CHCR(n) IO32(0x1088 + (n) * 16)
#define DPCR IO32(0x10F0)
#define DICR IO32(0x10F4)
#define I_STAT IO32(0x1070)
#define DMA_IRQ 8u

static u32 count;
static u32 results[32];

static void out(u32 v)
{
	results[count++] = v;
}

/* An ordering table of N entries that ends at TOP. */
static void otc(u32 top, u32 n, u32 control)
{
	MADR(6) = top;
	BCR(6) = n;
	CHCR(6) = control;
}

static u32 table_is_made(u32 top)
{
	return RAM(top) == top - 4 && RAM(top - 4) == top - 8 && RAM(top - 8) == top - 12 && RAM(top - 12) == 0xFFFFFFu;
}

static void clear_table(u32 top)
{
	u32 i;
	for (i = 0; i < 4; i++)
		RAM(top - i * 4) = 0x11111111u;
}

static void ack(void)
{
	DICR = 0x7F000000u;
	I_STAT = ~DMA_IRQ;
}

static int done(u32 channel, u32 tries)
{
	while (tries--)
	{
		if (!(CHCR(channel) & 0x01000000u))
			return 1;
	}
	return 0;
}

static void spu_write_mode(void)
{
	u32 i;
	IO16(0x1DAA) = 0x8000;
	for (i = 0; i < 1000; i++)
		(void)IO16(0x1DAE);
	IO16(0x1DAC) = 4;
	IO16(0x1DA6) = 0x1000 / 8;
	IO16(0x1DAA) = 0x8020;
	for (i = 0; i < 1000; i++)
		(void)IO16(0x1DAE);
}

void test_main(void)
{
	u32 i;
	count = 0;
	GP1(0x00000000u);
	GP0(0xE6000000u);

	out(CHCR(6));
	CHCR(6) = 0x70770703u;
	out(CHCR(6));
	CHCR(6) = 0;
	out(CHCR(6));

	DPCR = 0x0FEDCBA9u; /* every channel on */
	ack();
	clear_table(0x10010);
	otc(0x10010, 4, 0x11000200u); /* blocks, forward: both ignored */
	out(done(6, 1000) && table_is_made(0x10010));
	clear_table(0x10010);
	otc(0x10010, 4, 0x11000403u); /* a list, from memory */
	out(done(6, 1000) && table_is_made(0x10010));
	out(CHCR(6));
	out(MADR(6));

	/* The channel's interrupt on, the master one off. */
	DICR = 0x00400000u;
	I_STAT = ~DMA_IRQ;
	otc(0x10010, 4, 0x11000002u);
	out(DICR);
	/* Both on. */
	DICR = 0x00C00000u;
	otc(0x10010, 4, 0x11000002u);
	out(DICR);
	out(I_STAT & DMA_IRQ);
	/* The channel's off again, its flag still up. */
	DICR = 0x00800000u;
	out(DICR);
	/* Acknowledged in I_STAT only: the master flag has not been down, so no new interrupt. */
	DICR = 0x00C00000u;
	I_STAT = ~DMA_IRQ;
	otc(0x10010, 4, 0x11000002u);
	out(I_STAT & DMA_IRQ);
	/* The flag cleared: one again. */
	DICR = 0x40C00000u;
	out(DICR);
	otc(0x10010, 4, 0x11000002u);
	out(I_STAT & DMA_IRQ);
	/* The master one switched on with a flag up. */
	DICR = 0x00400000u;
	I_STAT = ~DMA_IRQ;
	out(DICR);
	DICR = 0x00C00000u;
	out(I_STAT & DMA_IRQ);
	ack();
	/* Forced. */
	DICR = 0x00008000u;
	out(DICR);
	out(I_STAT & DMA_IRQ);
	ack();

	/* A list with the end marker, then one that ends with another address with bit 23. */
	GP1(0x04000002u);
	RAM(0x11000) = 0x00011010u;
	RAM(0x11010) = 0x00FFFFFFu;
	MADR(2) = 0x11000;
	CHCR(2) = 0x01000401u;
	out(done(2, 1000));
	out(MADR(2));
	out(DICR);
	RAM(0x11010) = 0x00800000u;
	MADR(2) = 0x11000;
	CHCR(2) = 0x01000401u;
	out(done(2, 1000));
	ack();
	DICR = 0;

	/* Blocks from an address with bits 0 and 1 set. */
	spu_write_mode();
	MADR(4) = 0x12002;
	BCR(4) = 0x00020010u;
	CHCR(4) = 0x01000201u;
	out(done(4, 3000));
	out(MADR(4));

	/* The sound's transfer with a list that never ends beside it. */
	RAM(0x11000) = 0x00011000u;
	MADR(2) = 0x11000;
	CHCR(2) = 0x01000401u;
	MADR(4) = 0x12000;
	BCR(4) = 0x01000010u;
	CHCR(4) = 0x01000201u;
	out(done(4, 3000));
	out((CHCR(2) >> 24) & 1u);
	CHCR(2) = 0;
	GP1(0x04000000u);
	GP1(0x01000000u);
	ack();
	out(0x12345678u);

	for (i = 0; i < count; i++)
	{
		GP0(0xA0000000u);
		GP0(i * 2);
		GP0(0x00010002u);
		GP0(results[i]);
		while (!(IO32(0x1814) & 0x04000000u))
		{
		}
	}
	for (;;)
	{
	}
}
