#!/usr/bin/env bash
# PSSwanStation - broken, patched and multi-disc images through the emulator's
# own readers, under the address and undefined-behaviour sanitizers.
#
#   ps5/tests/disc-images/run.sh
#
# Builds the core's libraries with the sanitizers in $BUILD (build-asan-core,
# shared with core-programs; the first time takes a minute or more).
#
# SPDX-FileCopyrightText: 2026 Press5elect
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
src=$(cd -- "$here/../../.." && pwd)
build=${BUILD:-$src/build-asan-core}
[[ -f $build/build.ninja ]] || cmake -S "$src" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_C_COMPILER=clang \
    -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_C_FLAGS="-fsanitize=address,undefined -fno-sanitize=function -O1 -g1" \
    -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-sanitize=function -O1 -g1" > /dev/null 2>&1
cmake --build "$build" > /dev/null
work=$(mktemp -d)
trap 'rm -rf -- "${work:?}"' EXIT
cd "$work"
mapfile -t libs < <(find "$build" -name '*.a' ! -name libcore.a)
clang++ -std=c++17 -g -fsanitize=address,undefined -fno-sanitize-recover=all -I"$src/src" -I"$src/dep/libretro-common/include" \
    "$here/test.cpp" -Wl,--start-group "${libs[@]}" -Wl,--end-group -lpthread -ldl -o "$work/test" 2> cc.log || { grep -m5 error cc.log; exit 1; }

timeout 40 ./test 2> err.log || { echo "disc-images: FAILED"; grep -m1 -A22 "runtime error\|ERROR: " err.log; exit 1; }
