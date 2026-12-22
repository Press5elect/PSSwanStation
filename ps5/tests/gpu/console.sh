#!/usr/bin/env bash
# PSSwanStation - gpu_console.c drawn by the software renderer and by the
# hardware renderer (Vulkan, the PC's driver): the first four modes against
# the console's own video memory, the random runs one against the other.
#
#   ps5/tests/gpu/console.sh [SCALE...]        (default: 1 4)
#
# Needs what run.sh needs. PS1_TESTS is a checkout of
# github.com/JaCzekanski/ps1-tests, whose pictures of the console's memory the
# first four modes are compared with (without it only the random runs are
# checked). Environment: GPU_OPTIONS adds lines to data/options.cfg for the
# hardware runs, OUT a folder for the results, JOBS runs at a time (4), HOST
# the folder of the PC build (build-host).
#
# SPDX-FileCopyrightText: 2026 Press5elect
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
src=$(cd -- "$here/../../.." && pwd)
guest="$src/tests/guest"
host=${HOST:-$src/build-host}
out=${OUT:-$host/gpu-console}
scales=("$@")
[[ ${#scales[@]} -gt 0 ]] || scales=(1 4)
modes=(${MODES:-0 1 2 3 16 17 18 19 20 21 22 23 24 25 28 29 30 31 50 51 55 82 83 114 146})
mkdir -p "$out"

flags="--target=mipsel-unknown-none -march=mips1 -mno-abicalls -fno-pic -G0 -O2 -ffreestanding -fno-builtin -nostdlib -mno-check-zero-division"
clang $flags -c "$guest/crt0.S" -o "$out/crt0.o" 2>/dev/null
clang $flags -c "$here/gpu_console.c" -o "$out/gpu_console.o" 2> >(grep -v experimental >&2)
ld.lld -T "$guest/rom.ld" "$out/crt0.o" "$out/gpu_console.o" -o "$out/gpu_console.elf"
llvm-objcopy -O binary -j .reset -j .magic -j .params -j .exc -j .text -j .rodata "$out/gpu_console.elf" "$out/gpu_console.rom"

# run NAME RENDERER SCALE MODE: one run in a root of its own; video memory in NAME.vram
run()
{
    local name=$1 renderer=$2 scale=$3 mode=$4 root="$out/root-$1"
    rm -rf "$root" "$out/$name.vram"
    mkdir -p "$root/bios" "$root/data"
    python3 "$guest/mkrom.py" "$out/gpu_console.rom" "$root/bios/scph5501.bin" "${SEED:-1}" "$mode"
    cp -- "$src/ps5/CHANGELOG.txt" "$root/"
    printf 'splash = 0\nseen_build = 1000000\nupdate_check = 0\ncovers = 0\n' > "$root/frontend.cfg"
    {
        echo "swanstation_GPU_Renderer = \"$renderer\""
        echo "swanstation_GPU_ResolutionScale = \"$scale\""
        echo "swanstation_GPU_ShaderPrecompile = \"Disabled\""
        echo "swanstation_BIOS = \"scph5501.bin\""
        [[ $renderer == Software ]] || printf '%s\n' "${GPU_OPTIONS:-}"
    } > "$root/data/options.cfg"
    (cd "$host" && SWANSTATION_BOOT_BIOS=1 SWANSTATION_FRAME_CLOCK=1 SWANSTATION_ROOT="$root" \
        SWANSTATION_FRAMES=610 SWANSTATION_SIZE=640x480 \
        SWANSTATION_VRAM_DUMP="600:$out/$name.vram" timeout 300 ./swanstation > "$root/run.log" 2>&1) || true
    [[ -f $out/$name.vram ]] || { echo "console test: $name wrote no video memory"; exit 1; }
}

jobs=0
for mode in "${modes[@]}"; do
    for scale in 0 "${scales[@]}"; do
        if [[ $scale == 0 ]]; then run "sw-$mode" Software 1 "$mode" & else run "hw$scale-$mode" Vulkan "$scale" "$mode" & fi
        jobs=$((jobs + 1))
        [[ $jobs -lt ${JOBS:-4} ]] || { wait -n; jobs=$((jobs - 1)); }
    done
done
wait
python3 -I "$here/console.py" "$out" "${PS1_TESTS:--}" "$(IFS=,; echo "${modes[*]}")" "${scales[@]}"
