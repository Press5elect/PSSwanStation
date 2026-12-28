// PSSwanStation - the firmware versions the two helpers know (ps5/elevator, ps5/notify-relay).
// SPDX-FileCopyrightText: 2026 Press5elect
// SPDX-License-Identifier: GPL-3.0-or-later
// After Cemu-PS5's ps5/tests/elevation/helper_firmware_test.c (Press5elect).
//
// Linked with the crt1.o the helpers are linked with (made by ps5/tools/helper-sdk.sh), whose system call is
// replaced by the one here: it gives the firmware version and refuses everything else. __kernel_init has set
// the kernel's addresses by then on a firmware it knows, and has left them 0 on one it doesn't, where it ends
// the helper before main().
#include <stdarg.h>
#include <stdio.h>

typedef struct
{
	void* sys_dynlib_dlsym;
	int* rwpipe;
	int* rwpair;
	long kpipe_addr;
	long kdata_base_addr;
	int* payloadout;
} payload_args_t; // as crt/payload.h has it

int __kernel_init(payload_args_t* args);
extern unsigned long KERNEL_ADDRESS_ALLPROC;
extern unsigned long KERNEL_ADDRESS_ROOTVNODE;

static struct
{
	unsigned long size;
	unsigned int magic, entries, ps4, ps5;
} s_param;

enum { kGetObjectMember = 649 }; // SYS_dynlib_get_obj_member

long __crt_syscall(long number, ...)
{
	if (number != kGetObjectMember)
		return -1;
	va_list args;
	va_start(args, number);
	(void)va_arg(args, long);
	(void)va_arg(args, long);
	*va_arg(args, void**) = &s_param;
	va_end(args);
	return 0;
}

static const unsigned long kData = 0xffffffff80000000ul - 0x10000000ul;

static int Knows(unsigned int firmware)
{
	int pipes[2] = {3, 4}, pair[2] = {5, 6}, out = 0;
	payload_args_t args = {0, pipes, pair, 0x1000, (long)kData, &out};
	s_param.ps5 = firmware;
	KERNEL_ADDRESS_ALLPROC = KERNEL_ADDRESS_ROOTVNODE = 0;
	(void)__kernel_init(&args);
	return KERNEL_ADDRESS_ALLPROC != 0;
}

int main(void)
{
	static const unsigned int known[] = {
		0x01000000, 0x02000000, 0x03000000, 0x04030000, 0x04510000, 0x05000000, 0x06000000, 0x07000000, 0x07610000, 0x08000000,
		0x09000000, 0x09600000, 0x10000000, 0x10010000, 0x11000000, 0x12000000, 0x12400000, 0x12700000, 0x13000000, 0x13200000,
		0x13400000, 0x13420000, 0x13600000, 0x14000000, 0x14100000, 0x14200000, 0x14220000, 0x14230000, 0x14400000, 0x14420000,
	};
	int failed = 0;
	for (unsigned i = 0; i < sizeof(known) / sizeof(known[0]); i++)
	{
		const unsigned int firmware = known[i] | 1; // the last digits are the build's
		const int knows = Knows(firmware);
		const int right = firmware < 0x14000000 ||
						  (KERNEL_ADDRESS_ALLPROC == kData + 0x28D9EA0 && KERNEL_ADDRESS_ROOTVNODE == kData + 0x315B510);
		if (!knows || !right)
		{
			printf("FAILED: firmware %x.%02x is %s\n", known[i] >> 24, known[i] >> 16 & 0xff, knows ? "known with other addresses" : "not known");
			failed++;
		}
	}
	if (Knows(0x15000001)) // (the test can tell)
	{
		puts("FAILED: a firmware that is in no list is known");
		failed++;
	}
	printf("helpers' firmware: %u versions, 1.00 to 14.42: %d failures\n", (unsigned)(sizeof(known) / sizeof(known[0])), failed);
	return failed != 0;
}
