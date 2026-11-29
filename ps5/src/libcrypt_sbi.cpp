/*
	PSSwanStation - a LibCrypt game's .sbi made from its magic word
	(libcrypt_sbi.h).

	SPDX-FileCopyrightText: 2026 Press5elect
	SPDX-License-Identifier: GPL-3.0-or-later
*/
#include "libcrypt_sbi.h"
#include "fe.h"

#include <cstring>
#include <mutex>
#include <set>

namespace fe::libcrypt
{
namespace
{
struct Entry
{
	const char *serial;
	uint16_t word;
	int single;
};
const Entry entries[] = {
#include "libcrypt_magic.inc"
};

// The place each bit of the word stands for, near 14000 and near 42000, by
// the bit (bit 0 first).
const uint32_t near14000[16] = { 16167, 16101, 16031, 15919, 15628, 15378, 15312, 15242, 15130, 15056, 14899, 14649,
	14579, 14485, 14231, 14105 };
const uint32_t near42000[16] = { 44312, 44159, 44054, 43963, 43634, 43408, 43354, 43289, 43177, 43012, 42813, 42671,
	42580, 42432, 42166, 42045 };

uint8_t bcd(uint32_t value)
{
	return (uint8_t)((value % 10) + 16 * ((value / 10) % 10));
}

void entry(std::vector<uint8_t>& out, uint32_t sector)
{
	out.push_back(bcd(sector / 75 / 60));
	out.push_back(bcd((sector / 75) % 60));
	out.push_back(bcd(sector % 75));
	out.push_back(1);
	for (int i = 0; i < 10; i++)
		out.push_back(0xff);
}
}

uint16_t magicWord(const std::string& serial, bool *single)
{
	for (const Entry& e : entries)
		if (serial == e.serial)
		{
			if (single != nullptr)
				*single = e.single != 0;
			return e.word;
		}
	return 0;
}

std::vector<uint8_t> sbiFor(uint16_t word, bool single)
{
	std::vector<uint8_t> out = { 'S', 'B', 'I', 0 };
	for (const uint32_t *places : { near14000, near42000 })
		for (int bit = 15; bit >= 0; bit--)
			if ((word & (1u << bit)) != 0)
			{
				entry(out, places[bit]);
				if (!single)
					entry(out, places[bit] + 5);
			}
	return out;
}

bool provide(const std::string& serial, std::vector<uint8_t>* sbi)
{
	bool single = false;
	const uint16_t word = magicWord(serial, &single);
	if (word == 0 || sbi == nullptr)
		return false;
	*sbi = sbiFor(word, single);
	static std::mutex mutex;
	static std::set<std::string> said;
	std::lock_guard<std::mutex> lock(mutex);
	if (said.insert(serial).second)
		diag::mark("libcrypt: %s has no .sbi beside it: one made from its magic word %u (%zu sectors)", serial.c_str(),
				(unsigned)word, (sbi->size() - 4) / 14);
	return true;
}
}
