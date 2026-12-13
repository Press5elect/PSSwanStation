#!/usr/bin/env python3
"""PSSwanStation - the MDEC deblocking test's movie picture.

encode.py OUT.blob OUT-original.png QSCALE DEPTH

Draws a 320x240 test picture (gradients, soft shapes, fine texture and a few
hard edges; nothing taken from any game) and codes it the way the console's
video decoder (MDEC) reads it, after psx-spx's description of the MDEC: 16x16
macroblocks in columns, top to bottom, left to right; each one Cr, Cb and four
Y blocks of 8x8; DCT coefficients quantized with the MPEG-1 intra matrix
(DC entry 2) and the quantizer scale QSCALE, run-length coded in zigzag order.

The blob is read by player.c from the ROM: a header (magic, depth, width,
height, words), the quant tables (32 words), the IDCT scale table (32 words)
and the MDEC command with its stream.

SPDX-FileCopyrightText: 2026 Press5elect
SPDX-License-Identifier: GPL-3.0-or-later
"""
import struct
import sys

import numpy as np
from PIL import Image

W, H = 320, 240

# MPEG-1 default intra quantizer matrix (ISO/IEC 11172-2), natural order.
INTRA = np.array([
    8, 16, 19, 22, 26, 27, 29, 34,
    16, 16, 22, 24, 27, 29, 34, 37,
    19, 22, 26, 27, 29, 34, 34, 38,
    22, 22, 26, 27, 29, 34, 37, 40,
    22, 26, 27, 29, 32, 35, 40, 48,
    26, 27, 29, 32, 35, 40, 48, 58,
    26, 27, 29, 34, 38, 46, 56, 69,
    27, 29, 35, 38, 46, 56, 69, 83], dtype=np.int64)

# Zigzag scan: the k-th coefficient's position in natural order.
ZIGZAG = [0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5,
          12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
          35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51,
          58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63]

QT = [int(INTRA[ZIGZAG[k]]) for k in range(64)]
QT[0] = 2

# Orthonormal DCT-II basis; the MDEC's scale table holds it times 65536.
BASIS = np.array([[(np.sqrt(0.125) if u == 0 else 0.5) * np.cos((2 * x + 1) * u * np.pi / 16)
                   for x in range(8)] for u in range(8)])


def picture():
    y, x = np.mgrid[0:H, 0:W].astype(np.float64)
    rng = np.random.default_rng(7)
    # sky: vertical gradient, blue to pale orange
    t = y / H
    r = 60 + 170 * t
    g = 90 + 110 * t
    b = 200 - 80 * t
    # soft discs (no hard edge): sun and clouds
    for cx, cy, rad, col in ((240, 60, 34, (255, 230, 150)), (90, 50, 40, (235, 235, 245)),
                             (150, 80, 30, (220, 225, 240))):
        d = np.sqrt((x - cx) ** 2 + (y - cy) ** 2)
        a = np.clip(1.2 - d / rad, 0, 1) ** 2
        r = r * (1 - a) + col[0] * a
        g = g * (1 - a) + col[1] * a
        b = b * (1 - a) + col[2] * a
    # hills: a smooth ridge line with shaded ground under it (anti-aliased edge)
    ridge = 150 + 18 * np.sin(x / 37.0) + 9 * np.sin(x / 13.0 + 1.0)
    a = np.clip(y - ridge + 0.5, 0, 1)
    shade = 0.75 + 0.25 * np.sin(x / 23.0) * np.cos(y / 17.0)
    # fine texture on the ground (grass-like noise, smoothed a little)
    noise = rng.normal(0, 1, (H, W))
    noise = (noise + np.roll(noise, 1, 0) + np.roll(noise, 1, 1)) / 3.0
    gr = (70 + 40 * shade + 10 * noise)
    gg = (110 + 50 * shade + 12 * noise)
    gb = (40 + 20 * shade + 6 * noise)
    r = r * (1 - a) + gr * a
    g = g * (1 - a) + gg * a
    b = b * (1 - a) + gb * a
    # a sign with hard edges and thin lines (real edges the filter must keep)
    sign = (x >= 30) & (x < 118) & (y >= 176) & (y < 222)
    r[sign], g[sign], b[sign] = 245, 240, 220
    for i in range(6):
        line = (x >= 38) & (x < 110) & (y >= 182 + i * 6) & (y < 184 + i * 6)
        r[line], g[line], b[line] = 30, 30, 40
    post = (x >= 70) & (x < 76) & (y >= 222)
    r[post], g[post], b[post] = 90, 60, 40
    img = np.stack([r, g, b], axis=-1)
    return np.clip(np.round(img), 0, 255).astype(np.uint8)


def dct(block):
    return BASIS @ block @ BASIS.T


def code_block(block, q):
    """RLE halfwords of one 8x8 block of signed values."""
    f = dct(block).reshape(64)
    out = []
    dc = int(np.round(f[0] / QT[0]))
    dc = max(-512, min(511, dc))
    out.append(((q & 0x3F) << 10) | (dc & 0x3FF))
    run = 0
    for k in range(1, 64):
        level = int(np.round(f[ZIGZAG[k]] * 8.0 / (QT[k] * q)))
        level = max(-512, min(511, level))
        if level == 0:
            run += 1
            continue
        out.append(((run & 0x3F) << 10) | (level & 0x3FF))
        run = 0
    out.append(0xFE00)
    return out


def main():
    out_blob, out_png, q, depth = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4])
    img = picture()
    Image.fromarray(img).save(out_png)
    rgb = img.astype(np.float64)
    yy = 0.299 * rgb[..., 0] + 0.587 * rgb[..., 1] + 0.114 * rgb[..., 2]
    cb = (rgb[..., 2] - yy) / 1.772
    cr = (rgb[..., 0] - yy) / 1.402
    halfwords = []
    for mx in range(0, W, 16):
        for my in range(0, H, 16):
            def sub(c):
                m = c[my:my + 16, mx:mx + 16]
                return m.reshape(8, 2, 8, 2).mean(axis=(1, 3))
            halfwords += code_block(sub(cr), q)
            halfwords += code_block(sub(cb), q)
            for oy, ox in ((0, 0), (0, 8), (8, 0), (8, 8)):
                halfwords += code_block(yy[my + oy:my + oy + 8, mx + ox:mx + ox + 8] - 128.0, q)
    # command word + parameters, padded with 0xFE00 to a whole number of 32-word DMA blocks
    if len(halfwords) % 2:
        halfwords.append(0xFE00)
    words = [halfwords[i] | (halfwords[i + 1] << 16) for i in range(0, len(halfwords), 2)]
    while (len(words) + 1) % 32:
        words.append(0xFE00FE00)
    command = 0x20000000 | (depth << 27) | len(words)
    stream = [command] + words

    qtab = bytes(QT) + bytes(QT)  # luma, then chroma
    scale = []
    for u in range(8):
        for x in range(8):
            scale.append(int(round(BASIS[u][x] * 65536)) & 0xFFFF)
    blob = struct.pack('<5I', 0x4D444543, depth, W, H, len(stream))
    blob += qtab
    blob += struct.pack('<64H', *scale)
    blob += struct.pack('<%dI' % len(stream), *stream)
    open(out_blob, 'wb').write(blob)
    print(f'encode: q={q} depth={depth} stream {len(stream)} words ({len(stream) * 4} bytes)')


if __name__ == '__main__':
    main()
