/* PSSwanStation - sound chip tests against what is known of the console.
 *
 * Each test plays on the sound chip, reads its registers or memory back, and
 * leaves the numbers in a row of video memory. spu.py works out what a console
 * gives (nocash's psx-spx, and the measurements PCSX-Redux notes in its
 * source) and compares.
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
#define GP0(v) (IO32(0x1810) = (v))
#define GP1(v) (IO32(0x1814) = (v))
#define VOICE(n, r) IO16(0x1C00 + (n) * 16 + (r) * 2)
#define MAIN_L IO16(0x1D80)
#define MAIN_R IO16(0x1D82)
#define KON IO16(0x1D88)
#define KOFF IO16(0x1D8C)
#define NOISE IO16(0x1D94)
#define ENDX IO16(0x1D9C)
#define ADDR IO16(0x1DA6)
#define DATA IO16(0x1DA8)
#define CNT IO16(0x1DAA)
#define CTRL IO16(0x1DAC)
#define STAT IO16(0x1DAE)
#define LEVEL(n, r) IO16(0x1E00 + (n) * 4 + (r) * 2)

#define ON 0xC000u
#define RAM ((volatile u16 *)0xA0010000u)

/* Sample memory, in units of eight bytes. */
#define ONESHOT 0x400u /* one block that ends and mutes */
#define FLAT 0x410u    /* a block that marks itself as the loop, at full level */
#define TAIL 0x420u    /* the same, elsewhere */

static void wait_gpu(void)
{
	u32 i;
	for (i = 0; i < 1000000u && !(IO32(0x1814) & 0x04000000u); i++)
	{
	}
}

static void out(u32 row, u32 at, u32 v)
{
	GP0(0xA0000000u);
	GP0((row << 16) | at);
	GP0(0x00010001u);
	GP0(v & 0xFFFFu);
	wait_gpu();
}

/* Timer 2 counts CPU cycles over eight; 96 of them are one sample. */
static u32 timer(void)
{
	return IO32(0x1120) & 0xFFFFu;
}

static void wait_samples(u32 n)
{
	u32 last = timer(), left = n * 96u;
	for (;;)
	{
		u32 now = timer(), gone = (now - last) & 0xFFFFu;
		if (gone >= left)
			return;
		left -= gone;
		last = now;
	}
}

static void mode(u32 bits)
{
	u32 i;
	CNT = (u16)bits;
	for (i = 0; i < 10000u && ((STAT ^ bits) & 0x3Fu); i++)
	{
	}
}

static void write_ram(u32 at, const u16 *data, u32 n)
{
	u32 i;
	mode(ON);
	ADDR = (u16)at;
	for (i = 0; i < n; i++)
		DATA = data[i];
	mode(ON | 0x10u);
	wait_samples(8);
	mode(ON);
}

static u32 wait_dma(void)
{
	u32 i, last = timer(), took = 0;
	for (i = 0; i < 1000000u && (IO32(0x10C8) & 0x01000000u); i++)
	{
		u32 now = timer();
		took += (now - last) & 0xFFFFu;
		last = now;
	}
	return took;
}

static u32 read_ram(u32 at, u32 words, u32 block)
{
	mode(ON);
	ADDR = (u16)at;
	mode(ON | 0x30u);
	wait_samples(4);
	IO32(0x10C0) = 0x10000u;
	IO32(0x10C4) = ((words / block) << 16) | block;
	IO32(0x10C8) = 0x01000200u;
	return wait_dma();
}

static u32 send_ram(u32 at, u32 words, u32 block)
{
	mode(ON);
	ADDR = (u16)at;
	mode(ON | 0x20u);
	IO32(0x10C0) = 0x10000u;
	IO32(0x10C4) = ((words / block) << 16) | block;
	IO32(0x10C8) = 0x01000201u;
	return wait_dma();
}

static void block(u32 at, u32 flags, u32 nibbles)
{
	u16 b[8];
	u32 i;
	b[0] = (u16)(flags << 8);
	for (i = 1; i < 8; i++)
		b[i] = (u16)nibbles;
	write_ram(at, b, 8);
}

static void voice(u32 n, u32 start, u32 pitch, u32 adsr1, u32 adsr2)
{
	VOICE(n, 0) = 0;
	VOICE(n, 1) = 0;
	VOICE(n, 2) = (u16)pitch;
	VOICE(n, 3) = (u16)start;
	VOICE(n, 4) = (u16)adsr1;
	VOICE(n, 5) = (u16)adsr2;
}

