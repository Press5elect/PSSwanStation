#!/usr/bin/env bash
# PSSwanStation - dma.c, a program that uses the console's DMA controller,
# run in the PC build with the interpreter and the recompiler, and what
# it read checked against what is known of the console.
#
#   ps5/tests/dma/run.sh
#
# Needs what ps5/tests/gpu/run.sh needs. Environment: HOST the folder of the PC
# build (build-host), OUT a folder for the results.
#
# SPDX-FileCopyrightText: 2026 Press5elect
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
src=$(cd -- "$here/../../.." && pwd)
guest="$src/tests/guest"
host=${HOST:-$src/build-host}
out=${OUT:-$host/dma-test}
rm -f "$out"/*.vram
mkdir -p "$out"

flags="--target=mipsel-unknown-none -march=mips1 -mno-abicalls -fno-pic -G0 -O2 -ffreestanding -fno-builtin -nostdlib"
clang $flags -c "$guest/crt0.S" -o "$out/crt0.o" 2>/dev/null
clang $flags -c "$here/dma.c" -o "$out/dma.o" 2> >(grep -v experimental >&2)
ld.lld -T "$guest/rom.ld" "$out/crt0.o" "$out/dma.o" -o "$out/dma.elf"
llvm-objcopy -O binary -j .reset -j .magic -j .params -j .exc -j .text -j .rodata "$out/dma.elf" "$out/dma.rom"

for cpu in Interpreter Recompiler; do
    root="$out/root-$cpu"
    rm -rf "$root"
    mkdir -p "$root/bios" "$root/data"
    python3 "$guest/mkrom.py" "$out/dma.rom" "$root/bios/scph5501.bin"
    cp -- "$src/ps5/CHANGELOG.txt" "$root/"
    printf 'splash = 0\nseen_build = 1000000\nupdate_check = 0\ncovers = 0\n' > "$root/frontend.cfg"
    printf '%s\n' 'swanstation_GPU_Renderer = "Software"' 'swanstation_BIOS = "scph5501.bin"' \
        "swanstation_CPU_ExecutionMode = \"$cpu\"" > "$root/data/options.cfg"
    (cd "$host" && SWANSTATION_BOOT_BIOS=1 SWANSTATION_FRAME_CLOCK=1 SWANSTATION_ROOT="$root" \
        SWANSTATION_FRAMES=130 SWANSTATION_SIZE=640x480 SWANSTATION_VRAM_DUMP="120:$out/$cpu.vram" \
        timeout 120 ./swanstation > "$root/run.log" 2>&1) || true
    [[ -f $out/$cpu.vram ]] || { echo "dma test: no video memory was written ($cpu)"; tail -5 "$root/run.log"; exit 1; }
done
python3 -I "$here/dma.py" "$out/Interpreter.vram" "$out/Recompiler.vram"
