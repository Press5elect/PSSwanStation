"""dma.py DUMP...: check what dma.c left in video memory (see there).

SPDX-FileCopyrightText: 2026 Press5elect
SPDX-License-Identifier: GPL-3.0-or-later
"""
import struct
import sys

WANTED = (
    ("ordering table's control at the start: bit 1", 0x00000002),
    ("its bits that can be written", 0x50000002),
    ("its bits all written 0", 0x00000002),
    ("ordering table asked for in blocks, forward", 1),
    ("ordering table asked for as a list", 1),
    ("its control after the transfer", 0x00000002),
    ("its address after the transfer: the start", 0x00010010),
    ("no flag with the master enable off", 0x00400000),
    ("flags with both enables on", 0xC0C00000),
    ("and an interrupt", 8),
    ("a flag stays with its enable off again", 0xC0800000),
    ("no interrupt while the master flag stays up", 0),
    ("flag cleared", 0x00C00000),
    ("then there is an interrupt", 8),
    ("master flag down with the master enable off", 0x40400000),
    ("an interrupt when it is switched on", 8),
    ("bit 15 raises the master flag", 0x80008000),
    ("and an interrupt", 8),
    ("list with the end marker: ends", 1),
    ("its address: the marker", 0x00FFFFFF),
    ("no error", 0),
    ("list with another end (bit 23): ends", 1),
    ("blocks from an odd address: end", 1),
    ("the end address is a word's", 0x00012080),
    ("sound transfer beside an endless list: ends", 1),
    ("the list goes on", 1),
    ("ran to the end", 0x12345678),
)

bad = 0
for path in sys.argv[1:]:
    with open(path, "rb") as f:
        got = struct.unpack("<%dI" % len(WANTED), f.read(4 * len(WANTED)))
    print(path)
    for (name, want), v in zip(WANTED, got):
        bad += v != want
        print("%-4s %-46s %08X%s" % ("ok" if v == want else "BAD", name, v, "" if v == want else "   (console: %08X)" % want))
print("%d wrong" % bad if bad else "all as on the console")
sys.exit(bad != 0)