/* Samples until voice N's envelope is at LEVEL or over, in units of four. */
static u32 rise(u32 n, u32 level)
{
	u32 last, took = 0, i;
	KON = (u16)(1u << n);
	last = timer();
	for (i = 0; i < 4000000u; i++)
	{
		u32 now = timer();
		took += (now - last) & 0xFFFFu;
		last = now;
		if (VOICE(n, 6) >= level && took > 96u * 8u)
			break;
	}
	return took / 384u;
}

/* Row 0: the left and right volumes read back; sweeps, some of them inverted. */
static void volumes(void)
{
	static const u16 sweeps[][2] = {
		/* a fixed volume to start from, then the sweep's bits */
		{0x1000, 0x8000 | 0x1000 | (13 << 2)},          /* inverted, rising: down through zero */
		{0x7000, 0x8000 | 0x1000 | (13 << 2)},          /* from a negative volume */
		{0x7000, 0x8000 | (13 << 2)},                   /* rising from a negative volume */
		{0x3000, 0x8000 | 0x2000 | (13 << 2)},          /* falling */
		{0x5000, 0x8000 | 0x3000 | (13 << 2)},          /* inverted, falling from a negative volume */
		{0x3000, 0x8000 | 0x4000 | 0x2000 | (13 << 2)}, /* falling exponentially */
		{0x3000, 0x8000 | 0x1000 | 127},                /* all ones never steps */
	};
	u32 i;
	VOICE(5, 0) = 0x0800;
	VOICE(5, 1) = 0x1000;
	wait_samples(4);
	out(0, 0, LEVEL(5, 0));
	out(0, 1, LEVEL(5, 1));
	for (i = 0; i < 7; i++)
	{
		VOICE(5, 0) = sweeps[i][0];
		wait_samples(4);
		VOICE(5, 0) = sweeps[i][1];
		wait_samples(2000);
		out(0, 2 + i * 2, LEVEL(5, 0));
		wait_samples(20000);
		out(0, 3 + i * 2, LEVEL(5, 0));
	}
}

/* Row 1: how long envelopes take. */
static void envelopes(void)
{
	voice(6, FLAT, 0x1000, 0x00FF | (48u << 8), 0x1FC0);
	out(1, 0, rise(6, 0x5FFF));
	out(1, 1, rise(6, 0x7FFF));
	voice(6, FLAT, 0x1000, 0x80FF | (48u << 8), 0x1FC0);
	out(1, 2, rise(6, 0x5FFF));
	out(1, 3, rise(6, 0x7FFF));
	voice(6, FLAT, 0x1000, 0x80FF | (44u << 8), 0x1FC0);
	out(1, 4, rise(6, 0x7FFF));
	voice(6, FLAT, 0x1000, 0x80FF | (40u << 8), 0x1FC0);
	out(1, 5, rise(6, 0x7FFF));
	/* Rate 76h steps like 6Ah, every 32768 samples. */
	voice(6, FLAT, 0x1000, 0x00FF | (0x76u << 8), 0x1FC0);
	KON = 0x40;
	wait_samples(33500);
	out(1, 6, VOICE(6, 6));
}

/* Rows 2 to 6: voice 1's capture buffer full of noise. */
static void noise(void)
{
	static const u16 clocks[5] = {(11 << 2) | 0, (11 << 2) | 1, (11 << 2) | 2, (11 << 2) | 3, 63};
	u32 i, j;
	voice(1, FLAT, 0x1000, 0x00FF, 0x1FC0);
	NOISE = 2;
	KON = 2;
	for (i = 0; i < 5; i++)
	{
		CNT = (u16)(ON | (clocks[i] << 8));
		wait_samples(2000);
		/* From the edge where the first half starts, so no row has a seam but there. */
		while (STAT & 0x800u)
		{
		}
		while (!(STAT & 0x800u))
		{
		}
		while (STAT & 0x800u)
		{
		}
		/* The noise goes on under the transfer: the half just written is the one kept. */
		CNT = (u16)(ON | (clocks[i] << 8));
		ADDR = (0x800u + 0x200u) >> 3;
		CNT = (u16)(ON | 0x30u | (clocks[i] << 8));
		IO32(0x10C0) = 0x10000u;
		IO32(0x10C4) = (8u << 16) | 16u;
		IO32(0x10C8) = 0x01000200u;
		wait_dma();
		for (j = 0; j < 256; j++)
			out(2 + i, j, RAM[j]);
		out(2 + i, 256, VOICE(1, 6));
		mode(ON | (clocks[i] << 8));
	}
	NOISE = 0;
	KOFF = 2;
}

