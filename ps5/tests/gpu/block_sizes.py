#!/usr/bin/env python3
"""PSSwanStation - HD texture blocks on primitives of every size in blocks.

    ps5/tests/gpu/block_sizes.py

Every block of a 4-bit, an 8-bit and a 15-bit texture page is one colour of its
own, and so is its picture in the pack (some have none). The Vulkan renderer
draws rectangles, quads and triangles reading 1 x 1 to 8 x 8 blocks, first
writing the blocks out, then without a pack and with one: with it, every pixel
must be the one without, its colour exchanged for the picture's. The blended ones
(added to the background) show a pixel drawn twice, or not at all.

Above 1x video memory is read averaged down to 1x, and a turned shape's edges and
seams are mixtures: there only pixels among their like count. So the scenes are
drawn once more with textures of one colour and a pack of another: the same, to
the bit and everywhere, as textures of that other colour without a pack.

Needs the PC build, clang, ld.lld, llvm-objcopy, Pillow. Environment: HOST the
folder of the PC build (build-host), OUT a folder for the results.

SPDX-FileCopyrightText: 2026 Press5elect
SPDX-License-Identifier: GPL-3.0-or-later
"""
import array
import os
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from PIL import Image

HERE = Path(__file__).resolve().parent
SRC = HERE.parents[2]
GUEST = SRC / "tests" / "guest"
HOST = Path(os.environ.get("HOST", SRC / "build-host")).resolve()
OUT = Path(os.environ.get("OUT", HOST / "gpu-block-sizes")).resolve()

# bits: block's texels across and down, blocks across and down, the page's X, halfwords across
SHAPES = {4: (64, 64, 4, 4, 960, 64), 8: (32, 64, 8, 4, 832, 128), 15: (32, 32, 8, 8, 576, 256)}
# Not in rows next to each other: with MSAA lavapipe lets an upload write into the row above it, past its scissor.
CLUT = {4: (576, 300), 8: (576, 310), 15: (0, 0)}
BACKGROUND = 4 | 4 << 5 | 4 << 10
DRAW_W, DRAW_H = 560, 512


def texel(index):
    return (index & 7) | (index >> 3) << 5 | 2 << 10 | 0x8000


def picture(index):
    """The picture's colour, None for a block without one."""
    return None if index % 5 == 3 else (8 + (index & 7)) | (8 + (index >> 3)) << 5 | 5 << 10 | 0x8000


def upload(x, y, w, h, halfwords):
    words = [0xA0000000, y << 16 | x, h << 16 | w]
    words += [halfwords[i] | halfwords[i + 1] << 16 for i in range(0, w * h, 2)]
    return words


def page_index(bits, u, v):
    bw, bh, across = SHAPES[bits][:3]
    return u // bw + v // bh * across


