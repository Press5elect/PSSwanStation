#!/usr/bin/env bash
# PSSwanStation - Quick Settings (the menu over a game) change the value in
# effect, on the PC.
#
#   ps5/tests/quick-settings/run.sh
#
# A test disc whose game has its own Internal Resolution Scale (3x, in
# data/game-options/<serial>.cfg) while the general value is 1x (the Vulkan
# renderer, which offers the setting): the menu
# opened, R1 to the quick settings, Down to Internal Resolution Scale (the
# second pin of a fresh root) and Right once. The game's own value must become
# 4x and the general value stay 1x (before build 30 the general value was
# changed and the game kept its own: Left and Right seemed to do nothing). Then the
# same with no value of the game's own: the general value steps. And no
# settings row without a place on the board while a game runs. Needs the PC
# build (build-host) and python3.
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

run() # NAME OWN-VALUE (empty: none)
{
    local root="$work/$1"
    mkdir -p "$root/games" "$root/data/game-options"
    python3 "$ps5/tools/make-test-disc.py" "$root/games/Choice Test (Europe).cue" --serial "$serial" --colour 205030 >/dev/null
    printf 'splash = 0\nseen_build = 1000000\nupdate_check = 0\ncovers = 0\n' > "$root/frontend.cfg"
    printf 'swanstation_GPU_Renderer = "Vulkan"\nswanstation_GPU_ResolutionScale = "1"\n' > "$root/data/options.cfg"
    [[ -n $2 ]] && printf 'swanstation_GPU_ResolutionScale = "%s"\n' "$2" > "$root/data/game-options/$serial.cfg"
    cat > "$root/script.txt" <<'SCRIPT'
300 options
330 r1
345 down
360 right
400 shot quick
SCRIPT
    SWANSTATION_FRAME_CLOCK=1 SWANSTATION_ROOT="$root" SWANSTATION_SCRIPT="$root/script.txt" SWANSTATION_FRAMES=430 \
        SWANSTATION_GAME="$root/games/Choice Test (Europe).cue" "$build/swanstation" > "$root/run.log" 2>&1 || true
    grep -q "game: started\|game: running\|game: " "$root/psswanstation-boot.log" || { echo "quick-settings: no game in $1"; tail "$root/psswanstation-boot.log"; exit 1; }
}

run own 3
g=$(value "$work/own/data/game-options/$serial.cfg" swanstation_GPU_ResolutionScale)
a=$(value "$work/own/data/options.cfg" swanstation_GPU_ResolutionScale)
echo "the game's own 3x, Right: the game's value $g, the general value $a"
check "the game's own value steps to 4x" "$([[ $g == 4 ]] && echo 1 || echo 0)"
check "the general value stays 1x" "$([[ $a == 1 ]] && echo 1 || echo 0)"

run general ""
g=$(value "$work/general/data/game-options/$serial.cfg" swanstation_GPU_ResolutionScale)
a=$(value "$work/general/data/options.cfg" swanstation_GPU_ResolutionScale)
echo "no value of the game's own, Right: the game's value ${g:-none}, the general value $a"
check "the general value steps to 2x" "$([[ $a == 2 ]] && echo 1 || echo 0)"
check "no value of the game's own is made" "$([[ -z $g ]] && echo 1 || echo 0)"
# Every row placed on the board while a game runs, too (settings-board runs
# without one): build 29 had "Play back a recording" under System, Other.
if grep -h "board: no place" "$work"/*/psswanstation-boot.log; then check "every row placed while a game runs" 0
else check "every row placed while a game runs" 1; fi
cp -- "$work/own/quick.png" "$build/quick-settings.png" 2>/dev/null || true
[[ $fail == 0 ]] && echo "quick-settings: passed"
exit $fail
