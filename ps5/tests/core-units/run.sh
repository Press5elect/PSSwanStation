#!/usr/bin/env bash
# PSSwanStation - parts of the emulator on their own, with nothing round them:
# the cheats' conditions, the memory card's file, the timers, the
# processor's rare cases, and what controllers, multitap and card answer.
#
#   ps5/tests/core-units/run.sh
#
# Needs g++ and the test core's objects (make -f Makefile.libretro).
# Environment: OUT a folder for the results.
#
# SPDX-FileCopyrightText: 2026 Press5elect
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
src=$(cd -- "$here/../../.." && pwd)
out=${OUT:-$(mktemp -d)}
mkdir -p "$out"
cd "$src"
[[ -f src/common/string.o ]] || { echo "core-units: build the test core first (make -f Makefile.libretro)"; exit 2; }
flags="-std=c++20 -g -O1 -fsanitize=address,undefined -fno-access-control -fno-strict-aliasing -Isrc -Idep/libretro-common/include"
common="src/common/string.o src/common/string_util.o src/common/byte_stream.o src/common/file_system.o src/common/log.o
    src/common/state_wrapper.o $(echo dep/libretro-common/*/*.o)"
build() { # name, the emulator's files
    local name=$1 objects=() file
    shift
    for file; do
        g++ $flags -w -c "src/core/$file.cpp" -o "$out/$name.$file.o"
        objects+=("$out/$name.$file.o")
    done
    # What is not named here is not reached by the test.
    g++ $flags -w "$here/$name.cpp" "${objects[@]}" $common -Wl,--unresolved-symbols=ignore-all -o "$out/$name"
}
# The processor with its recompiler: as the test core compiles it (no
# sanitizer: the code it writes is not theirs).
cpu() {
    local flags="-std=gnu++17 -g -O1 -w -fno-strict-aliasing -DWITH_RECOMPILER=1 -DRETRO_ATOMIC_FORCE_GCC_NEW -Isrc -Idep/xbyak/xbyak -Idep/libretro-common/include" file
    for file in cpu_core cpu_code_cache cpu_types cpu_recompiler_code_generator cpu_recompiler_code_generator_generic \
        cpu_recompiler_code_generator_x64 cpu_recompiler_register_cache bus gte pgxp timing_event settings; do
        echo "src/core/$file.cpp $out/cpu-$file.o"
    done > "$out/cpu-files"
    for file in page_fault_handler jit_code_buffer memory_arena; do echo "src/common/$file.cpp $out/cpu-$file.o"; done >> "$out/cpu-files"
    echo "$here/cpu.cpp $out/cpu-test.o" >> "$out/cpu-files"
    xargs -P 4 -L 1 sh -c "g++ $flags -c \"\$0\" -o \"\$1\"" < "$out/cpu-files"
    g++ -no-pie "$out"/cpu-*.o ${common/src\/common\/log.o/} -Wl,--unresolved-symbols=ignore-all -lpthread -o "$out/cpu"
}
build cheats cheats & build card memory_card memory_card_image & build timers timers & cpu &
build pads pad multitap analog_controller digital_controller controller memory_card memory_card_image &
g++ ${flags/c++20/c++17} -w "$here/xa.cpp" src/common/cd_xa.cpp $common -Wl,--unresolved-symbols=ignore-all -o "$out/xa" &
for job in $(jobs -p); do wait "$job"; done
status=0
rm -rf "$out/cards"; mkdir -p "$out/cards"
for test in cheats "card $out/cards" timers cpu xa pads; do
    echo "${test%% *}"
    "$out/"$test || status=1
done
exit $status
