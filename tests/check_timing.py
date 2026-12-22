#!/usr/bin/env python3
"""check_timing.py run.log name: what tests/guest/timing.c left in RAM, against psx-spx's timings."""
import sys

words = {}
for line in open(sys.argv[1]):
    f = line.split()
    if len(f) == 2:
        try:
            words[int(f[0], 16)] = int(f[1], 16)
        except ValueError:
            pass
name = sys.argv[2]
if words.get(0) != 0xC0FFEE:
    sys.exit('timing (%s): the test did not finish' % name)
failed = 0


def check(what, got, want):
    global failed
    if got != want:
        failed += 1
        print('  FAIL  (%s) %s: %s, expected %s' % (name, what, got, want))


def row(at, count):
    return [words[at + i * 4] for i in range(count)]


OPERANDS = [0x7FF, 0x800, 0xFFFFF, 0x100000, 0x7FFFFFFF, 0xFFFFF800, 0xFFF00000, 0x80000000]


def cost(rs, signed):
    if signed and rs >> 31:
        rs ^= 0xFFFFFFFF
    return 6 if rs < 0x800 else 9 if rs < 0x100000 else 13


plain, branch = row(0x10F8, 2)
for r in range(4):
    base, passed = (branch, 2) if r >= 2 else (plain, 0)
    signed = not (r & 1)
    check('cycles waited for a %s%s' % ('mult' if signed else 'multu', ' in another block' if r >= 2 else ''),
          [v - base for v in row(0x1000 + r * 32, 8)], [cost(o, signed) - passed for o in OPERANDS])
for r in range(4):
    base, passed = (branch, 2) if r >= 2 else (plain, 0)
    gaps = [0, 10, 35, 36, 40]
    check('cycles waited for a %s%s' % ('divu' if r & 1 else 'div', ' in another block' if r >= 2 else ''),
          [v - base - g for v, g in zip(row(0x1080 + r * 20, 5), gaps)], [max(0, 36 - passed - g) for g in gaps])
check('cycles waited for a short multu after 0 to 9 instructions',
      [v - plain - i for i, v in enumerate(row(0x10D0, 10))], [max(0, 6 - i) for i in range(10)])

for at, target in ((0x1200, 1), (0x1260, 5), (0x12C0, 9)):
    turn = [0] + list(range(target + 1))
    got = row(at, 24)
    runs = [[turn[(first + i) % len(turn)] for i in range(24)] for first in range(len(turn))]
    check('a counter that goes back to 0 at %d, cycle after cycle' % target, got if got not in runs else 'right', 'right')

CYCLES = 2000 * 3413 * 33868800 / 53693175  # 2000 lines
back, zero, touched, ends = row(0x1400, 4)
check('interrupts of a counter going back to 0 at 5000', abs(back - CYCLES / 5002) < 2 or back, True)
check('interrupts at target 0 (once a turn)', abs(zero - CYCLES / 65536) < 2 or zero, True)
check('the same while its count is read', abs(touched - CYCLES / 65536) < 2 or touched, True)
check('interrupts at FFFFh', abs(ends - CYCLES / 65536) < 2 or ends, True)
early, late = row(0x1500, 2)
drift = (late - early + 0x4000) % 0x8000 - 0x4000
check('63 turns of a free counter against one of 65536 cycles', abs(drift) < 32 or drift, True)
print('timing (%s): %s' % (name, 'FAILED' if failed else 'passed'))
sys.exit(1 if failed else 0)
