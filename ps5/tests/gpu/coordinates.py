#!/usr/bin/env python3
"""PSSwanStation - where primitives land: positions that wrap, one-pixel quads, MSAA at 1x.

    ps5/tests/gpu/coordinates.py

Positions have 11 bits on the console: a polygon or line left of -1024, or above it, is drawn
2048 further on. A quad one pixel high shows the texture's row at its top corners, and one a pixel
wide the column at its left ones, however far away the other corners' texels are. And with MSAA a
shape of whole pixels covers whole pixels, at 1x too. The Vulkan renderer against the software one,
to the bit. Needs what block_sizes.py needs. Some seconds.

SPDX-FileCopyrightText: 2026 Press5elect
SPDX-License-Identifier: GPL-3.0-or-later
"""
import sys
from concurrent.futures import ThreadPoolExecutor

import block_sizes as b

PAGE = 832 // 64 | 1 << 7
CLUT = (300 << 6 | 576 // 16) << 16


def textures(_):
    yield b.upload(832, 0, 128, 256, [(v + 1) % 256 | ((v + 1) % 256) << 8 for v in range(256) for _ in range(128)])
    yield b.upload(576, 300, 256, 1, [0] + [n & 31 | (n >> 3) << 5 | 0x4000 for n in range(1, 256)])
    # The same page turned: a colour a column.
    yield b.upload(704, 0, 128, 256, [(u + 1) % 256 | ((u + 2) % 256) << 8 for _ in range(256) for u in range(0, 256, 2)])


def xy(x, y):
    return (y & 0x7FF) << 16 | (x & 0x7FF)


def offset(x, y):
    return [0xE5000000 | (y & 0x7FF) << 11 | (x & 0x7FF)]


def moved(words, ox=-1024, oy=-1024):
    """Drawn with an offset, back to none after."""
    return lambda x, y: [offset(ox, oy), *words(x - 2048 - ox if ox else x, y - 2048 - oy if oy else y), offset(0, 0)]


def quad(x, y, w=40, h=30):
    return [[0x28208040, xy(x, y), xy(x + w, y), xy(x, y + h), xy(x + w, y + h)]]


def triangle(x, y):
    return [[0x30FF0000, xy(x, y), 0x00FF00, xy(x + 40, y + 10), 0x0000FF, xy(x + 5, y + 30)]]


def lines(x, y):
    return [[0x40FFFFFF, xy(x, y), xy(x + 40, y + 13)], [0x50FF0000, xy(x + 40, y + 5), 0xFF, xy(x, y + 30)]]


def polyline(x, y):
    return [[0x4840FF40, xy(x, y), xy(x + 40, y + 7), xy(x + 3, y + 30), 0x55555555]]


def textured(points, page=PAGE):
    def words(x, y):
        out = [0x2D808080]
        for i, (px, py, u, v) in enumerate(points):
            out += [xy(x + px, y + py), (CLUT if i == 0 else page << 16 if i == 1 else 0) | v << 8 | u]
        return [out]
    return words


def rows(flip):
    left, right = (40, 0) if flip else (0, 40)

    def words(x, y):
        out = []
        for n in range(16):
            v = 8 * n + 3
            out += textured([(0, 0, left, v), (40, 0, right, v), (0, 1, left, v + 90), (40, 1, right, v + 90)])(x, y + n)
        return out
    return words


def columns(x, y):
    out = []
    for n in range(16):
        u = 8 * n + 3
        out += textured([(0, 0, u, 0), (1, 0, u + 90, 0), (0, 30, u, 30), (1, 30, u + 90, 30)], 704 // 64 | 1 << 7)(x + n, y)
    return out


# (name, words, whole pixels: exact above 1x too. The shaded triangles have slopes, and at 1x a colour may be a step
# off: the console's colour steps are cut off.)
CASES = [("quad, left of -1024", moved(quad, -1024, 0), True), ("quad, above -1024", moved(quad, 0, -1024), True),
         ("quad, both", moved(quad), True),
         ("triangle, wrapped", moved(triangle), False), ("triangle", triangle, False),
         ("lines, wrapped", moved(lines), True),
         ("polyline, wrapped", moved(polyline), True),
         ("textured quad, wrapped", moved(textured([(0, 0, 0, 0), (40, 0, 40, 0), (0, 30, 0, 30), (40, 30, 40, 30)])), True),
         ("quad beyond 1023 (nothing)", lambda x, y: [offset(1000, 0), *quad(x + 200, y), offset(0, 0)], True),
         ("quad", quad, True), ("lines", lines, True), ("polyline", polyline, True),
         ("textured quad", textured([(0, 0, 0, 0), (40, 0, 40, 0), (0, 30, 0, 30), (40, 30, 40, 30)]), True),
         ("textured quad, flipped", textured([(0, 0, 40, 30), (40, 0, 0, 30), (0, 30, 40, 0), (40, 30, 0, 0)]), True),
         ("rows of one pixel", rows(False), True), ("rows of one pixel, flipped", rows(True), True),
         ("columns of one pixel", columns, True),
         ("sprite", lambda x, y: [[0xE1000400 | PAGE], [0x65808080, xy(x, y), CLUT | 5, 30 << 16 | 40]], True),
         ("sprite, flipped", lambda x, y: [[0xE1000400 | PAGE | 3 << 12], [0x65808080, xy(x, y), CLUT | 60 << 8 | 61, 30 << 16 | 40],
                                           [0xE1000400 | PAGE]], True)]


def main():
    b.OUT = b.OUT.parent / "gpu-coordinates"
    b.OUT.mkdir(parents=True, exist_ok=True)
    b.textures = textures
    places = [(8 + n % 8 * 60, 8 + n // 8 * 50) for n in range(len(CASES))]
    sheet = [((name, 1, 1, False, False, 44, 34, words), x, y) for (name, words, _), (x, y) in zip(CASES, places)]
    rom = b.build(sheet, "coordinates")
    runs = {"software": (1, ('GPU_Renderer = "Software"',)), "1x": (1, ()), "4x": (4, ()),
            "1x MSAA": (1, ('GPU_MSAA = "4"',)), "4x MSAA": (4, ('GPU_MSAA = "4"',)),
            "1x MSAA Bilinear": (1, ('GPU_MSAA = "4"', 'GPU_TextureFilter = "Bilinear"')),
            "4x Bilinear": (4, ('GPU_TextureFilter = "Bilinear"',))}
    with ThreadPoolExecutor(4) as pool:
        vram = dict(zip(runs, pool.map(lambda n: b.run(n.replace(" ", "-"), rom, runs[n][0], options=runs[n][1]), runs)))
    failed = 0
    for n in list(runs)[1:]:
        bad = []
        for (name, _, whole), (x, y) in zip(CASES, places):
            if n != "1x" and not whole or "Bilinear" in n and "textured" in name + "sprite" * ("sprite" in name):
                continue
            if "Bilinear" in n and ("rows" in name or "columns" in name or "sprite" in name):
                continue
            wrong = sum(any(abs((vram[n][py * 1024 + px] >> c & 31) - (vram["software"][py * 1024 + px] >> c & 31)) > (not whole)
                            for c in (0, 5, 10))
                        for py in range(y - 2, y + 36) for px in range(x - 2, x + 46))
            if wrong:
                bad.append("%s %d" % (name, wrong))
        drawn = [name for (name, _, _), (x, y) in zip(CASES, places) if "nothing" not in name and
                 len({vram["software"][py * 1024 + px] for py in range(y, y + 30) for px in range(x, x + 40)}) < 2 and
                 vram["software"][(y + 5) * 1024 + x + 5] == b.BACKGROUND]
        bad += ["%s: not drawn by the software renderer" % d for d in drawn]
        failed += len(bad)
        print("%-17s %s" % (n, "passed" if not bad else "FAILED (pixels wrong): " + ", ".join(bad)))
    sys.exit(failed != 0)


if __name__ == "__main__":
    main()
