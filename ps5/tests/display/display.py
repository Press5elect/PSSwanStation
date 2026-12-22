#!/usr/bin/env python3
"""PSSwanStation - checks the screens run.sh took of display.c.

SPDX-FileCopyrightText: 2026 Press5elect
SPDX-License-Identifier: GPL-3.0-or-later
"""
import sys
from collections import Counter

from PIL import Image

out, names = sys.argv[1], sys.argv[2:]
wrong = 0


def check(ok, what, how):
    global wrong
    wrong += not ok
    print(f"{'ok  ' if ok else 'BAD '} {what:42} {how}")


for name in names:
    shots = {}
    for shot in ("movie", "on", "off", "again", "white", "edge"):
        try:
            shots[shot] = Image.open(f"{out}/root-{name}/{shot}.png").convert("RGB")
        except OSError:
            sys.exit(f"display test: {name} took no picture '{shot}'")
    movie = shots["movie"]
    left, top, right, bottom = movie.convert("L").getbbox()
    # Its outermost columns are half border.
    pixels = Counter(movie.crop((left + 1, top, right - 1, bottom)).get_flattened_data())
    worst = max(max(abs(v - 128) for v in p) for p in pixels)
    other = sum(n for p, n in pixels.items() if max(abs(v - 128) for v in p) > 1)
    check(other == 0, f"{name}: a grey movie is grey to its edges", f"{other} pixels are not, by up to {worst}")
    for shot, wanted in (("on", (0, 255, 0)), ("off", (0, 0, 0)), ("again", (0, 255, 0)),
                         ("white", (255, 255, 255)), ("edge", (0xC1, 0x42, 0x23))):
        seen = shots[shot].getpixel((shots[shot].width // 2, shots[shot].height // 2))
        check(all(abs(a - b) <= 1 for a, b in zip(seen, wanted)), f"{name}: display {shot}", f"{seen}, console {wanted}")
    edge = shots["edge"]
    left, top, right, bottom = edge.convert("L").getbbox()
    # The colours of a pixel cut by the screen's own scaling mix with the border.
    pixels = Counter(edge.crop((left + 3, top + 3, right - 3, bottom - 1)).get_flattened_data())
    other = sum(n for p, n in pixels.items() if max(abs(a - b) for a, b in zip(p, (0xC1, 0x42, 0x23))) > 1)
    check(other == 0, f"{name}: a movie across memory's edge", f"{other} pixels are others")
print(f"{wrong} wrong" if wrong else "all as on the console")
sys.exit(wrong != 0)
