"""bus.py DUMP...: check what bus.c left in video memory (see there).

SPDX-FileCopyrightText: 2026 Press5elect
SPDX-License-Identifier: GPL-3.0-or-later
"""
import struct
import sys

WANTED = (
    ("base address register: bits 24-31 always 1Fh", 0x1FE23400),
    ("base address register put back", 0x1F000000),
    ("DMA length, lower half written", 0x00100033),
    ("DMA length, upper half written", 0x00440033),
    ("DMA length, one byte written", 0x00445533),
    ("DMA address, 16-bit write: the whole register", 0x00123450),
    ("DMA control read at its mirror", 0x00000401),
    ("DMA control written at its mirror", 0x00000201),
    ("sound chip, odd byte written: ignored", 0x1234),
    ("sound chip, even byte written: 16 bits", 0x2345),
    ("pad port, mode and control in one read", 0x1003000D),
    ("serial port, mode and control in one read", 0x0023004E),
    ("BIOS read speed", None),
    ("expansion read speed, as the BIOS's", None),
    ("nothing behind the memory control registers", 0),
    ("ran to the end", 0x12345678),
)

bad = 0
for path in sys.argv[1:]:
    with open(path, "rb") as f:
        got = struct.unpack("<%dI" % len(WANTED), f.read(4 * len(WANTED)))
    print(path)
    for (name, want), v in zip(WANTED, got):
        if name.startswith("expansion"):
            want = got[12]
            good = abs(v - want) <= 2
        else:
            good = want is None or v == want
        bad += not good
        print("%-4s %-48s %08X%s" % ("ok" if good else "BAD", name, v, "" if good else "   (console: %08X)" % want))
print("%d wrong" % bad if bad else "all as on the console")
sys.exit(bad != 0)
