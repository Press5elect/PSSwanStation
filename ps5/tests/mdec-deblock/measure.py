#!/usr/bin/env python3
"""PSSwanStation - measures an MDEC deblocking test run.

measure.py ORIGINAL.png VRAM DEPTH [OUT.png]

Reads the 320x240 picture from the video memory dump (15-bit or 24-bit at
the top left) and compares it with the picture before coding:

  psnr       over the whole picture, dB (higher is closer to the original)
  psnr_edges over the pixels within two of a hard edge of the sign (the real
             edges a deblocking filter must not soften)
  blockiness mean step across the 8-pixel block grid divided by the mean step
             between the other neighbouring pixels, in brightness, minus the
             same ratio for the original (0: no more step at block edges than
             the picture itself has)

SPDX-FileCopyrightText: 2026 Press5elect
SPDX-License-Identifier: GPL-3.0-or-later
"""
import sys

import numpy as np
from PIL import Image

W, H = 320, 240


def read(vram_path, depth):
    v = np.fromfile(vram_path, dtype='<u2').reshape(512, 1024)
    if depth == 2:
        raw = v[:H, :W * 3 // 2].copy().view(np.uint8).reshape(H, W * 3)
        return raw.reshape(H, W, 3).astype(np.float64)
    p = v[:H, :W].astype(np.uint32)
    r = (p & 31) << 3
    g = ((p >> 5) & 31) << 3
    b = ((p >> 10) & 31) << 3
    return np.stack([r, g, b], axis=-1).astype(np.float64)


def luma(img):
    return 0.299 * img[..., 0] + 0.587 * img[..., 1] + 0.114 * img[..., 2]


def blockiness(img):
    y = luma(img)
    dx = np.abs(np.diff(y, axis=1))  # step between column c and c+1
    dy = np.abs(np.diff(y, axis=0))
    gx = (np.arange(W - 1) % 8) == 7
    gy = (np.arange(H - 1) % 8) == 7
    grid = (dx[:, gx].mean() + dy[gy, :].mean()) / 2
    other = (dx[:, ~gx].mean() + dy[~gy, :].mean()) / 2
    return grid / other


def psnr(a, b, mask=None):
    d = (a - b) ** 2
    if mask is not None:
        d = d[mask]
    mse = d.mean()
    return 99.0 if mse == 0 else 10 * np.log10(255.0 ** 2 / mse)


def main():
    orig = np.asarray(Image.open(sys.argv[1]).convert('RGB')).astype(np.float64)
    depth = int(sys.argv[3])
    img = read(sys.argv[2], depth)
    if len(sys.argv) > 4:
        Image.fromarray(img.astype(np.uint8)).save(sys.argv[4])
    # pixels near the sign's hard edges (see encode.py)
    y, x = np.mgrid[0:H, 0:W]
    sign = (x >= 30) & (x < 118) & (y >= 176) & (y < 222)
    edge = np.zeros((H, W), bool)
    for dyy in range(-2, 3):
        for dxx in range(-2, 3):
            edge |= np.roll(np.roll(sign, dyy, 0), dxx, 1) != sign
    print(f'psnr={psnr(img, orig):.3f} psnr_edges={psnr(img, orig, edge):.3f} '
          f'blockiness={blockiness(img) - blockiness(orig):.4f}')


if __name__ == '__main__':
    main()
