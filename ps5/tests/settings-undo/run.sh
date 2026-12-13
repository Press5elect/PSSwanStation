#!/usr/bin/env bash
# PSSwanStation - undo (L3) in Game Settings puts back what was there, on the
# PC.
#
#   ps5/tests/settings-undo/run.sh
#
# A test disc with no Internal Resolution Scale of its own (the general value
# 2x, the Vulkan renderer): the menu over the game, Game Settings, Graphics,
# Internal Resolution Scale, Right (the game's own value 3x), then L3. The game
# must have no value of its own again. Before build 30 the undo wrote the
# general value as the game's own (2x), which then stayed when the general
# value changed. Needs the PC build (build-host) and python3.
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
fail=0
check() { if [[ $2 == 1 ]]; then echo "  ok    $1"; else echo "  FAIL  $1"; fail=1; fi; }
root="$work/run"
mkdir -p "$root/games" "$root/data/game-options"
python3 "$ps5/tools/make-test-disc.py" "$root/games/Choice Test (Europe).cue" --serial SLES-01208 --colour 205030 >/dev/null
printf 'splash = 0\nseen_build = 1000000\nupdate_check = 0\ncovers = 0\n' > "$root/frontend.cfg"
printf 'swanstation_GPU_Renderer = "Vulkan"\nswanstation_GPU_ResolutionScale = "2"\n' > "$root/data/options.cfg"
# The menu: Resume, Save State, Load State, Cheats and Patches, Game Settings.
cat > "$root/script.txt" <<'SCRIPT'
300 options
330 down
340 down
350 down
360 down
370 cross
390 right
405 cross
430 down
445 right
470 shot changed
490 l3
520 shot undone
SCRIPT
SWANSTATION_FRAME_CLOCK=1 SWANSTATION_ROOT="$root" SWANSTATION_SCRIPT="$root/script.txt" SWANSTATION_FRAMES=540 \
    SWANSTATION_GAME="$root/games/Choice Test (Europe).cue" "$build/swanstation" > "$root/run.log" 2>&1 || true
log="$root/psswanstation-boot.log"
grep -h "settings: " "$log" || true
check "Right made the game's own value 3x" "$(grep -q "ResolutionScale = 3 (the game's own" "$log" && echo 1 || echo 0)"
check "L3 took the game's own value away" "$(grep -q "ResolutionScale: the game's own value taken away" "$log" && echo 1 || echo 0)"
check "the game has no value of its own left" \
    "$( ! grep -qs ResolutionScale "$root/data/game-options/SLES-01208.cfg" && echo 1 || echo 0)"
[[ $fail == 0 ]] && echo "settings-undo: passed"
exit $fail
