/*
 * PSSwanStation - sends the commands of gpu_words.h (block_sizes.py) to the
 * graphics chip, once: each is a count of words, then the words.
 *
 * SPDX-FileCopyrightText: 2026 Press5elect
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
typedef unsigned int u32;
#include "gpu_words.h"

#define IO32(a) (*(volatile u32 *)(0xBF800000u + (a)))

__attribute__((section(".params"))) const volatile u32 params[2] = {1, 0};

void test_main(void)
{
	u32 i = 0;
	IO32(0x1814) = 0;
	while (words[i] != 0)
	{
		u32 n = words[i++];
		while (!(IO32(0x1814) & 0x04000000u))
			;
		while (n--)
			IO32(0x1810) = words[i++];
	}
	for (;;)
		;
}
