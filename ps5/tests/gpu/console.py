#!/usr/bin/env python3
"""PSSwanStation - the comparison of console.sh.

    console.py OUT PS1_TESTS|- MODE,MODE... SCALE...

Modes 0 to 3: how many pixels of OUT/<run>-<mode>.vram differ from the
console's memory (PS1_TESTS/gpu/<test>/vram.png, colours only: the pictures
have no mask bit). Modes 16 and up: how many of the hardware renderer's
differ from the software renderer's, mask bit included.

SPDX-FileCopyrightText: 2026 Press5elect
SPDX-License-Identifier: GPL-3.0-or-later
"""
import struct
import sys
from pathlib import Path

from PIL import Image

TESTS = ["vram-to-vram-overlap", "texture-flip", "uv-interpolation", "clut-cache"]


def vram(path):
    data = path.read_bytes()
    return struct.unpack("<%dH" % (len(data) // 2), data)


def console(path):
    data = Image.open(path).convert("RGB").tobytes()
    return [(data[i] >> 3) | ((data[i + 1] >> 3) << 5) | ((data[i + 2] >> 3) << 10) for i in range(0, len(data), 3)]


def compared(mode):
    """The pixels a console picture is compared in, by part of the test."""
    if mode == 0:
        # Each square's inside, clear of the grid and the labels the original draws.
        for t in range(7):
            yield "row %d" % t, [(t * 42 + y) * 1024 + i * 42 + x
                                 for i in range(1, 22) for y in range(1, 30) for x in range(1, 41)]
    elif mode == 1:
        for name, x, y, w, h in (("plain", 0, 0, 256, 256), ("flip x", 260, 0, 256, 256), ("flip y", 0, 260, 256, 252),
                                 ("flip xy", 260, 260, 256, 252), ("small", 640, 260, 64, 64),
                                 ("small xy", 714, 260, 64, 64), ("quad", 640, 334, 64, 64),
                                 ("quad xy", 714, 334, 64, 64)):
            yield name, [(y + j) * 1024 + x + i for j in range(h) for i in range(w)]
    elif mode == 3:
        for t, name in enumerate(("kept", "cleared", "another", "4 to 8", "8 to 4", "15 to 4", "rsvd to 8", "4, 8 set")):
            yield name, [(84 + t * 16 + d) * 1024 + x for d in (0, 2, 4) for x in range(256)]
        yield "over edge", [246 * 1024 + x for x in range(256)]
    else:
        for name, x, y in (("uv", 0, 0), ("colour", 0, 256), ("dithered", 256, 256)):
            yield name, [(y + j) * 1024 + x + i for j in range(256) for i in range(256)]


def main():
    out, tests, modes, scales = Path(sys.argv[1]), sys.argv[2], sys.argv[3].split(","), sys.argv[4:]
    bad = 0
    for mode in map(int, modes):
        runs = ["sw"] + ["hw" + s for s in scales]
        data = {r: vram(out / ("%s-%d.vram" % (r, mode))) for r in runs}
        if mode < 16:
            if tests == "-":
                print("%-22s not compared: PS1_TESTS is not set" % TESTS[mode])
                continue
            want = console(Path(tests) / "gpu" / TESTS[mode] / "vram.png")
            for name, cells in compared(mode):
                counts = [sum((data[r][c] & 0x7FFF) != want[c] for c in cells) for r in runs]
                bad += any(counts)
                print("%-22s %-10s" % (TESTS[mode], name), " ".join("%s %-6d" % p for p in zip(runs, counts)))
        else:
            parts = "+".join(n for b, n in ((1, "mask"), (2, "draw"), (4, "wrap"), (8, "near"), (32, "palette"), (64, "edge"), (128, "polygon")) if mode & b) or "plain"
            for r in runs:
                if data[r][-2:] != (0x1543, 0x2ABC):
                    sys.exit("console test: %s-%d did not run to its end" % (r, mode))
            counts = [sum(a != b for a, b in zip(data["sw"], data[r])) for r in runs[1:]]
            bad += any(counts)
            print("%-22s %-10s" % ("random %d" % mode, parts), " ".join("%s %-6d" % p for p in zip(runs[1:], counts)))
    print("%d comparisons differ" % bad if bad else "all the same")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
