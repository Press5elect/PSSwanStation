#!/usr/bin/env bash
# PSSwanStation - gte.cpp: the core's GTE against a console's.
#
#   ps5/tests/gte/run.sh gte_valid_0xc0ffee_50.log
#
# The recording is in the release of github.com/JaCzekanski/ps1-tests, folder
# gte-fuzz: 50 runs of each command there with every register before and after.
#
# SPDX-FileCopyrightText: 2026 Press5elect
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
src=$(cd -- "$here/../../.." && pwd)
if [[ ! -f ${1:-} ]]; then
    echo "gte: not run, it needs ps1-tests' recording"
    exit 0
fi
out=${OUT:-$src/build-host/gte-test}
mkdir -p "$out"
g++ -std=c++17 -O1 -fsanitize=address -DSWANSTATION_STANDALONE=1 -I"$src/src" -I"$src/src/core" -I"$src/dep" \
    -I"$src/dep/libretro-common/include" -o "$out/gte" "$here/gte.cpp"
"$out/gte" "$1"
