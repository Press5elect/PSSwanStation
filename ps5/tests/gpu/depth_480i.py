#!/usr/bin/env python3
"""PSSwanStation - PGXP's depth buffer in 480 interlaced lines with one buffer (depth_480i.c).

    ps5/tests/gpu/depth_480i.py

Needs what block_sizes.py needs. A few seconds.

SPDX-FileCopyrightText: 2026 Press5elect
SPDX-License-Identifier: GPL-3.0-or-later
"""
import sys

import block_sizes as b


def main():
    b.OUT = b.OUT.parent / "gpu-depth-480i"
    b.OUT.mkdir(parents=True, exist_ok=True)
    rom = b.build([], "depth", program=b.HERE / "depth_480i.c")
    pgxp = ('GPU_PGXPEnable = "true"',)
    failed = 0
    # Without the depth buffer the order decides: the far square over the near one.
    for name, options, right in (("off", pgxp, 31 << 10), ("on", (*pgxp, 'GPU_PGXPDepthBuffer = "true"'), 31 << 5)):
        for scale in (1, 4):
            vram = b.run("%s-%d" % (name, scale), rom, scale, options=options)
            got = [vram[240 * 1024 + x] & 0x7FFF for x in (80, 240)]
            ok = got == [31 << 10, right]
            failed += not ok
            print("depth buffer %-3s %dx  %s" % (name, scale, "passed" if ok else "FAILED: left %04x, right %04x" % tuple(got)))
    sys.exit(failed != 0)


if __name__ == "__main__":
    main()
