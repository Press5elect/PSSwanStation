#!/usr/bin/env bash
# PSSwanStation - display.c run in the PC build with both renderers, and the
# screen checked: a movie's smoothed colours take nothing from beside the
# picture, and a display that is off is black.
#
#   ps5/tests/display/run.sh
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
out=${OUT:-$host/display-test}
mkdir -p "$out"

flags="--target=mipsel-unknown-none -march=mips1 -mno-abicalls -fno-pic -G0 -O2 -ffreestanding -fno-builtin -nostdlib"
clang $flags -c "$guest/crt0.S" -o "$out/crt0.o" 2>/dev/null
clang $flags -c "$here/display.c" -o "$out/display.o" 2> >(grep -v experimental >&2)
ld.lld -T "$guest/rom.ld" "$out/crt0.o" "$out/display.o" -o "$out/display.elf"
llvm-objcopy -O binary -j .reset -j .magic -j .params -j .exc -j .text -j .rodata "$out/display.elf" "$out/display.rom"

run()
{
    local name=$1 renderer=$2 scale=$3 mode=$4 root="$out/root-$1" crop=None
    [[ $mode == 0 ]] || crop=Overscan
    rm -rf "$root"
    mkdir -p "$root/bios" "$root/data"
    python3 "$guest/mkrom.py" "$out/display.rom" "$root/bios/scph5501.bin" 1 "$mode"
    cp -- "$src/ps5/CHANGELOG.txt" "$root/"
    printf 'splash = 0\nseen_build = 1000000\nupdate_check = 0\ncovers = 0\n' > "$root/frontend.cfg"
    printf '%s\n' "swanstation_GPU_Renderer = \"$renderer\"" "swanstation_GPU_ResolutionScale = \"$scale\"" \
        'swanstation_BIOS = "scph5501.bin"' "swanstation_Display_CropMode = \"$crop\"" \
        'swanstation_GPU_ChromaSmoothing24Bit = "true"' 'swanstation_GPU_ShaderPrecompile = "Disabled"' \
        > "$root/data/options.cfg"
    printf '100 shot movie\n250 shot on\n320 shot off\n400 shot again\n500 shot white\n640 shot edge\n' > "$root/script.txt"
    (cd "$host" && SWANSTATION_BOOT_BIOS=1 SWANSTATION_FRAME_CLOCK=1 SWANSTATION_ROOT="$root" \
        SWANSTATION_SCRIPT="$root/script.txt" SWANSTATION_FRAMES=650 SWANSTATION_SIZE=1280x960 \
        timeout 120 ./swanstation > "$root/run.log" 2>&1) || true
}

run software Software 1 0 &
run software-cut Software 1 1 &
run vulkan1 Vulkan 1 0 &
run vulkan1-cut Vulkan 1 1 &
run vulkan4 Vulkan 4 0 &
wait
python3 -I "$here/display.py" "$out" software software-cut vulkan1 vulkan1-cut vulkan4
