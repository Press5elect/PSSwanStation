#!/usr/bin/env bash
# PSSwanStation - a scale chosen while Adaptive Resolution holds a lower one
# is shown and taken, on the PC.
#
#   ps5/tests/adaptive-hold/run.sh
#
# A test disc at 6x (the Vulkan renderer) with Adaptive Resolution on and the
# game made to seem slow (SWANSTATION_SLOW_TEST, the PC build only): the scale
# is held lower, step by step. Then the menu, R1 to the quick settings, Down
# to Internal Resolution Scale and Right once, and the menu closed. The general value must become
# 7x (one step from the value chosen, not from the one held), the hold be let
# go, and the row show 7x with a note of the hold (a screenshot). Before, the
# row showed the scale held and a step left it as it was. Needs the PC build
# (build-host) and python3.
#
# SPDX-FileCopyrightText: 2026 Press5elect
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
ps5=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
src=$(cd -- "$ps5/.." && pwd)
build="$src/build-host"
cmake --build "$build" --target swanstation >/dev/null
work=${KEEP:-$(mktemp -d)}
mkdir -p "$work"
trap '[[ -n ${KEEP:-} ]] || rm -rf -- "${work:?}"' EXIT
serial=SLES-01208
fail=0
check() { if [[ $2 == 1 ]]; then echo "  ok    $1"; else echo "  FAIL  $1"; fail=1; fi; }
value() { sed -n "s/^$2 *= *\"\\{0,1\\}\\([^\"]*\\)\"\\{0,1\\}$/\\1/p" "$1" 2>/dev/null | tail -1 || true; }

root="$work/run"
mkdir -p "$root/games" "$root/data/game-options"
python3 "$ps5/tools/make-test-disc.py" "$root/games/Choice Test (Europe).cue" --serial "$serial" --colour 205030 >/dev/null
printf 'splash = 0\nseen_build = 1000000\nupdate_check = 0\ncovers = 0\ndynamic_resolution = 1\n' > "$root/frontend.cfg"
printf 'swanstation_GPU_Renderer = "Vulkan"\nswanstation_GPU_ResolutionScale = "6"\n' > "$root/data/options.cfg"
cat > "$root/script.txt" <<'SCRIPT'
1500 options
1530 r1
1545 down
1560 right
1600 shot quick
1620 options
SCRIPT
SWANSTATION_SLOW_TEST=1 SWANSTATION_FRAME_CLOCK=1 SWANSTATION_ROOT="$root" SWANSTATION_SCRIPT="$root/script.txt" \
    SWANSTATION_FRAMES=1720 SWANSTATION_GAME="$root/games/Choice Test (Europe).cue" "$build/swanstation" > "$root/run.log" 2>&1 || true
log="$root/psswanstation-boot.log"
grep -h "resolution: " "$log" || true
a=$(value "$root/data/options.cfg" swanstation_GPU_ResolutionScale)
echo "the general value after Right: $a"
check "a scale was held lower before the menu" "$(grep -q "resolution: [345]x (the game ran" "$log" && echo 1 || echo 0)"
check "Right steps from the value chosen: 7x" "$([[ $a == 7 ]] && echo 1 || echo 0)"
check "the hold is let go when the scale chosen changes" "$(grep -q "resolution: 7x chosen; the [345]x held is let go" "$log" && echo 1 || echo 0)"
cp -- "$root/quick.png" "$build/adaptive-hold.png" 2>/dev/null || true
[[ $fail == 0 ]] && echo "adaptive-hold: passed"
exit $fail
