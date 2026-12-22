/* PSSwanStation - I/O ports used at other sizes than their own, and the
 * expansion region's speed. What each gives is left in the first line of video
 * memory, two pixels a number, for bus.py, which has what psx-spx says of the
 * console (Unpredictable Things, Memory Control, Memory Map).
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

/* The whole register goes out on the bus whatever the size, so no compiler may cut it down. */
static void sh(u32 at, u32 v)
{
	__asm__ volatile("sh %0, 0(%1)" : : "r"(v), "r"(0xBF800000u + at) : "memory");
}

static void sb(u32 at, u32 v)
{
	__asm__ volatile("sb %0, 0(%1)" : : "r"(v), "r"(0xBF800000u + at) : "memory");
}

static void wait_gpu(void)
{
	while (!(IO32(0x1814) & 0x04000000u))
	{
	}
}

static u32 count;

static void out(u32 v)
{
	GP0(0xA0000000u);
	GP0(count);
	GP0(0x00010002u);
	GP0(v);
	wait_gpu();
	count += 2;
}

/* 512 words read from FROM, in units of eight cycles. */
static u32 speed(u32 from)
{
	const u32 start = IO16(0x1120);
	u32 i;
	for (i = 0; i < 512; i++)
		(void)*(volatile u32 *)from;
	return (IO16(0x1120) - start) & 0xFFFFu;
}

void test_main(void)
{
	u32 old, i;
	count = 0;
	GP1(0x00000000u);
	GP0(0xE6000000u);

	old = IO32(0x1000);
	IO32(0x1000) = 0x00E23400u;
	out(IO32(0x1000));
	IO32(0x1000) = old;
	out(IO32(0x1000));

	IO32(0x10A4) = 0x00100020u;
	sh(0x10A4, 0x99990033u);
	out(IO32(0x10A4));
	sh(0x10A6, 0x99990044u);
	out(IO32(0x10A4));
	sb(0x10A5, 0x99999955u);
	out(IO32(0x10A4));
	sh(0x10A0, 0x00123450u);
	out(IO32(0x10A0));

	IO32(0x10A8) = 0x00000401u;
	out(IO32(0x10AC));
	IO32(0x10AC) = 0x00000201u;
	out(IO32(0x10A8));
	IO32(0x10A8) = 0;

	IO16(0x1C00) = 0x1234;
	sb(0x1C01, 0x00005678u);
	out(IO16(0x1C00));
	sb(0x1C00, 0x00002345u);
	out(IO16(0x1C00));

	IO16(0x104A) = 0x0000;
	IO16(0x1048) = 0x000D;
	IO16(0x104A) = 0x1003;
	out(IO32(0x1048));
	IO16(0x105A) = 0x0000;
	IO16(0x1058) = 0x004E;
	IO16(0x105A) = 0x0023;
	out(IO32(0x1058));

	IO32(0x1124) = 0x0200u;
	out(speed(0xBFC00000u));
	out(speed(0xBF000000u));

	/* An exception on the console, so nothing it could change: here it must not touch what lies
	 * behind the registers in the emulator's own memory. */
	old = IO32(0x1060);
	for (i = 0x1024; i < 0x1040; i += 4)
		IO32(i) = 0x5A5A5A5Au;
	out(IO32(0x1060) ^ old);
	out(0x12345678u);
	for (;;)
	{
	}
}
