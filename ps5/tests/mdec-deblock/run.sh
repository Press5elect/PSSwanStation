#!/usr/bin/env bash
# PSSwanStation - the MDEC deblocking test: a picture coded for the MDEC
# (encode.py), played through the emulated MDEC and GPU by player.c the way
# movie players copy it to video memory, with deblocking off and on, and
# measured against the picture before coding (measure.py).
#
#   ps5/tests/mdec-deblock/run.sh [QSCALE...]     (default: 4 8 16)
#
# Checks, and fails when one does not hold:
#   - with deblocking off, video memory is the same as with the option not
#     set at all (the original output)
#   - with deblocking on (Medium, the defaults): less of a block grid; at
#     24-bit a picture closer to the original (PSNR), at 15-bit one no more
#     than 0.1 dB further from it (32 levels a channel leave a filter nothing
#     to restore); the hard edges no more than 0.1 dB further
#   - copying each column twice gives the same picture as copying it once
# Environment: DEPTHS (default "3 2": 15-bit and 24-bit), RENDERER (default
# Software), VARIANTS (settings to try, default all), EXTRA_OPTIONS (lines
# added to every run's options, e.g. the MDEC's new routines:
# 'swanstation_Hacks_OldMDECRoutines = "false"'), OUT (default
# build-host/mdec-deblock-test).
#
# Needs the PC build (build-host), clang, ld.lld, llvm-objcopy, python3 with
# numpy and Pillow.
#
# SPDX-FileCopyrightText: 2026 Press5elect
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
src=$(cd -- "$here/../../.." && pwd)
guest="$src/tests/guest"
out=$(mkdir -p "${OUT:-$src/build-host/mdec-deblock-test}" && cd -- "${OUT:-$src/build-host/mdec-deblock-test}" && pwd)
qscales=("$@")
[[ ${#qscales[@]} -gt 0 ]] || qscales=(4 8 16)
depths=(${DEPTHS:-3 2})
renderer=${RENDERER:-Software}
mkdir -p "$out"

flags="--target=mipsel-unknown-none -march=mips1 -mno-abicalls -fno-pic -G0 -O2 -ffreestanding -fno-builtin -nostdlib"
clang $flags -c "$guest/crt0.S" -o "$out/crt0.o" 2>/dev/null
clang $flags -c "$here/player.c" -o "$out/player.o" 2> >(grep -v experimental >&2)
ld.lld -T "$guest/rom.ld" "$out/crt0.o" "$out/player.o" -o "$out/player.elf"
llvm-objcopy -O binary -j .reset -j .magic -j .params -j .exc -j .text -j .rodata "$out/player.elf" "$out/player.rom"
[[ $(stat -c %s "$out/player.rom") -le 65536 ]] || { echo "mdec-deblock: player larger than 64 KB"; exit 1; }

# run NAME BLOB MODE OPTION-LINES: one run; video memory in NAME.vram
run()
{
    local name=$1 blob=$2 mode=$3 options=$4 root="$out/root-$1"
    rm -rf "$root"
    mkdir -p "$root/bios" "$root/data"
    python3 - "$out/player.rom" "$blob" "$out/$name.rom" <<'EOF'
import sys
rom = bytearray(open(sys.argv[1], 'rb').read())
rom += b'\0' * (0x10000 - len(rom))
rom += open(sys.argv[2], 'rb').read()
open(sys.argv[3], 'wb').write(rom)
EOF
    python3 "$guest/mkrom.py" "$out/$name.rom" "$root/bios/scph5501.bin" 1 "$mode"
    cp -- "$src/ps5/CHANGELOG.txt" "$root/"
    printf 'splash = 0\nseen_build = 1000000\nupdate_check = 0\ncovers = 0\n' > "$root/frontend.cfg"
    {
        echo "swanstation_GPU_Renderer = \"$renderer\""
        echo "swanstation_BIOS = \"scph5501.bin\""
        printf '%s\n' "$options"
        printf '%s\n' "${EXTRA_OPTIONS:-}"
    } > "$root/data/options.cfg"
    (cd "$src/build-host" && SWANSTATION_BOOT_BIOS=1 SWANSTATION_FRAME_CLOCK=1 SWANSTATION_ROOT="$root" \
        SWANSTATION_FRAMES=70 SWANSTATION_SIZE=640x480 \
        SWANSTATION_VRAM_DUMP="60:$out/$name.vram" timeout 300 ./swanstation > "$root/run.log" 2>&1) || true
    [[ -f $out/$name.vram ]] || { echo "mdec-deblock: $name wrote no video memory"; tail -20 "$root/psswanstation-boot.log"; exit 1; }
}

variants=(${VARIANTS:-low medium high medium-fixed medium-rgb})
opts()
{
    case $1 in
        unset) echo "" ;;
        off) echo 'swanstation_GPU_MDECDeblocking = "false"' ;;
        low) printf '%s\n' 'swanstation_GPU_MDECDeblocking = "true"' 'swanstation_GPU_MDECDeblockingStrength = "Low"' ;;
        medium) printf '%s\n' 'swanstation_GPU_MDECDeblocking = "true"' 'swanstation_GPU_MDECDeblockingStrength = "Medium"' ;;
        high) printf '%s\n' 'swanstation_GPU_MDECDeblocking = "true"' 'swanstation_GPU_MDECDeblockingStrength = "High"' ;;
        medium-fixed) printf '%s\n' 'swanstation_GPU_MDECDeblocking = "true"' 'swanstation_GPU_MDECDeblockingAdaptive = "false"' ;;
        medium-rgb) printf '%s\n' 'swanstation_GPU_MDECDeblocking = "true"' 'swanstation_GPU_MDECDeblockingChromaAware = "false"' ;;
    esac
}

