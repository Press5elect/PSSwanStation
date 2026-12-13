/* PSSwanStation - the MDEC deblocking test's player, run in place of the BIOS.
 *
 * SPDX-FileCopyrightText: 2026 Press5elect
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Plays one picture coded by encode.py (in the ROM at 0x10000) the way movie
 * players on the console do: the MDEC decodes the whole stream (DMA in), the
 * output is taken a column of macroblocks at a time (DMA out, 16 pixels wide)
 * into RAM and each column copied to video memory with GP0 A0, at the top
 * left, then shown. With param_mode 1 every column is copied twice in a row
 * (a game copying its picture again must not be filtered twice).
 */
typedef unsigned int u32;
typedef unsigned short u16;

__attribute__((section(".params"))) const volatile u32 param_seed = 1;
__attribute__((section(".params"))) const volatile u32 param_mode = 0;

#define IO32(a) (*(volatile u32 *)(0xBF800000u + (a)))
#define RAM32(a) (*(volatile u32 *)(0xA0000000u + (a)))
#define ROM32(a) (*(volatile u32 *)(0xBFC00000u + (a)))
#define GP0(v) (IO32(0x1810) = (v))
#define GP1(v) (IO32(0x1814) = (v))

#define BLOB 0x10000u
#define IN_ADDR 0x80000u
#define SLICE_ADDR 0x20000u

static void wait_gpu(void)
{
	u32 i;
	for (i = 0; i < 1000000u && !(IO32(0x1814) & 0x04000000u); i++)
	{
	}
}

void test_main(void)
{
	const u32 depth = ROM32(BLOB + 4), width = ROM32(BLOB + 8), height = ROM32(BLOB + 12);
	const u32 words = ROM32(BLOB + 16);
	const u32 slice_halfwords = depth == 2 ? 24u : 16u;
	const u32 slice_words = slice_halfwords * height / 2u;
	u32 i, col, pass;

	for (i = 0; i < words; i++)
		RAM32(IN_ADDR + i * 4) = ROM32(BLOB + 20 + 128 + 128 + i * 4);

	IO32(0x10F0) = 0x0FFFFFFFu; /* DPCR: all channels on */
	IO32(0x1824) = 0x80000000u; /* MDEC reset */
	IO32(0x1820) = 0x40000001u; /* luma and chroma quant tables */
	for (i = 0; i < 32; i++)
		IO32(0x1820) = ROM32(BLOB + 20 + i * 4);
	IO32(0x1820) = 0x60000000u; /* IDCT scale table */
	for (i = 0; i < 32; i++)
		IO32(0x1820) = ROM32(BLOB + 20 + 128 + i * 4);

	GP1(0x00000000u);
	GP1(0x08000001u | (depth == 2 ? 0x10u : 0u)); /* 320x240, NTSC, 15 or 24-bit */
	GP1(0x05000000u);
	GP1(0x06C60260u);
	GP1(0x07040010u);
	GP1(0x03000000u);

	IO32(0x1824) = 0x60000000u; /* DMA in and out */
	IO32(0x1080) = IN_ADDR;
	IO32(0x1084) = ((words / 32u) << 16) | 32u;
	IO32(0x1088) = 0x01000201u;

	for (col = 0; col < width / 16u; col++)
	{
		IO32(0x1090) = SLICE_ADDR;
		IO32(0x1094) = ((slice_words / 32u) << 16) | 32u;
		IO32(0x1098) = 0x01000200u;
		for (i = 0; i < 3000000u && (IO32(0x1098) & 0x01000000u); i++)
		{
		}
		for (pass = 0; pass < (param_mode == 1 ? 2u : 1u); pass++)
		{
			wait_gpu();
			GP0(0xA0000000u);
			GP0(col * slice_halfwords);
			GP0((height << 16) | slice_halfwords);
			for (i = 0; i < slice_words; i++)
				GP0(RAM32(SLICE_ADDR + i * 4));
		}
	}

	RAM32(0) = 0xC0FFEEu;
	for (;;)
	{
	}
}