def textures(uniform):
    for bits, (_, _, across, down, x, width) in SHAPES.items():
        half = []
        for v in range(256):
            for h in range(width):
                if uniform is not None:
                    half.append(uniform if bits == 15 else 0)
                elif bits == 15:
                    half.append(texel(page_index(15, h, v)))
                else:
                    index = page_index(bits, h * 16 // bits, v)
                    half.append(index * (0x1111 if bits == 4 else 0x0101))
        yield upload(x, 0, width, 256, half)
        if bits != 15:
            n = 1 << bits
            yield upload(*CLUT[bits], n, 1, [uniform] * n if uniform is not None else [texel(i) if i < across * down else 0x7FFF for i in range(n)])


# (bits, first texel, size in texels)
READS = [(4, 60, 10, 70, 20), (4, 10, 60, 20, 70), (4, 60, 60, 70, 70), (4, 60, 60, 136, 136), (4, 20, 20, 80, 60),
         (4, 5, 5, 40, 40),
         (8, 30, 50, 197, 24), (8, 30, 60, 36, 70), (8, 40, 40, 50, 60), (8, 0, 0, 255, 100),
         (15, 30, 30, 197, 197), (15, 30, 30, 36, 36), (15, 40, 40, 40, 40), (15, 30, 5, 100, 20)]


def cases():
    """(name, blocks across, blocks down, pack used, blended, width, height, words(x, y))"""
    out = []
    for bits, u, v, w, h in READS:
        bw, bh = SHAPES[bits][:2]
        across, down = (u + w - 1) // bw - u // bw + 1, (v + h - 1) // bh - v // bh + 1
        clut = (CLUT[bits][1] << 6 | CLUT[bits][0] // 16) << 16
        page = SHAPES[bits][4] // 64 | 1 << 5 | {4: 0, 8: 1, 15: 2}[bits] << 7
        small = w * h < 12000
        name = "%d-bit %dx%d" % (bits, across, down)

        def rect(x, y, semi=0, before=(), after=(), page=page, u=u, v=v, w=w, h=h, clut=clut):
            return [*before, [0xE1000400 | page], [0x65000000 | semi << 25, y << 16 | x, clut | v << 8 | u, h << 16 | w],
                    *after]

        def poly(x, y, points, uvs, semi=0, page=page, clut=clut):
            words = [(0x2D000000 if len(points) == 4 else 0x25000000) | semi << 25]
            for i, ((px, py), (tu, tv)) in enumerate(zip(points, uvs)):
                words += [(y + py) << 16 | (x + px), (clut if i == 0 else page << 16 if i == 1 else 0) | tv << 8 | tu]
            return [words]

        uvs = [(u, v), (u + w, v), (u, v + h), (u + w, v + h)]
        qw, qh = (w * 3 // 4, h * 3 // 4) if small else (w // 2, h // 2)
        out.append((name + " rectangle", across, down, True, False, w, h, rect))
        out.append((name + " quad", across, down, True, False, qw, qh,
                    lambda x, y, p=poly, a=qw, b=qh, t=uvs: p(x, y, [(0, 0), (a, 0), (0, b), (a, b)], t)))
        # Turned: no edge along an axis, and the two triangles of different slopes.
        out.append((name + " turned quad, blended", across, down, True, True, qw, qh,
                    lambda x, y, p=poly, a=qw, b=qh, t=uvs:
                    p(x, y, [(a // 5, 0), (a, b // 6), (0, b * 3 // 4), (a * 5 // 6, b)], t, 1)))
        if not small:
            continue
        out.append((name + " rectangle, blended", across, down, True, True, w, h,
                    lambda x, y, r=rect: r(x, y, 1)))
        out.append((name + " triangle", across, down, True, False, qw, qh,
                    lambda x, y, p=poly, a=qw, b=qh, t=uvs: p(x, y, [(0, 0), (a, 0), (a // 3, b)], t[:3])))
        out.append((name + " rectangle, mask set and tested", across, down, True, True, w, h,
                    lambda x, y, r=rect: r(x, y, 1, [[0xE6000003]], [[0xE6000000]])))
        out.append((name + " rectangle, flipped", across, down, True, False, w, h,
                    lambda x, y, r=rect, g=page, a=(u + w - 1) | 1, b=v + h - 1: r(x, y, page=g | 3 << 12, u=a, v=b)))
        if across * down > 2:
            out.append((name + " rectangle, texture window", across, down, False, False, w, h,
                        lambda x, y, r=rect: r(x, y, 0, [[0xE2000000 | 16 | 16 << 5]], [[0xE2000000]])))
    # Past the page's edge the texture repeats: two quads of their own.
    bits = 4
    out.append(("4-bit rectangle past the page's edge", 4, 1, True, True, 220, 20,
                lambda x, y: [[0xE1000400 | 960 // 64 | 1 << 5], [0x67000000, y << 16 | x,
                              (CLUT[4][1] << 6 | CLUT[4][0] // 16) << 16 | 20 << 8 | 100, 20 << 16 | 220]]))
    return out


def layout(items):
    """Shelves, the tallest first; more pictures than one when video memory is full."""
    sheets, x, y, shelf = [[]], 0, 0, 0
    for case in sorted(items, key=lambda c: -c[6]):
        w, h = case[5] + 2, case[6] + 2
        if x + w > DRAW_W:
            x, y, shelf = 0, y + shelf, 0
        if y + h > DRAW_H:
            sheets.append([])
            x = y = shelf = 0
        sheets[-1].append((case, x + 1, y + 1))
        x += w
        shelf = max(shelf, h)
    return sheets


def build(sheet, name, uniform=None, program=HERE / "gpu_words.c"):
    commands = [[0xE3000000], [0xE4000000 | 511 << 10 | (DRAW_W - 1)], [0xE5000000], [0xE2000000], [0xE6000000]]
    commands += [[0x02000000 | 0x202020, 0, DRAW_H - 1 << 16 | DRAW_W], *textures(uniform)]
    for case, x, y in sheet:
        commands += case[7](x, y)
    folder = OUT / ("rom-%s" % name)
    folder.mkdir(parents=True, exist_ok=True)
    words = [w for c in commands for w in (len(c), *c)] + [0]
    (folder / "gpu_words.h").write_text("static const u32 words[] = {%s};\n" % ",".join("%du" % w for w in words))
    flags = "--target=mipsel-unknown-none -march=mips1 -mno-abicalls -fno-pic -G0 -O2 -ffreestanding -fno-builtin " \
            "-nostdlib -w".split()
    subprocess.run(["clang", *flags, "-c", GUEST / "crt0.S", "-o", folder / "crt0.o"], check=True)
    subprocess.run(["clang", *flags, "-I", folder, "-c", program, "-o", folder / "words.o"], check=True)
    subprocess.run(["ld.lld", "-T", GUEST / "rom.ld", folder / "crt0.o", folder / "words.o", "-o", folder / "elf"], check=True)
    sections = [a for s in ("reset", "magic", "params", "exc", "text", "rodata") for a in ("-j", "." + s)]
    subprocess.run(["llvm-objcopy", "-O", "binary", *sections, folder / "elf", folder / "raw"], check=True)
    subprocess.run([sys.executable, GUEST / "mkrom.py", folder / "raw", folder / "rom", "1", "0"], check=True)
    return folder / "rom"


def run(name, rom, scale, dump=False, pack=None, options=()):
    root = OUT / name
    shutil.rmtree(root, ignore_errors=True)
    for d in ("bios", "data", "textures/GPUTEST"):
        (root / d).mkdir(parents=True)
    for f in (pack.glob("*.png") if pack else ()):
        shutil.copy(f, root / "textures/GPUTEST")
    shutil.copy(rom, root / "bios/scph5501.bin")
    shutil.copy(SRC / "ps5/CHANGELOG.txt", root)
    (root / "frontend.cfg").write_text("splash = 0\nseen_build = 1000000\nupdate_check = 0\ncovers = 0\n")
    lines = ['GPU_Renderer = "Vulkan"', 'GPU_ResolutionScale = "%d"' % scale, 'GPU_ShaderPrecompile = "Disabled"',
             'BIOS = "scph5501.bin"', 'TextureReplacements_EnableTextureBlocks = "true"',
             'TextureReplacements_DumpTextureBlocks = "%s"' % str(dump).lower(), *options]
    (root / "data/options.cfg").write_text("".join("swanstation_%s\n" % line for line in lines))
    env = dict(os.environ, SWANSTATION_BOOT_BIOS="1", SWANSTATION_FRAME_CLOCK="1", SWANSTATION_ROOT=str(root),
               SWANSTATION_TEXTURE_ID="GPUTEST", SWANSTATION_FRAMES="125", SWANSTATION_SIZE="640x480",
               SWANSTATION_VRAM_DUMP="120:%s" % (root / "vram"))
    with open(root / "run.log", "wb") as log:
        code = subprocess.run([HOST / "swanstation"], cwd=HOST, env=env, stdout=log, stderr=log, timeout=600).returncode
    if code != 0 or not (root / "vram").is_file():
        sys.exit("block sizes: %s: exit code %d, or no video memory written" % (name, code))
    vram = array.array("H")
    vram.frombytes((root / "vram").read_bytes())
    return vram


def solid(colour):
    return Image.new("RGBA", (128, 128), (*(((colour >> s & 31) * 255 + 15) // 31 for s in (0, 5, 10)), 255))


def make_pack(dumped, pack):
    """Pictures for the blocks written out, by the colour that names the block."""
    names = {texel(i) & 0x7FFF: i for i in range(64)}
    shutil.rmtree(pack, ignore_errors=True)
    pack.mkdir()
    seen = {4: set(), 8: set(), 15: set()}
    for f in dumped:
        r, g, b, _ = Image.open(f).convert("RGBA").getpixel((5, 5))
        index = names[r >> 3 | g >> 3 << 5 | b >> 3 << 10]
        seen[int(f.name.split("-")[1])].add(index)
        colour = picture(index)
        if colour is not None:
            solid(colour).save(pack / f.name)
    return seen


def check(sheet, base, pack, filtered, scaled):
    """With a texture filter the base is the picture without one: blocks with a picture are not filtered, the
    others are and are left out."""
    exchange = {}
    for i in range(64):
        to = picture(i)
        exchange[texel(i) & 0x7FFF] = (texel(i) if to is None else to) & 0x7FFF
    added = {k + BACKGROUND: v + BACKGROUND for k, v in exchange.items()}
    failed = 0
    for (name, across, down, used, blended, w, h, _), x, y in sheet:
        table = added if blended else exchange
        kept = {(table[texel(i) & 0x7FFF] if not blended else (texel(i) & 0x7FFF) + BACKGROUND)
                for i in range(64) if picture(i) is None}
        wrong = drawn = unknown = changed = 0
        for py in range(y - 1, y + h + 1):
            for px in range(x - 1, x + w + 1):
                a, b = base[py * 1024 + px], pack[py * 1024 + px]
                if scaled and " rectangle" not in name and \
                        any(base[qy * 1024 + qx] != a for qy in range(py - 1, py + 2) for qx in range(px - 1, px + 2)):
                    continue
                if a & 0x7FFF == BACKGROUND:
                    want = a
                elif filtered and used and a & 0x7FFF in kept:
                    continue
                elif filtered and not used:
                    continue
                elif a & 0x7FFF in table:
                    drawn += 1
                    want = (table[a & 0x7FFF] if used else a & 0x7FFF) | a & 0x8000
                else:
                    unknown += 1
                    continue
                wrong += b != want
                changed += b != a
        ok = wrong == 0 and unknown == 0 and (drawn > w * h // 8 and (changed > 0) == used or filtered and not used)
        if not ok:
            failed += 1
            print("  FAIL %s (%d x %d blocks): %d of %d pixels wrong, %d changed, %d unknown" %
                  (name, across, down, wrong, drawn, changed, unknown))
    return failed


def check_uniform(sheet, want, got):
    failed = 0
    for (name, across, down, used, _, w, h, _), x, y in sheet:
        if not used:
            continue
        wrong = sum(want[py * 1024 + px] != got[py * 1024 + px]
                    for py in range(y - 1, y + h + 1) for px in range(x - 1, x + w + 1))
        if wrong:
            failed += 1
            print("  FAIL %s, one colour (%d x %d blocks): %d pixels wrong" % (name, across, down, wrong))
    return failed


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    items = cases()
    sheets = layout(items)
    here = range(len(sheets))
    one, other = texel(0), 9 | 11 << 5 | 5 << 10 | 0x8000
    roms = {(kind, i): build(s, "%s%d" % (kind, i), uniform) for i, s in enumerate(sheets)
            for kind, uniform in (("blocks", None), ("one", one), ("other", other))}
    configs = [("1x", 1, ()), ("4x", 4, ()), ("4x-pgxp", 4, ('GPU_PGXPEnable = "true"',)),
               ("4x-truecolour", 4, ('GPU_TrueColor = "true"',)),
               ("4x-pgxp-depth", 4, ('GPU_PGXPEnable = "true"', 'GPU_PGXPDepthBuffer = "true"')),
               ("4x-hardware-blending", 4, ('GPU_AccurateBlending = "false"',)),
               ("2x-msaa", 2, ('GPU_MSAA = "4"',)),
               *(("4x-" + f, 4, ('GPU_TextureFilter = "%s"' % f,)) for f in ("Bilinear", "JINC2", "xBR"))]
    with ThreadPoolExecutor(int(os.environ.get("JOBS", "4"))) as pool:
        list(pool.map(lambda k: run("dump-%s%d" % k, roms[k], 1, dump=True), [k for k in roms if k[0] != "other"]))

        def dumped(kind):
            return [f for i in here for f in (OUT / ("dump-%s%d" % (kind, i))).glob("textures/GPUTEST/dump/block-*.png")]
        seen = make_pack(dumped("blocks"), OUT / "pack")
        print("%d primitives, %d pictures of video memory; blocks written out: %s" %
              (len(items), len(sheets), ", ".join("%d of %d-bit" % (len(v), k) for k, v in seen.items())))
        shutil.rmtree(OUT / "pack-one", ignore_errors=True)
        (OUT / "pack-one").mkdir()
        for f in dumped("one"):
            solid(other).save(OUT / "pack-one" / f.name)
        packs = {("blocks", False): None, ("blocks", True): OUT / "pack", ("one", True): OUT / "pack-one", ("other", False): None}
        jobs = {}
        for n, scale, options in configs:
            for i in here:
                for (kind, used), pack in packs.items():
                    jobs[n, kind, used, i] = pool.submit(run, "%s-%s%d-%s" % (n, kind, i, "pack" if used else "base"),
                                                         roms[kind, i], scale, pack=pack, options=options)
        vram = {k: j.result() for k, j in jobs.items()}
    failed = 0
    for n, scale, options in configs:
        filtered = bool(options) and "Filter" in options[0]
        bad = 0
        for i, s in enumerate(sheets):
            bad += check(s, vram["4x" if filtered else n, "blocks", False, i], vram[n, "blocks", True, i], filtered, scale > 1)
            bad += check_uniform(s, vram[n, "other", False, i], vram[n, "one", True, i])
        print("%-20s %s" % (n, "passed" if bad == 0 else "%d of %d FAILED" % (bad, 2 * len(items))))
        failed += bad
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
