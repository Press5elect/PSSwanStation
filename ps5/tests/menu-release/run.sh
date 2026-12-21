#!/usr/bin/env bash
# PSSwanStation - the press that closes the menu over a game does not reach
# the game (host.cpp's release gate, after OGBox's), on the PC.
#
#   ps5/tests/menu-release/run.sh
#
# A test disc started, the menu opened, Circle held for 100 frames (its press
# closes the menu), then pressed again. SWANSTATION_INPUT_LOG says what the
# game is given every 30 of its frames: no Circle while the closing press is
# held (build 29 gave it the whole time), Circle at the second press.
#
# SPDX-FileCopyrightText: 2026 Press5elect
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
ps5=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
src=$(cd -- "$ps5/.." && pwd)
build="$src/build-host"
cmake --build "$build" --target swanstation >/dev/null
work=$(mktemp -d)
trap 'rm -rf -- "${work:?}"' EXIT
mkdir -p "$work/games" "$work/data"
python3 "$ps5/tools/make-test-disc.py" "$work/games/Choice Test (Europe).cue" --serial SLES-01208 --colour 205030 >/dev/null
printf 'splash = 0\nseen_build = 1000000\nupdate_check = 0\ncovers = 0\n' > "$work/frontend.cfg"
printf '300 options\n340 circle 100\n520 circle 40\n' > "$work/script.txt"
SWANSTATION_INPUT_LOG=1 SWANSTATION_FRAME_CLOCK=1 SWANSTATION_ROOT="$work" SWANSTATION_SCRIPT="$work/script.txt" \
    SWANSTATION_FRAMES=600 SWANSTATION_GAME="$work/games/Choice Test (Europe).cue" "$build/swanstation" > "$work/run.log" 2>&1 || true
# Circle is the game's A (bit 8). The menu closes at the 340th frame of the
# interface; the game, paused under the menu, resumes there.
python3 - "$work/psswanstation-boot.log" <<'PY'
import re, sys
samples = [(int(f), int(b, 16)) for f, b in re.findall(r"input: frame (\d+) buttons ([0-9a-f]+)", open(sys.argv[1]).read())]
held = [f for f, b in samples if b & 0x100]
print("menu-release: Circle given to the game at its frames", held or "none")
# One stretch of Circle only, short (the second press, 40 frames: one or two samples).
ok = 1 <= len(held) <= 2 and (len(held) == 1 or held[1] - held[0] == 30)
print("menu-release: " + ("passed" if ok else "FAILED (the closing press reached the game, or the second press did not)"))
sys.exit(0 if ok else 1)
PY
# Every frame looked at (SWANSTATION_INPUT_LOG=every): the closing press is not
# the game's even for the one frame the game runs before the interface's
# next frame (build 31 gave it that frame), whether Circle closes the menu or
# Cross on Resume does.
for button in circle cross; do
    bit=$([[ $button == circle ]] && echo 0x100 || echo 0x1)
    printf '300 options\n340 %s 100\n520 %s 40\n' $button $button > "$work/script.txt"
    SWANSTATION_INPUT_LOG=every SWANSTATION_FRAME_CLOCK=1 SWANSTATION_ROOT="$work" SWANSTATION_SCRIPT="$work/script.txt" \
        SWANSTATION_FRAMES=600 SWANSTATION_GAME="$work/games/Choice Test (Europe).cue" "$build/swanstation" > "$work/run.log" 2>&1 || true
    python3 - "$work/psswanstation-boot.log" $button $bit <<'PY'
import re, sys
log, name, bit = sys.argv[1], sys.argv[2], int(sys.argv[3], 16)
samples = [(int(f), int(b, 16)) for f, b in re.findall(r"input: frame (\d+) buttons ([0-9a-f]+)", open(log).read())]
held = [f for f, b in samples if b & bit]
# The presses the game saw: runs of consecutive frames.
runs = []
for f in held:
    if runs and f == runs[-1][1] + 1:
        runs[-1][1] = f
    else:
        runs.append([f, f])
print(f"menu-release ({name}, every frame): given to the game at frames", [tuple(r) for r in runs] or "none")
# Only the second press, about 40 frames long.
ok = len(runs) == 1 and runs[0][1] - runs[0][0] >= 20
print(f"menu-release ({name}, every frame): " + ("passed" if ok else "FAILED (the closing press reached the game, or the second press did not)"))
sys.exit(0 if ok else 1)
PY
done
# Fast forward (OPTIONS + R2) with OPTIONS let go first: R2, still held, is
# not the game's (build 29 gave it to the game once OPTIONS was up), and a new
# press of R2 is.
printf '300 options 30\n300 r2 150\n520 r2 40\n' > "$work/script.txt"
SWANSTATION_INPUT_LOG=1 SWANSTATION_FRAME_CLOCK=1 SWANSTATION_ROOT="$work" SWANSTATION_SCRIPT="$work/script.txt" \
    SWANSTATION_FRAMES=600 SWANSTATION_GAME="$work/games/Choice Test (Europe).cue" "$build/swanstation" > "$work/run.log" 2>&1 || true
python3 - "$work/psswanstation-boot.log" <<'PY'
import re, sys
samples = [(int(f), int(b, 16)) for f, b in re.findall(r"input: frame (\d+) buttons ([0-9a-f]+)", open(sys.argv[1]).read())]
held = [f for f, b in samples if b & 0x2000]
print("menu-release: R2 given to the game at its frames", held or "none")
ok = 1 <= len(held) <= 2 and (len(held) == 1 or held[1] - held[0] == 30)
print("menu-release (fast forward): " + ("passed" if ok else "FAILED (R2 of the shortcut reached the game, or the new press did not)"))
sys.exit(0 if ok else 1)
PY
