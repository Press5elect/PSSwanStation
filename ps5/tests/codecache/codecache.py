#!/usr/bin/env python3
"""PSSwanStation - the numbers codecache.c left in video memory against those
the program must give. With 8 MB of memory there are no mirrors:
1 is not called, 7 is 2, and 9 finds what was there.

  codecache.py RUN.vram...

SPDX-FileCopyrightText: 2026 Press5elect
SPDX-License-Identifier: GPL-3.0-or-later"""
import pathlib
import struct
import sys

CHECKS = [
    ("code written over", 0x12),
    ("called at a mirror of its place", 0x34),
    ("above the first 2 MB", 0x56),
    ("a jump in a jump's delay slot", 0x78),
    ("over a page's edge, one side changed", sum(range(40)) + 40 * 100),
    ("then the other side", 2 * 39 + 500),
    ("up to a page's end, data after it", 50 * 9 + sum(range(50))),
    ("the first page of a mirror", 1),
    ("at the memory's end", 0xAB),
    ("2 MB above code that has run", 24 * 256 + 0x22),
]

wrong = 0
for path in sys.argv[1:]:
    name = pathlib.Path(path).stem
    got = struct.unpack("<%dI" % len(CHECKS), open(path, "rb").read(len(CHECKS) * 4))
    for (what, want), have in zip(CHECKS, got):
        if name.endswith("8MB"):
            if "called at a mirror" in what:
                want = 0
            if "first page" in what:
                want = 2
            if "2 MB above code" in what:
                want = 24 * 256 + 0x11
        good = have == want
        wrong += not good
        print("%s %s: %-38s %d, the program's %d" % ("ok  " if good else "BAD ", name, what, have, want))
print("%d wrong" % wrong if wrong else "all as the program says")
sys.exit(1 if wrong else 0)
