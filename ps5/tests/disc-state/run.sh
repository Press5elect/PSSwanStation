#!/usr/bin/env bash
# PSSwanStation - a save state made on a game's second disc, loaded while the
# first is in the tray: the second is in the tray then, with its own serial,
# and it is the one kept for the next start. On the PC build (build-host).
#
#   ps5/tests/disc-state/run.sh
#
# SPDX-FileCopyrightText: 2026 Press5elect
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
ps5=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
build="$ps5/../build-host"
cmake --build "$build" --target swanstation >/dev/null
root=$(mktemp -d)
trap 'rm -rf -- "${root:?}"' EXIT
mkdir -p "$root/games" "$root/data"
for d in 1 2; do
    python3 "$ps5/tools/make-test-disc.py" "$root/games/Set (Disc $d).cue" --serial SLES-0120$((d + 7)) --colour "$((d * 20))5030" >/dev/null
    echo "Set (Disc $d).cue" >> "$root/games/Set.m3u"
done
printf 'splash = 0\nseen_build = 1000000\nupdate_check = 0\ncovers = 0\nauto_save = 1\n' > "$root/frontend.cfg"
fail=0
check() { if [[ $2 == "$3" ]]; then echo "  ok    $1"; else echo "  FAIL  $1: $2, not $3"; fail=1; fi; }
run() {
    env "$1" SWANSTATION_FRAME_CLOCK=1 SWANSTATION_ROOT="$root" SWANSTATION_FRAMES=200 \
        SWANSTATION_GAME="$root/games/Set.m3u" "$build/swanstation" > "$root/run.log" 2>&1 || true
}
log() { sed -n "$1" "$root/psswanstation-boot.log" | head -1; }
kept() { cut -f3 "$root/data/history.txt"; }
run SWANSTATION_DISC=2
check "started on disc 2" "$(log 's/.*running, serial \(.*\) of 2.*/\1/p')" "SLES-01209, disc 2"
run SWANSTATION_RESUME=1
check "started on disc 1" "$(log 's/.*running, serial \(.*\) of 2.*/\1/p')" "SLES-01208, disc 1"
check "its state brings disc 2" "$(log 's/.*state: \(disc 2 is in the tray now, .*\)/\1/p')" "disc 2 is in the tray now, SLES-01209"
check "disc 2 is kept for the next start (counted from 0)" "$(kept)" 1
[[ $fail == 0 ]] && echo "disc-state: passed"
exit $fail
