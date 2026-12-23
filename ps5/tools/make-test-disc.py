#!/usr/bin/env python3
"""PSSwanStation - makes a disc image for the host test runs.

No game is needed to test the title on a PC: this writes a PlayStation disc
image whose program is thirty instructions of its own (it sets a video mode
and draws two rectangles), under whatever serial number the test asks for, so
the library, the serial detection, the cheat database and the save states
all have something to work on.

  make-test-disc.py OUT.cue [--serial SLUS-00594] [--moving BLANKS [--cuts PICTURES]]

Needs pycdlib.

SPDX-FileCopyrightText: 2026 Press5elect
SPDX-License-Identifier: GPL-3.0-or-later
"""
import argparse
import io
import os
import struct
import sys

import pycdlib


def program(colour, moving=0, cuts=0):
    code = []

    def li(reg, value):
        code.append(0x3C000000 | reg << 16 | (value >> 16) & 0xFFFF)		# lui
        code.append(0x34000000 | reg << 21 | reg << 16 | value & 0xFFFF)	# ori

    def sw(reg, base, offset):
        code.append(0xAC000000 | base << 21 | reg << 16 | offset)

    T0, T1 = 8, 9
    code.append(0x3C000000 | T0 << 16 | 0x1F80)		# lui t0, 0x1f80: the I/O ports
    for command in (0x00000000,		# reset the GPU
                    0x08000001,		# 320 x 240, NTSC
                    0x06C60260,		# horizontal display range
                    0x07040010,		# vertical display range
                    0x05000000,		# display area starts at 0, 0
                    0x03000000):	# display on
        li(T1, command)
        sw(T1, T0, 0x1814)
    for word in (0xE1000400,		# drawing to the display area is allowed
                 0xE3000000,		# drawing area: from 0, 0
                 0xE403BD3F,		# to 319, 239
                 0xE5000000,		# no drawing offset
                 0x02000000 | colour, 0x00000000, 0x00F00140,	# fill the screen
                 0x6000A5FF, 0x00500064, 0x00500078):			# an orange rectangle
        li(T1, word)
        sw(T1, T0, 0x1810)
    if moving:
        # A game of sorts, for frame generation: a square that crosses the
        # screen under a bar that stands still, drawn into the buffer that is
        # not shown, which is then shown: a new picture every `moving`
        # vertical blanks, as a game that draws 60 / moving pictures a second
        # makes them.
        T2, S0, S1 = 10, 16, 17
        gp0 = lambda: sw(T1, T0, 0x1810)
        sw(0, T0, 0x1074)									# no interrupts: the blank is asked for
        code.append(0x24000000 | S0 << 16)					# s0 = 0: the picture's number
        code.append(0x24000000 | S1 << 16)					# s1 = 0: the line the buffer drawn into starts at
        again = len(code)
        code.append(0x38000000 | S1 << 21 | S1 << 16 | 0x100)		# xori s1, s1, 256: the other buffer
        def command(top, shift, extra=0):
            code.append(S1 << 16 | T1 << 11 | shift << 6)			# sll t1, s1, shift
            if extra:
                code.append(0x34000000 | T1 << 21 | T1 << 16 | extra)	# ori
            code.append(0x3C000000 | T2 << 16 | top)				# lui t2, top
            code.append(T1 << 21 | T2 << 16 | T1 << 11 | 0x25)		# or t1, t1, t2
        command(0xE300, 10)									# drawing area: from 0, s1
        gp0()
        code.append(0x24000000 | S1 << 21 | T1 << 16 | 239)	# addiu t1, s1, 239
        code.append(T1 << 16 | T1 << 11 | 10 << 6)			# sll t1, t1, 10
        code.append(0x34000000 | T1 << 21 | T1 << 16 | 319)	# ori t1, t1, 319
        code.append(0x3C000000 | T2 << 16 | 0xE400)
        code.append(T1 << 21 | T2 << 16 | T1 << 11 | 0x25)
        gp0()												# to 319, s1 + 239
        command(0xE500, 11)									# drawing offset 0, s1
        gp0()
        T3, T4 = 11, 12
        if cuts:
            # A cut every `cuts` pictures: another colour, the posts elsewhere.
            code.append(0x30000000 | S0 << 21 | T3 << 16 | cuts)	# andi t3, s0, cuts
            li(T1, 0x02000000 | colour)
            code.append(0x10000000 | T3 << 21 | 2)				# beq t3, zero, past the other colour
            code.append(0)
            li(T1, 0x02000000 | 0x206030)
            code.append(T3 << 16 | T4 << 11 | 2 << 6)			# sll t4, t3, 2: the posts' jump
        else:
            li(T1, 0x02000000 | colour)							# fill the buffer
        gp0()
        code.append(S1 << 16 | T1 << 11 | 16 << 6)			# sll t1, s1, 16: its top left
        gp0()
        li(T1, 0x00F00140)
        gp0()
        for k, (shade, y, w, h) in enumerate(((0x203040, 60, 24, 120), (0x304868, 60, 24, 120))):
            # Two posts of the background, which moves the other way, slowly.
            li(T1, 0x60000000 | shade)
            gp0()
            code.append(S0 << 16 | T1 << 11 | 1 << 6)			# sll t1, s0, 1
            code.append(T1 << 11 | T1 << 16 | 0x23 | 0 << 21)	# subu t1, zero, t1
            code.append(0x24000000 | T1 << 21 | T1 << 16 | (200 + k * 90))	# addiu
            if cuts:
                code.append(T1 << 21 | T4 << 16 | T1 << 11 | 0x21)	# addu t1, t1, t4
            code.append(0x30000000 | T1 << 21 | T1 << 16 | 0xFF)	# andi t1, t1, 255
            code.append(0x3C000000 | T2 << 16 | y)
            code.append(T1 << 21 | T2 << 16 | T1 << 11 | 0x25)
            gp0()
            li(T1, h << 16 | w)
            gp0()
        li(T1, 0x6000A5FF)									# the orange square
        gp0()
        code.append(S0 << 16 | T1 << 11 | 3 << 6)			# sll t1, s0, 3: eight pixels a picture
        code.append(0x30000000 | T1 << 21 | T1 << 16 | 0xFF)	# andi t1, t1, 255
        code.append(0x3C000000 | T2 << 16 | 110)			# 110 lines down
        code.append(T1 << 21 | T2 << 16 | T1 << 11 | 0x25)
        gp0()
        li(T1, 0x00300030)
        gp0()
        for word in (0x60FFFFFF, 0x000C0010, 0x000A0078,		# the bar that stands still, and a mark on it
                     0x602020E0, 0x000E0014, 0x00060028):
            li(T1, word)
            gp0()
        for blank in range(moving):
            li(T1, 0xFFFFFFFE)
            sw(T1, T0, 0x1070)								# the blank seen so far is forgotten
            code.append(0x8C000000 | T0 << 21 | T1 << 16 | 0x1070)	# lw t1, I_STAT
            code.append(0)											# what was loaded arrives one instruction later
            code.append(0x30000000 | T1 << 21 | T1 << 16 | 1)		# andi t1, t1, 1
            code.append(0x10000000 | T1 << 21 | 0xFFFC)			# beq t1, zero, back to the lw
            code.append(0)
        command(0x0500, 10)									# show the buffer drawn into
        sw(T1, T0, 0x1814)
        code.append(0x24000000 | S0 << 21 | S0 << 16 | 1)	# addiu s0, s0, 1
        code.append(0x08000000 | ((0x80010000 + again * 4) >> 2) & 0x03FFFFFF)	# j again
        code.append(0)
    loop = 0x80010000 + len(code) * 4
    code.append(0x08000000 | (loop >> 2) & 0x03FFFFFF)	# j loop
    code.append(0)										# nop
    return executable(code)


