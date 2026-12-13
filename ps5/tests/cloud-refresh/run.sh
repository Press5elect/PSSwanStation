#!/usr/bin/env bash
# PSSwanStation - the interface goes on while the cloud's sign-in is renewed,
# on the PC.
#
#   ps5/tests/cloud-refresh/run.sh
#
# Signed in to a stand-in for Dropbox (server.py, SWANSTATION_CLOUD_TEST) whose
# answer to the token's renewal takes 6 seconds: the sync at the start asks
# for it while Settings, Saving is open, whose rows ask which service is
# signed in to every frame. No frame may stand still (the boot log's "the
# screen stood still"); before build 30 the renewal held the lock those rows
# wait for, and the screen stood for the 6 seconds. Needs the PC build and
# python3.
#
# SPDX-FileCopyrightText: 2026 Press5elect
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
src=$(cd -- "$here/../../.." && pwd)
cmake --build "$src/build-host" --target swanstation >/dev/null
work=${KEEP:-$(mktemp -d)}
mkdir -p "$work/root/data"
port=$((20000 + RANDOM % 20000))
python3 "$here/server.py" "$port" 6 &
server=$!
trap 'kill $server 2>/dev/null || true; [[ -n ${KEEP:-} ]] || rm -rf -- "${work:?}"' EXIT
root="$work/root"
printf 'splash = 0\nseen_build = 1000000\nupdate_check = 0\ncovers = 0\n' > "$root/frontend.cfg"
printf 'service = 2\nrefresh = r\naccount = test\n' > "$root/data/cloud.cfg"
printf 'dropbox_app_key = k\n' > "$root/cloud-keys.cfg"
# The menu, Settings, the second row of the board, Saving.
printf '60 options\n80 cross\n100 down\n115 right\n130 cross\n' > "$root/script.txt"
sleep 0.5
SWANSTATION_CLOUD_TEST="http://127.0.0.1:$port" SWANSTATION_FRAME_CLOCK=1 SWANSTATION_ROOT="$root" \
    SWANSTATION_SCRIPT="$root/script.txt" SWANSTATION_FRAMES=900 timeout 120 "$src/build-host/swanstation" \
    > "$root/run.log" 2>&1 || true
log="$root/psswanstation-boot.log"
grep -h "files: \|stood still" "$log" || true
fail=0
grep -q "files: Dropbox" "$log" || { echo "cloud-refresh: the sync did not reach the stand-in"; fail=1; }
if grep -q "stood still" "$log"; then echo "  FAIL  the interface stood still while the sign-in was renewed"; fail=1
else echo "  ok    no frame stood still while the sign-in was renewed"; fi
[[ $fail == 0 ]] && echo "cloud-refresh: passed"
exit $fail
