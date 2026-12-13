#!/usr/bin/env bash
# PSSwanStation - the crash report when several threads fault at once
# (diag.cpp: the first claims it, the others wait), on the PC.
#
#   ps5/tests/crash/run.sh
#
# SWANSTATION_CRASH_TEST=8: eight threads fault at the same moment, five
# times over. Each run must end by the signal (139) with exactly one report
# in the boot log. The PC's report is a few lines, so this mostly shows that
# nothing hangs or doubles; the console's long report is where two threads
# used to write into each other's (or end it half-way).
#
# SPDX-FileCopyrightText: 2026 Press5elect
# SPDX-License-Identifier: GPL-3.0-or-later
set -uo pipefail
ps5=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
src=$(cd -- "$ps5/.." && pwd)
cmake --build "$src/build-host" --target swanstation >/dev/null || exit 2
work=$(mktemp -d)
trap 'rm -rf -- "${work:?}"' EXIT
fail=0
for run in 1 2 3 4 5; do
    rm -f "$work/psswanstation-boot.log"
    SWANSTATION_ROOT="$work" SWANSTATION_CRASH_TEST=8 timeout 60 "$src/build-host/swanstation" >/dev/null 2>&1
    status=$?
    headers=$(grep -c '=== CRASH' "$work/psswanstation-boot.log" 2>/dev/null || echo 0)
    echo "crash: run $run: exit $status, $headers report(s)"
    [[ $status == 139 && $headers == 1 ]] || fail=1
done
[[ $fail == 0 ]] && echo "crash: passed" || echo "crash: FAILED"
exit $fail
