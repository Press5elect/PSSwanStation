#!/usr/bin/env bash
# PSSwanStation - the graphics driver's waits for the GPU, on the PC: its own functions
# (radv_ps5_winsys.c in ../PS5_Mesa, or PS5_MESA_DIR), cut out and compiled here.
#   poll_test   how far it says the GPU is, while another thread submits
#   wait_test   how long after the GPU a wait ends, and how much of it the processor is free
#
#   ps5/tests/driver-waits/run.sh [PS5_MESA_REVISION]    (default: the folder's own files)
#
# SPDX-FileCopyrightText: 2026 Press5elect
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
mesa=${PS5_MESA_DIR:-$here/../../../../PS5_Mesa}
file=src/amd/vulkan/winsys/ps5/radv_ps5_winsys.c
work=$(mktemp -d "${TMPDIR:-/tmp}/psswan-waits.XXXXXX")
trap 'rm -rf -- "${work:?}"' EXIT
if [[ -n ${1:-} ]]; then git -C "$mesa" show "$1:$file" > "$work/winsys.c"; else cp -- "$mesa/$file" "$work/winsys.c"; fi
python3 -I - "$work/winsys.c" "$work" <<'PY'
import sys
s = open(sys.argv[1]).read()
def cut(first, last):
    start = s.index(first)
    at = s.index(last, start)
    return s[start:s.index("\n}\n", at) + 3]
open(sys.argv[2] + "/poll.c", "w").write(cut("uint64_t\nradv_ps5_queue_poll(", "radv_ps5_queue_poll("))
open(sys.argv[2] + "/wait.c", "w").write(cut("#define RADV_PS5_STALL_NS", "\nradv_ps5_queue_wait_seq("))
PY
for test in poll wait; do
    "${CC:-cc}" -std=gnu11 -O2 -Wall -Wextra -I"$work" "$here/${test}_test.c" -o "$work/${test}_test" -lpthread
done
status=0
"$work/poll_test" || status=1
"$work/wait_test" || status=1
exit $status