fail=0
for depth in "${depths[@]}"; do
    for q in "${qscales[@]}"; do
        tag="d${depth}-q${q}"
        python3 "$here/encode.py" "$out/$tag.blob" "$out/original.png" "$q" "$depth"
        run "$tag-unset" "$out/$tag.blob" 0 "$(opts unset)"
        run "$tag-off" "$out/$tag.blob" 0 "$(opts off)"
        if ! cmp -s "$out/$tag-unset.vram" "$out/$tag-off.vram"; then
            echo "mdec-deblock: $tag: off differs from the original output"; fail=1
        fi
        base=$(python3 "$here/measure.py" "$out/original.png" "$out/$tag-off.vram" "$depth" "$out/$tag-off.png")
        echo "$tag off           $base"
        read -r bp be bb < <(sed 's/[a-z_]*=//g' <<< "$base")
        for v in "${variants[@]}"; do
            run "$tag-$v" "$out/$tag.blob" 0 "$(opts "$v")"
            m=$(python3 "$here/measure.py" "$out/original.png" "$out/$tag-$v.vram" "$depth" "$out/$tag-$v.png")
            printf '%s %-13s %s\n' "$tag" "$v" "$m"
            read -r p e b < <(sed 's/[a-z_]*=//g' <<< "$m")
            if [[ $v == medium ]]; then
                python3 -c "import sys; d,p,e,b,bp,be,bb=map(float,sys.argv[1:]); sys.exit(0 if ((p>bp if d==2 else p>bp-0.1) and b<bb and e>be-0.1) else 1)" \
                    "$depth" "$p" "$e" "$b" "$bp" "$be" "$bb" || { echo "mdec-deblock: $tag medium is not better"; fail=1; }
                run "$tag-$v-twice" "$out/$tag.blob" 1 "$(opts "$v")"
                cmp -s "$out/$tag-$v.vram" "$out/$tag-$v-twice.vram" || { echo "mdec-deblock: $tag copied twice differs"; fail=1; }
            fi
        done
    done
done
[[ $fail == 0 ]] && echo "mdec-deblock: all checks passed"
exit $fail
