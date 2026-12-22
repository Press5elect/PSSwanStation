#!/usr/bin/env bash
# PSSwanStation - spu_console.c, a program for the console's sound chip, run in
# the PC build, and what it read checked against what is known of the console.
#
#   ps5/tests/spu/run.sh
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
out=${OUT:-$host/spu-console}
root="$out/root"
rm -rf "$root" "$out/spu.vram"
mkdir -p "$root/bios" "$root/data"

flags="--target=mipsel-unknown-none -march=mips1 -mno-abicalls -fno-pic -G0 -O2 -ffreestanding -fno-builtin -nostdlib -mno-check-zero-division"
clang $flags -c "$guest/crt0.S" -o "$out/crt0.o" 2>/dev/null
clang $flags -c "$here/spu_console.c" -o "$out/spu_console.o" 2> >(grep -v experimental >&2)
ld.lld -T "$guest/rom.ld" "$out/crt0.o" "$out/spu_console.o" -o "$out/spu_console.elf"
llvm-objcopy -O binary -j .reset -j .magic -j .params -j .exc -j .text -j .rodata "$out/spu_console.elf" "$out/spu_console.rom"
python3 "$guest/mkrom.py" "$out/spu_console.rom" "$root/bios/scph5501.bin"
cp -- "$src/ps5/CHANGELOG.txt" "$root/"
printf 'splash = 0\nseen_build = 1000000\nupdate_check = 0\ncovers = 0\n' > "$root/frontend.cfg"
printf 'swanstation_GPU_Renderer = "Software"\nswanstation_BIOS = "scph5501.bin"\n' > "$root/data/options.cfg"
(cd "$host" && SWANSTATION_BOOT_BIOS=1 SWANSTATION_FRAME_CLOCK=1 SWANSTATION_ROOT="$root" \
    SWANSTATION_FRAMES=910 SWANSTATION_SIZE=640x480 \
    SWANSTATION_VRAM_DUMP="900:$out/spu.vram" timeout 300 ./swanstation > "$root/run.log" 2>&1) || true
[[ -f $out/spu.vram ]] || { echo "sound test: no video memory was written"; exit 1; }
python3 -I "$here/spu.py" "$out/spu.vram"