/* Row 7: when a voice says it has ended. */
static void ended(void)
{
	u32 last, took = 0, i;
	voice(7, ONESHOT, 0x1000, 0x00FF, 0x1FC0);
	VOICE(7, 7) = TAIL;
	wait_samples(16);
	KON = 0x80;
	wait_samples(6);
	out(7, 0, (ENDX >> 7) & 1u);
	last = timer();
	for (i = 0; i < 100000u && !(ENDX & 0x80u); i++)
	{
		u32 now = timer();
		took += (now - last) & 0xFFFFu;
		last = now;
	}
	out(7, 1, took / 96u);
	/* A voice released to silence goes on through its sample. */
	voice(8, FLAT, 0x0100, 0x00FF, 0x1FC0);
	KON = 0x100;
	wait_samples(16);
	VOICE(8, 5) = 0;
	KOFF = 0x100;
	wait_samples(64);
	out(7, 2, VOICE(8, 6));
	out(7, 3, (ENDX >> 8) & 1u);
	wait_samples(600);
	out(7, 4, (ENDX >> 8) & 1u);
}

/* Row 8: a repeat address written after a voice is started. */
static void repeats(void)
{
	voice(9, FLAT, 0x1000, 0x00FF, 0x1FC0);
	wait_samples(16);
	KON = 0x200;
	VOICE(9, 7) = TAIL;
	wait_samples(100);
	out(8, 0, VOICE(9, 7));
	KOFF = 0x200;
	wait_samples(16);
	KON = 0x200;
	wait_samples(10);
	VOICE(9, 7) = TAIL;
	wait_samples(100);
	out(8, 1, VOICE(9, 7));
}

/* Row 9: transfers. Rows 10 and 11: read in blocks of 64 bytes, then of 128. */
static void transfers(void)
{
	u32 i;
	for (i = 0; i < 512; i++)
		RAM[i] = (u16)(0x8000u | i);
	out(9, 0, send_ram(0x800, 256, 16));
	wait_samples(8);
	for (i = 0; i < 512; i++)
		RAM[i] = 0;
	out(9, 1, read_ram(0x800, 256, 16));
	for (i = 0; i < 512; i++)
		out(10, i, RAM[i]);
	for (i = 0; i < 512; i++)
		RAM[i] = 0x1234;
	read_ram(0x800, 256, 32);
	for (i = 0; i < 512; i++)
		out(11, i, RAM[i]);
	/* Stopped with the last block still on its way: it arrives all the same. */
	for (i = 0; i < 32; i++)
		RAM[i] = (u16)(0x4000u | i);
	send_ram(0x900, 16, 16);
	CNT = ON;
	wait_samples(8);
	for (i = 0; i < 32; i++)
		RAM[i] = 0;
	read_ram(0x900, 16, 16);
	for (i = 0; i < 32; i++)
		out(9, 16 + i, RAM[i]);
	mode(ON);
}

void test_main(void)
{
	u32 i;
	GP1(0x00000000u);
	GP1(0x08000001u);
	GP1(0x05000000u);
	GP1(0x06C60260u);
	GP1(0x07040010u);
	GP1(0x03000000u);
	GP0(0xE6000000u);
	GP0(0x02000000u);
	GP0(0);
	GP0(0x01FF03FFu);
	wait_gpu();

	IO32(0x1014) = 0x220931E1u;
	IO32(0x1124) = 0x0200u; /* timer 2: the CPU's clock over eight */
	IO32(0x10F0) = 0x000B0000u;
	CTRL = 4;
	CNT = ON;
	MAIN_L = 0;
	MAIN_R = 0;
	for (i = 0; i < 24; i++)
		voice(i, FLAT, 0, 0, 0);
	block(ONESHOT, 1, 0);
	block(FLAT, 7, 0x7777);
	block(TAIL, 7, 0);

	volumes();
	envelopes();
	noise();
	ended();
	repeats();
	transfers();
	out(12, 0, 0x2ABC);
	for (;;)
	{
	}
}
