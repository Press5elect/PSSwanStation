"""spu.py DUMP: check what spu_console.c left in video memory (see there).

SPDX-FileCopyrightText: 2026 Press5elect
SPDX-License-Identifier: GPL-3.0-or-later
"""
import struct
import sys

bad = 0


def check(name, got, good, want):
    global bad
    bad += not good
    print("%-4s %-46s %s%s" % ("ok" if good else "BAD", name, got, "" if good else "   (console: %s)" % (want,)))


def s16(v):
    return v - 0x10000 if v & 0x8000 else v


def rise(rate, exponential, level):
    """Samples from zero to LEVEL, from psx-spx's description of the envelope."""
    v = n = 0
    while v < level:
        step, period = 7 - (rate & 3), 1
        if rate < 44:
            step <<= 11 - (rate >> 2)
        else:
            period = 1 << max(0, (rate >> 2) - 11)
        if exponential and v >= 0x6000:
            if rate < 40:
                step >>= 2
            elif rate >= 44:
                period *= 4
            else:
                step >>= 1
                period *= 2
        v = min(v + step, 0x7FFF)
        n += min(period, 32768)
    return n


def noise(name, row, shift, step):
    """The noise shifts on the samples psx-spx's rate and PCSX-Redux's measurement (SCPH-1000/1001) give."""
    got, envelope = [s16(v) for v in row[:256]], row[256]
    period = 0x20000 >> shift
    slots = (0x55, 0x57, 0x77, 0x7F)[step]
    clocks = {p for p in range(period) for e in range(8) if slots >> e & 1 and e * period // 8 == p}
    def seen(level):
        return (s16(level) * envelope) >> 15
    best = None
    for phase in range(period):
        for level in range(got[0] - 9, got[0] + 10):
            if seen(level & 0xFFFF) != got[0]:
                continue
            level &= 0xFFFF
            wrong = 0
            for n in range(1, len(got)):
                if (phase + n) % period in clocks:
                    level = (level << 1 | ((1 ^ level >> 15 ^ level >> 12 ^ level >> 11 ^ level >> 10) & 1)) & 0xFFFF
                wrong += seen(level) != got[n]
            best = wrong if best is None else min(best, wrong)
    changes = sum(a != b for a, b in zip(got, got[1:]))
    check(name, "%d of %d samples wrong, %d steps" % (best, len(got) - 1, changes), best == 0,
          "%d steps" % round(len(got) / period * len(clocks)))


def main():
    data = struct.unpack("<%dH" % (1024 * 512), open(sys.argv[1], "rb").read())
    row = [data[i * 1024:(i + 1) * 1024] for i in range(13)]
    if row[12][0] != 0x2ABC:
        sys.exit("sound test: did not run to its end")

    v = [s16(x) for x in row[0]]
    check("voice volume read back, left and right", "%04X %04X" % row[0][:2], row[0][:2] == (0x1000, 0x2000), "1000 2000")
    # A sweep at shift 13 is a step of 7, or -8, every fourth sample.
    n = 2000 // 4
    for i, (name, first, last) in enumerate((
            ("sweep: inverted, up from a volume over zero", 0x2000 - 8 * n, -0x8000),
            ("sweep: inverted, up from a volume below zero", -0x2000 - 8 * n, -0x8000),
            ("sweep: up from a volume below zero", -0x2000 + 7 * n, 0x7FFF if 0x2000 < 7 * 5500 else 0),
            ("sweep: down", 0x6000 - 8 * n, 0),
            ("sweep: inverted, down from below zero", -0x6000 + 7 * n, 0),
            ("sweep: down, exponential", None, None),
            ("sweep: all ones never steps", 0x6000, 0x6000))):
        got = v[2 + i * 2:4 + i * 2]
        if first is None:
            level = 0x6000
            want = []
            for k in range(1, 5510):
                level += (-8 * level) >> 15
                if k in (500, 5500):
                    want.append(level)
            first, last = want
        else:
            last = max(-0x8000, min(0x7FFF, last)) if i != 2 else min(0x7FFF, -0x2000 + 7 * 5500)
        check(name, got, abs(got[0] - first) <= 40 and abs(got[1] - last) <= 40, [first, last])

    for i, (rate, exp, level) in enumerate(((48, 0, 0x5FFF), (48, 0, 0x7FFF), (48, 1, 0x5FFF), (48, 1, 0x7FFF),
                                            (44, 1, 0x7FFF), (40, 1, 0x7FFF))):
        want = rise(rate, exp, level)
        got = row[1][i] * 4
        check("attack: rate %d, %s, to %04X" % (rate, "exponential" if exp else "linear", level), "%d samples" % got,
              abs(got - want) <= 24, want)
    check("attack: rate 76h, after 33500 samples", row[1][6], row[1][6] == 5, 5)

    for i in range(4):
        noise("noise: shift 11, step %d" % (4 + i), row[2 + i], 11, i)
    noise("noise: fastest", row[6], 15, 3)

    check("ended flag: just started", row[7][0], row[7][0] == 0, 0)
    # 28 samples of the block, of which three are taken at once at the start, after four silent ones.
    check("ended flag: comes with the sample's end", "%d samples" % row[7][1], 16 <= row[7][1] <= 28, "about 24")
    check("ended flag: silent voice, before its end", "%d, volume %d" % (row[7][3], row[7][2]), row[7][2:4] == (0, 0), 0)
    check("ended flag: silent voice, after its end", row[7][4], row[7][4] == 1, 1)

    check("repeat address: written with the start", "%04X" % row[8][0], row[8][0] == 0x410, "0410, the sample's own")
    check("repeat address: written while playing", "%04X" % row[8][1], row[8][1] == 0x420, "0420")

    # psx-spx: 24 halfwords in 768 cycles; PCSX-Redux: 1109 cycles for a block of 32.
    for i, name in enumerate(("to", "from")):
        got = row[9][i] * 8 / 512
        check("transfer: 1024 bytes %s sound memory" % name, "%.1f cycles a halfword" % got, 28 <= got <= 37, "32 to 35")
    want = tuple(0x8000 | n for n in range(512))
    check("transfer: blocks of 64 bytes", "%d wrong" % sum(a != b for a, b in zip(row[10], want)), row[10][:512] == want, 0)
    # The console repeats the last halfword it has (the dump in SPU::DMARead).
    want = tuple(0x8000 | n for b in range(8) for n in [b * 32 + i for i in range(32)] + [b * 32 + 31] * 32)
    check("transfer: blocks of 128 bytes", "%d wrong" % sum(a != b for a, b in zip(row[11], want)), row[11][:512] == want, 0)
    want = tuple(0x4000 | n for n in range(32))
    check("transfer: stopped at once", "%d lost" % sum(a != b for a, b in zip(row[9][16:48], want)), row[9][16:48] == want, 0)

    print("%d wrong" % bad if bad else "all as on the console")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
