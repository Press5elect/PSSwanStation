/*
	PSSwanStation - a LibCrypt game's .sbi made from its magic word, for a disc
	image with none beside it (after sahlberg/pop-fe's create_sbi, LGPL-2.1,
	and DKWDRV, which plays these games on a PS2 by the same words).

	SPDX-FileCopyrightText: 2026 Press5elect
	SPDX-License-Identifier: GPL-3.0-or-later

	LibCrypt reads the sub-channel Q at 16 places near sector 14000 and the
	same 16 near sector 42000, and takes a place whose Q is altered as a 1:
	the 16 bits are the game's magic word. A disc alters one sector at each
	such place, or (most) the sector and the one 5 after it; the table says
	which, as Redump's .sbi of each disc has it (ps5/tools/make-libcrypt-
	table.py checks every word against its disc's .sbi). From the word the
	same list of sectors is made, each as pop-fe writes it (its position,
	type 1, ten bytes of 0xff): the emulator makes their CRCs wrong and keeps
	the last good position for them, so the bytes themselves are not read.
*/
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace fe::libcrypt
{
// The magic word for a serial ("SLES-02080"), or 0 when it is not known; and
// whether that disc alters one sector a place (else a pair).
uint16_t magicWord(const std::string& serial, bool *single = nullptr);
// The bytes of an .sbi for a magic word: its header and, for each bit that is
// 1, the sector near 14000 and the one near 42000 (each with the one 5 after
// it unless `single`), in the order of the disc.
std::vector<uint8_t> sbiFor(uint16_t word, bool single);
// What the emulator asks for (System::SetSBIProvider): the .sbi for a serial,
// said once in the boot log.
bool provide(const std::string& serial, std::vector<uint8_t>* sbi);
}
