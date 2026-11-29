#!/usr/bin/env python3
# PSSwanStation: ps5/src/libcrypt_magic.inc, the LibCrypt magic words by serial,
# from sahlberg/pop-fe's gamedb.py (LGPL-2.1).
#
#   python3 -I ps5/tools/make-libcrypt-table.py POP_FE/gamedb.py REVISION SBI_DIR > ps5/src/libcrypt_magic.inc
#
# The file is read as data (its `libcrypt = {...}` literal, with ast.literal_eval),
# never run. Serials are written as the emulator names them (SLES-02080); a magic
# word of 0 is left out (no sector to replace). SBI_DIR holds Redump's .sbi of each
# disc, named by pop-fe's key (SCES00311.sbi, from redump.org/disc/<id>/sbi/, the
# id in pop-fe's url): each is checked against its magic word, and tells whether the
# disc alters one sector a bit or a pair (the sector and the one 5 after it). Only
# that flag goes into the table; the .sbi files are never committed. The comparison
# with the emulator's own list of LibCrypt serials (src/core/libcrypt_game_codes.cpp)
# goes to stderr.
#
# SPDX-FileCopyrightText: 2026 Press5elect
# SPDX-License-Identifier: GPL-3.0-or-later
import ast
import os
import re
import sys

gamedb, revision, sbi_dir = sys.argv[1], sys.argv[2], sys.argv[3]
src = open(gamedb, encoding="utf-8").read()
start = src.index("\nlibcrypt = {") + 1
i = src.index("{", start)
depth = 0
for j in range(i, len(src)):
    if src[j] == "{":
        depth += 1
    elif src[j] == "}":
        depth -= 1
        if depth == 0:
            break
table = ast.literal_eval(src[i:j + 1])

# The position of each bit's sector, near 14000 and near 42000 (bit 0 first).
R1 = [16167, 16101, 16031, 15919, 15628, 15378, 15312, 15242, 15130, 15056, 14899, 14649, 14579, 14485, 14231, 14105]
R2 = [44312, 44159, 44054, 43963, 43634, 43408, 43354, 43289, 43177, 43012, 42813, 42671, 42580, 42432, 42166, 42045]


def kind_of(key, word):
    data = open(os.path.join(sbi_dir, key + ".sbi"), "rb").read()
    if data[:4] != b"SBI\0":
        sys.exit("make-libcrypt-table: %s.sbi is not an .sbi" % key)
    bcd = lambda b: (b >> 4) * 10 + (b & 15)
    sectors = {bcd(data[a]) * 4500 + bcd(data[a + 1]) * 75 + bcd(data[a + 2]) for a in range(4, len(data) - 13, 14)}
    single = {s for b in range(16) if word & (1 << b) for s in (R1[b], R2[b])}
    pairs = single | {s + 5 for s in single}
    if sectors == single:
        return 1
    if sectors == pairs:
        return 0
    sys.exit("make-libcrypt-table: %s.sbi does not match its magic word %d" % (key, word))


words = {}
for key, value in table.items():
    m = re.fullmatch(r"([A-Z]{4})[-_]?(\d{3})\.?(\d{2})", key)
    if not m:
        sys.exit("make-libcrypt-table: an odd serial in gamedb.py: %r" % key)
    word = value.get("magic_word") or 0
    if word:
        words["%s-%s%s" % (m.group(1), m.group(2), m.group(3))] = (word, kind_of(key, word))

core_list = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "src", "core", "libcrypt_game_codes.cpp")
core = set(re.findall(r'"([A-Z]{4}-\d{5})"', open(core_list).read()))
print("make-libcrypt-table: %d single-sector discs" % sum(k for _, k in words.values()), file=sys.stderr)
print("make-libcrypt-table: %d magic words; %d of the emulator's %d LibCrypt serials have one; %d not in its list"
      % (len(words), len(core & set(words)), len(core), len(set(words) - core)), file=sys.stderr)

print("// PSSwanStation - LibCrypt magic words by serial, from sahlberg/pop-fe gamedb.py (%s," % revision)
print("// LGPL-2.1; the words are redump.org's, as pop-fe and DKWDRV credit them). Serials whose")
print("// magic word is 0 are left out. The third field is 1 for a disc that alters one sector a bit,")
print("// 0 for one that alters a pair, as Redump's .sbi of each disc has it. Made by")
print("// ps5/tools/make-libcrypt-table.py; do not edit by hand.")
print("// SPDX-FileCopyrightText: 2026 Press5elect")
print("// SPDX-License-Identifier: GPL-3.0-or-later")
for serial in sorted(words):
    print('{ "%s", %d, %d },' % (serial, words[serial][0], words[serial][1]))
