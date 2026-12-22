#!/usr/bin/env python3
"""PSSwanStation - the comparison of programs.sh: OUT PS1_TESTS PROGRAM...

The software renderer is to match the console to the pixel; the hardware one
may be a step of 1 in 31 off (the console's cut off colour steps).

SPDX-FileCopyrightText: 2026 Press5elect
SPDX-License-Identifier: GPL-3.0-or-later
"""
import struct
import sys

from PIL import Image

out, tests, programs = sys.argv[1], sys.argv[2], sys.argv[3:]
wrong = 0


def compared(name, x, y):
    if name == "transparency":  # beside its screen is what the program before left
        return x < 320 and y < 240
    if name == "lines":  # two lines end in a colour the program never sets
        return not (y in range(140, 172) and x - y in (10, 70))
    return True


for name in programs:
    console = Image.open(f"{tests}/gpu/{name}/vram.png").convert("RGB").tobytes()
    for renderer, allowed in (("Software", 0), ("Vulkan", 1)):
        try:
            with open(f"{out}/{renderer}-{name}/vram", "rb") as f:
                ours = struct.unpack("<524288H", f.read())
        except OSError:
            wrong += 1
            print(f"BAD  {name:18} {renderer}: no video memory written")
            continue
        steps = []
        for i, p in enumerate(ours):
            if compared(name, i % 1024, i // 1024):
                step = max(abs((p >> 5 * c & 31) - (console[i * 3 + c] >> 3)) for c in range(3))
                if step:
                    steps.append(step)
        bad = max(steps, default=0) > allowed
        wrong += bad
        print(f"{'BAD ' if bad else 'ok  '} {name:18} {renderer}: {len(steps)} pixels differ, by up to {max(steps, default=0)}")
print(f"{wrong} wrong" if wrong else "all as on the console")
sys.exit(wrong != 0)
