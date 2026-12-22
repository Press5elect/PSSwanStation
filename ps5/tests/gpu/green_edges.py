#!/usr/bin/env python3
"""PSSwanStation - "Green Edge Removal" (batch_filter_key.glslinc).

    ps5/tests/gpu/green_edges.py

A grey sprite with a pure green hole, and over it a sprite that fills the hole,
as some games build their backgrounds. Without a filter no green is seen. With
each filter it is, with the setting off; with it on there is none. Needs what
block_sizes.py needs. A few seconds.

SPDX-FileCopyrightText: 2026 Press5elect
SPDX-License-Identifier: GPL-3.0-or-later
"""
import sys
from concurrent.futures import ThreadPoolExecutor

import block_sizes as b

GREEN = 31 << 5
SIZE = 64


def grey(u, v):
    """A palette entry: 0 transparent, 1 the green, from 2 on greys."""
    return 2 + (u * 7 + v * 13) % 9


def hole(u, v):
    # A disc, a slanted bar, and a corner whose hole goes to the sprite's edge.
    return (u - 24) ** 2 + (v - 24) ** 2 < 150 or 0 <= u + v // 2 - 62 < 3 or (u > 47 and v > 40 + (u % 5))


def textures(_):
    # 8 bits (direct colours are not filtered above 1x).
    for x, texel in ((832, lambda u, v: 1 if hole(u, v) else grey(u, v)), (864, lambda u, v: grey(u, v) if hole(u, v) else 0)):
        yield b.upload(x, 0, SIZE // 2, SIZE, [texel(u, v) | texel(u + 1, v) << 8 for v in range(SIZE) for u in range(0, SIZE, 2)])
    yield b.upload(576, 300, 256, 1, [0, GREEN] + [n | n << 5 | n << 10 for n in range(8, 17)] + [0] * 245)


def draw(x, y):
    clut = (300 << 6 | 576 // 16) << 16
    return [[0xE1000400 | 1 << 7 | 832 // 64], *([0x65000000, y << 16 | x, clut | u, SIZE << 16 | SIZE] for u in (0, 64))]


def main():
    b.OUT = b.OUT.parent / "gpu-green-edges"
    b.OUT.mkdir(parents=True, exist_ok=True)
    b.textures = textures
    rom = b.build([(("sprites", 1, 1, False, False, SIZE, SIZE, draw), 16, 16)], "green")
    runs = [(f, scale, on) for scale in (1, 4) for f in ("Nearest", "Bilinear", "BilinearBinAlpha", "JINC2", "xBR") for on in (False, True)]

    def green(r):
        f, scale, on = r
        vram = b.run("%s-%d-%s" % r, rom, scale, options=('GPU_TextureFilter = "%s"' % f, 'GPU_GreenEdgeRemoval = "%s"' % str(on).lower()))
        area = [vram[y * 1024 + x] for y in range(16, 16 + SIZE) for x in range(16, 16 + SIZE)]
        return sum((c >> 5 & 31) > (c & 31) + 1 for c in area), area
    with ThreadPoolExecutor(4) as pool:
        got = dict(zip(runs, pool.map(green, runs)))
    failed = 0
    for (f, scale, on), (count, area) in got.items():
        if f == "Nearest":
            ok = count == 0 and area == got[f, scale, False][1]
        else:
            ok = count == 0 if on else (count > 0 or scale == 1)
        failed += not ok
        print("%-17s %dx %-4s %4d green pixels%s" % (f, scale, "on" if on else "off", count, "" if ok else "  FAIL"))
    print("green edges: %s" % ("FAILED" if failed else "passed"))
    sys.exit(failed != 0)


if __name__ == "__main__":
    main()