def texpage_data():
    """The texture --texpage uploads: a 4-bit page (64 x 256 halfwords at 640, 0)
    and its 16-entry palette (at 0, 480), as little-endian halfwords."""
    page = [(i * 40503 + 12345) & 0xFFFF for i in range(64 * 256)]
    clut = [(0x1000 + i * 0x111) & 0x7FFF for i in range(16)]
    return page, clut


def texpage_program(colour, polygon=False, copy=False, early=False, semi=False):
    """A texture for the texpage hash finder's test: the page and the palette
    of texpage_data() uploaded by the CPU, then a 128 x 128 rectangle drawn
    from them, again and again (with polygon, also a 64 x 64 four-point
    polygon at 200, 32 from texture coordinates 0, 0 to 64, 64: its last
    texels 63, 63); with copy, those 64 x 64 texels also uploaded at 0, 128 of
    the page, and a second such polygon drawn from them at 200, 120); with
    early, the uploads come before anything textured is drawn; with semi, the
    rectangle is drawn semi-transparent, half and half)."""
    code = []

    def li(reg, value):
        code.append(0x3C000000 | reg << 16 | (value >> 16) & 0xFFFF)
        code.append(0x34000000 | reg << 21 | reg << 16 | value & 0xFFFF)

    def sw(reg, base, offset):
        code.append(0xAC000000 | base << 21 | reg << 16 | offset)

    T0, T1, T2, T3 = 8, 9, 10, 11
    code.append(0x3C000000 | T0 << 16 | 0x1F80)
    for command in (0x00000000, 0x08000001, 0x06C60260, 0x07040010, 0x05000000, 0x03000000):
        li(T1, command)
        sw(T1, T0, 0x1814)
    gp0_words = lambda words: [(li(T1, w), sw(T1, T0, 0x1810)) for w in words]
    gp0_words((0xE1000400, 0xE3000000, 0xE403BD3F, 0xE5000000, 0x02000000 | colour, 0x00000000, 0x00F00140))

    def copy_words(count):
        li(T3, count)
        top = len(code)
        code.append(0x8C000000 | T2 << 21 | T1 << 16)			# lw t1, 0(t2)
        code.append(0)
        sw(T1, T0, 0x1810)
        code.append(0x24000000 | T2 << 21 | T2 << 16 | 4)		# addiu t2, t2, 4
        code.append(0x24000000 | T3 << 21 | T3 << 16 | 0xFFFF)	# addiu t3, t3, -1
        code.append(0x14000000 | T3 << 21 | (top - (len(code) + 1)) & 0xFFFF)	# bne t3, zero, top
        code.append(0)

    # One textured draw first: the texture blocks' copy of video memory (and
    # the finder with it) is made at the first, and sees uploads from then on.
    if not early:
        gp0_words((0xE100040A, 0x64808080, 0x00200020, 0x78000000, 0x00100010))
    data_at = len(code)
    li(T2, 0)											# the data's address, set below
    gp0_words((0xA0000000, 0x00000280, 0x01000040))		# CPU to VRAM: 64 x 256 at 640, 0
    copy_words(64 * 256 // 2)
    gp0_words((0xA0000000, 0x01E00000, 0x00010010))		# 16 x 1 at 0, 480
    copy_words(8)
    if copy:
        copy_at = len(code)
        li(T2, 0)										# the copy's address, set below
        gp0_words((0xA0000000, 0x00800280, 0x00400010))	# CPU to VRAM: 16 x 64 at 640, 128
        copy_words(16 * 64 // 2)
    again = len(code)
    if semi:											# what it is blended with, again each time
        gp0_words((0x02000000 | colour, 0x00000000, 0x00F00140))
    gp0_words((0xE100040A,								# page 640, 0; 4 bits
               0x66808080 if semi else 0x64808080, 0x00200020, 0x78000000, 0x00800080))	# 128 x 128 at 32, 32, palette at 0, 480
    if polygon:
        gp0_words((0x2C808080,							# four points, textured
                   0x002000C8, 0x78000000,				# 200, 32; palette at 0, 480; 0, 0
                   0x00200108, 0x000A0040,				# 264, 32; page 640, 0, 4 bits; 64, 0
                   0x006000C8, 0x00004000,				# 200, 96; 0, 64
                   0x00600108, 0x00004040))				# 264, 96; 64, 64
    if copy:
        gp0_words((0x2C808080,							# the copy: four points, textured
                   0x007800C8, 0x78008000,				# 200, 120; palette at 0, 480; 0, 128
                   0x00780108, 0x000A8040,				# 264, 120; page 640, 0, 4 bits; 64, 128
                   0x00B800C8, 0x0000C000,				# 200, 184; 0, 192
                   0x00B80108, 0x0000C040))				# 264, 184; 64, 192
    li(T3, 200000)										# a while
    code.append(0x24000000 | T3 << 21 | T3 << 16 | 0xFFFF)
    code.append(0x14000000 | T3 << 21 | 0xFFFE)
    code.append(0)
    code.append(0x08000000 | ((0x80010000 + again * 4) >> 2) & 0x03FFFFFF)
    code.append(0)
    address = 0x80010000 + len(code) * 4
    code[data_at] = 0x3C000000 | T2 << 16 | address >> 16
    code[data_at + 1] = 0x34000000 | T2 << 21 | T2 << 16 | address & 0xFFFF
    page, clut = texpage_data()
    halfwords = page + clut
    if copy:
        address_copy = 0x80010000 + len(code) * 4 + len(halfwords) * 2
        code[copy_at] = 0x3C000000 | T2 << 16 | address_copy >> 16
        code[copy_at + 1] = 0x34000000 | T2 << 21 | T2 << 16 | address_copy & 0xFFFF
        halfwords = halfwords + [page[row * 64 + col] for row in range(64) for col in range(16)]
    data = [halfwords[i] | halfwords[i + 1] << 16 for i in range(0, len(halfwords), 2)]
    return executable(code, data)


def executable(code, data=()):
    """A PS-X EXE of these instructions, loaded at 0x80010000, with these data
    words after them."""
    text = b"".join(struct.pack("<I", word) for word in list(code) + list(data))
    text += b"\0" * (-len(text) % 0x800)
    header = bytearray(0x800)
    header[0:8] = b"PS-X EXE"
    struct.pack_into("<I", header, 0x10, 0x80010000)	# pc
    struct.pack_into("<I", header, 0x18, 0x80010000)	# load address
    struct.pack_into("<I", header, 0x1C, len(text))
    struct.pack_into("<I", header, 0x30, 0x801FFFF0)	# stack
    marker = b"Sony Computer Entertainment Inc. for North America area"
    header[0x4C:0x4C + len(marker)] = marker
    return bytes(header) + text


def iso(serial, colour, moving=0, exe=None, cuts=0, psx_exe=None):
    name = serial.replace("-", "_")
    name = name[:8] + "." + name[8:]					# SLUS_005.94
    system = ("BOOT = cdrom:\\%s;1\r\nTCB = 4\r\nEVENT = 10\r\nSTACK = 801FFF00\r\n" % name).encode()
    exe = exe if exe is not None else program(colour, moving, cuts)
    disc = pycdlib.PyCdlib()
    disc.new(interchange_level=1, sys_ident="PLAYSTATION", vol_ident="SWANTEST")
    if psx_exe is not None:
        # An early disc: no SYSTEM.CNF, the program as PSX.EXE, and a file of
        # the game's own (the title tells it by that, as PS1DRV does).
        disc.add_fp(io.BytesIO(exe), len(exe), "/PSX.EXE;1")
        parts = psx_exe.upper().strip("/").split("/")
        for depth in range(1, len(parts)):
            disc.add_directory("/" + "/".join(parts[:depth]))
        disc.add_fp(io.BytesIO(b"\0" * 16), 16, "/" + "/".join(parts) + ";1")
        out = io.BytesIO()
        disc.write_fp(out)
        disc.close()
        return out.getvalue()
    disc.add_fp(io.BytesIO(system), len(system), "/SYSTEM.CNF;1")
    disc.add_fp(io.BytesIO(exe), len(exe), "/%s;1" % name)
    out = io.BytesIO()
    disc.write_fp(out)
    disc.close()
    return out.getvalue()


def raw(image):
    """2048-byte sectors to a raw MODE2/2352 track (form 1; the error
    correction bytes are left zero, emulators do not check them)."""
    out = bytearray()
    for index in range(len(image) // 2048):
        lba = index + 150
        minute, second, frame = lba // 4500, lba // 75 % 60, lba % 75
        bcd = lambda v: (v // 10) << 4 | v % 10
        out += b"\x00" + b"\xff" * 10 + b"\x00"
        out += bytes((bcd(minute), bcd(second), bcd(frame), 2))
        out += bytes((0, 0, 8, 0)) * 2
        out += image[index * 2048:(index + 1) * 2048]
        out += b"\0" * 280
    return bytes(out)


def write(cue, data, serial):
    # A second of silence after the data, as a pressed disc has.
    data += b"\0" * (2352 * 150)
    base = os.path.splitext(cue)[0]
    with open(base + ".bin", "wb") as f:
        f.write(data)
    with open(cue, "w") as f:
        f.write('FILE "%s" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n' % os.path.basename(base + ".bin"))
    print("%s: %s, %d sectors" % (cue, serial, len(data) // 2352))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("cue")
    parser.add_argument("--serial", default="SLUS-99901")
    parser.add_argument("--colour", default="804020", help="the screen's colour, as BBGGRR")
    parser.add_argument("--moving", type=int, default=0, metavar="BLANKS",
                        help="a moving picture, a new one every so many vertical blanks (2: 30 pictures a second)")
    parser.add_argument("--cuts", type=int, default=0, metavar="PICTURES", choices=(0, 8, 16, 32, 64),
                        help="with --moving: a cut every so many pictures (another colour, the posts elsewhere)")
    parser.add_argument("--psx-exe", metavar="FILE",
                        help="no SYSTEM.CNF: the program is PSX.EXE, and FILE (OBJ.RRO, OP/A4OP.STR) is on the disc too")
    parser.add_argument("--texpage", metavar="DIR",
                        help="a 4-bit texture uploaded and drawn from (the texpage hash finder's test); its page and "
                             "palette are written to DIR as page.bin and clut.bin")
    parser.add_argument("--texpage-polygon", action="store_true",
                        help="with --texpage: a 64 x 64 polygon drawn from the texture as well")
    parser.add_argument("--texpage-early", action="store_true",
                        help="with --texpage: the uploads before the first textured shape")
    parser.add_argument("--texpage-semi", action="store_true",
                        help="with --texpage: the rectangle drawn semi-transparent")
    parser.add_argument("--texpage-copy", action="store_true",
                        help="with --texpage: that polygon's texels uploaded again lower in the page, and drawn from")
    parser.add_argument("--exe", metavar="FILE", help="a PS-X EXE to boot instead of the program of its own")
    args = parser.parse_args()
    exe = None
    if args.exe:
        with open(args.exe, "rb") as f:
            exe = f.read()
        exe += b"\0" * (-len(exe) % 2048)
    if args.texpage:
        exe = texpage_program(int(args.colour, 16), args.texpage_polygon or args.texpage_copy, args.texpage_copy,
                              args.texpage_early, args.texpage_semi)
        page, clut = texpage_data()
        with open(os.path.join(args.texpage, "page.bin"), "wb") as f:
            f.write(struct.pack("<%dH" % len(page), *page))
        with open(os.path.join(args.texpage, "clut.bin"), "wb") as f:
            f.write(struct.pack("<%dH" % len(clut), *clut))
    write(args.cue, raw(iso(args.serial, int(args.colour, 16), args.moving, exe=exe, cuts=args.cuts, psx_exe=args.psx_exe)),
          args.serial if args.psx_exe is None else "PSX.EXE")
    return 0


if __name__ == "__main__":
    sys.exit(main())
