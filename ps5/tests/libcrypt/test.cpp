// PSSwanStation: a LibCrypt game's .sbi made from its magic word (src/libcrypt_sbi.cpp).
// Checks the bytes against the layout pop-fe writes, the table, and, given .sbi files
// (SBI_DIR with <word>.sbi files, never committed), that the sectors listed are the same.
// SPDX-FileCopyrightText: 2026 Press5elect
// SPDX-License-Identifier: GPL-3.0-or-later
#include "libcrypt_sbi.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <dirent.h>
#include <set>
#include <string>
#include <vector>

namespace fe::diag
{
void mark(const char *, ...) {}
}

static int checks = 0, failures = 0;
static void check(bool ok, const std::string& what)
{
	checks++;
	if (!ok)
	{
		failures++;
		std::printf("FAIL %s\n", what.c_str());
	}
}

static std::set<uint32_t> sectorsOf(const std::vector<uint8_t>& sbi)
{
	auto unbcd = [](uint8_t b) { return (uint32_t)((b >> 4) * 10 + (b & 15)); };
	std::set<uint32_t> out;
	for (size_t at = 4; at + 14 <= sbi.size(); at += 14)
		out.insert(unbcd(sbi[at]) * 60 * 75 + unbcd(sbi[at + 1]) * 75 + unbcd(sbi[at + 2]));
	return out;
}

int main()
{
	using namespace fe::libcrypt;
	// The layout: "SBI\0", then 14 bytes a sector.
	const std::vector<uint8_t> none = sbiFor(0, false);
	check(none.size() == 4 && none[0] == 'S' && none[1] == 'B' && none[2] == 'I' && none[3] == 0,
			"an empty word: the header alone");
	check(sbiFor(0xffff, false).size() == 4 + 64 * 14, "all 16 bits, pairs: 64 sectors");
	check(sbiFor(0xffff, true).size() == 4 + 32 * 14, "all 16 bits, single: 32 sectors");
	// Bit 15: 14105 (03:08:05) and 14110, then 42045 (09:20:45) and 42050.
	const std::vector<uint8_t> top = sbiFor(0x8000, false);
	check(sectorsOf(top) == std::set<uint32_t>{ 14105, 14110, 42045, 42050 }, "bit 15, pairs: 14105/14110, 42045/42050");
	check(top[4] == 0x03 && top[5] == 0x08 && top[6] == 0x05 && top[7] == 1, "the first entry: 03:08:05, type 1");
	bool ff = true;
	for (int i = 8; i < 18; i++)
		ff = ff && top[i] == 0xff;
	check(ff, "the ten bytes of Q are 0xff, as pop-fe writes them");
	check(sectorsOf(sbiFor(1, true)) == std::set<uint32_t>{ 16167, 44312 }, "bit 0, single: 16167 and 44312");
	// The table.
	bool single = false;
	check(magicWord("SCES-00311", &single) == 34730 && single, "a single-sector disc of the table");
	check(magicWord("SCES-01431", &single) == 25927 && !single, "a pair disc of the table");
	check(magicWord("SLUS-00594") == 0, "a serial not in it");
	check(magicWord("") == 0, "no serial");
	std::vector<uint8_t> out;
	check(!provide("SLUS-00594", &out), "nothing for a game without a word");
	check(provide("SCES-00311", &out) && out == sbiFor(34730, true), "the .sbi for a serial of the table");

	// Redump's .sbi files, when given (SBI_DIR, <serial without '-'>.sbi): the
	// same sectors as made from the table.
	int compared = 0;
	if (const char *dir = std::getenv("SBI_DIR"))
		if (DIR *d = opendir(dir))
		{
			while (const dirent *e = readdir(d))
			{
				const std::string name = e->d_name;
				if (name.size() != 13 || name.substr(9) != ".sbi")
					continue;
				const std::string serial = name.substr(0, 4) + "-" + name.substr(4, 5);
				FILE *f = std::fopen((std::string(dir) + "/" + name).c_str(), "rb");
				std::vector<uint8_t> real;
				int c;
				while (f != nullptr && (c = std::fgetc(f)) != EOF)
					real.push_back((uint8_t)c);
				if (f != nullptr)
					std::fclose(f);
				bool one = false;
				const uint16_t word = magicWord(serial, &one);
				check(word != 0 && sectorsOf(real) == sectorsOf(sbiFor(word, one)), "the sectors of " + serial);
				compared++;
			}
			closedir(d);
		}
	if (compared > 0)
		std::printf("libcrypt: %d discs compared with their .sbi\n", compared);
	std::printf("libcrypt: %d checks, %d failed\n", checks, failures);
	return failures == 0 ? 0 : 1;
}
