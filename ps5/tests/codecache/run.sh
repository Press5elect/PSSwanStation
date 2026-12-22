#!/usr/bin/env bash
# PSSwanStation - codecache.c, a program that changes its own code, run in the
# PC build with the interpreters, with the recompiler in its two ways to reach
# memory, and with 8 MB of memory.
#
#   ps5/tests/codecache/run.sh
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
out=${OUT:-$host/codecache-test}
rm -f "$out"/*.vram
mkdir -p "$out"

flags="--target=mipsel-unknown-none -march=mips1 -mno-abicalls -fno-pic -G0 -O2 -ffreestanding -fno-builtin -nostdlib"
clang $flags -c "$guest/crt0.S" -o "$out/crt0.o" 2>/dev/null
clang $flags -c "$here/codecache.c" -o "$out/codecache.o" 2> >(grep -v experimental >&2)
ld.lld -T "$guest/rom.ld" "$out/crt0.o" "$out/codecache.o" -o "$out/codecache.elf"
llvm-objcopy -O binary -j .reset -j .magic -j .params -j .exc -j .text -j .rodata "$out/codecache.elf" "$out/codecache.rom"

for run in Interpreter CachedInterpreter Recompiler RecompilerLUT Recompiler8MB RecompilerLUT8MB; do
    cpu=${run%8MB}; cpu=${cpu%LUT}
    fastmem=Disabled; [[ $run == *LUT* ]] && fastmem=LUT
    big=false; [[ $run == *8MB ]] && big=true
    root="$out/root-$run"
    rm -rf "$root"
    mkdir -p "$root/bios" "$root/data"
    python3 "$guest/mkrom.py" "$out/codecache.rom" "$root/bios/scph5501.bin"
    cp -- "$src/ps5/CHANGELOG.txt" "$root/"
    printf 'splash = 0\nseen_build = 1000000\nupdate_check = 0\ncovers = 0\n' > "$root/frontend.cfg"
    printf '%s\n' 'swanstation_GPU_Renderer = "Software"' 'swanstation_BIOS = "scph5501.bin"' \
        "swanstation_CPU_ExecutionMode = \"$cpu\"" \
        "swanstation_CPU_FastmemMode = \"$fastmem\"" \
        'swanstation_CPU_FastmemRewrite = "true"' "swanstation_Console_Enable8MBRAM = \"$big\"" > "$root/data/options.cfg"
    (cd "$host" && SWANSTATION_BOOT_BIOS=1 SWANSTATION_FRAME_CLOCK=1 SWANSTATION_ROOT="$root" \
        SWANSTATION_FRAMES=70 SWANSTATION_SIZE=640x480 SWANSTATION_VRAM_DUMP="60:$out/$run.vram" \
        timeout 120 ./swanstation > "$root/run.log" 2>&1) || true
    [[ -f $out/$run.vram ]] || { echo "code cache test: no video memory was written ($run)"; tail -5 "$root/run.log"; exit 1; }
done
python3 -I "$here/codecache.py" "$out"/{Interpreter,CachedInterpreter,Recompiler,RecompilerLUT,Recompiler8MB,RecompilerLUT8MB}.vram
