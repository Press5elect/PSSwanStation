#!/usr/bin/env bash
# PSSwanStation - ps1-tests' own GPU programs, run from a disc in the PC build
# with both renderers, against the console's video memory.
#
#   PS1_TESTS=<ps1-tests' unpacked release> ps5/tests/gpu/programs.sh
#
# The release of github.com/JaCzekanski/ps1-tests has the programs and the
# console's pictures. No BIOS is needed. Needs pycdlib and Pillow. Environment:
# HOST the folder of the PC build (build-host), OUT a folder for the results,
# JOBS runs at a time (4).
#
# SPDX-FileCopyrightText: 2026 Press5elect
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
src=$(cd -- "$here/../../.." && pwd)
host=${HOST:-$src/build-host}
out=${OUT:-$host/gpu-programs}
if [[ ! -f ${PS1_TESTS:-}/gpu/triangle/triangle.exe ]]; then
    echo "gpu programs: not run, PS1_TESTS is not ps1-tests' unpacked release"
    exit 0
fi
programs=(triangle quad lines rectangles clipping transparency texture-overflow uv-interpolation clut-cache)
mkdir -p "$out"

run()
{
    local name=$1 renderer=$2 root="$out/$2-$1"
    rm -rf "$root"
    mkdir -p "$root/bios" "$root/data"
    cp -- "$src/ps5/CHANGELOG.txt" "$root/"
    printf 'splash = 0\nseen_build = 1000000\nupdate_check = 0\ncovers = 0\n' > "$root/frontend.cfg"
    printf '%s\n' "swanstation_GPU_Renderer = \"$renderer\"" 'swanstation_GPU_ResolutionScale = "1"' \
        'swanstation_GPU_ShaderPrecompile = "Disabled"' > "$root/data/options.cfg"
    (cd "$host" && SWANSTATION_FRAME_CLOCK=1 SWANSTATION_ROOT="$root" SWANSTATION_GAME="$out/$name.cue" \
        SWANSTATION_FRAMES=1210 SWANSTATION_SIZE=640x480 SWANSTATION_VRAM_DUMP="1200:$root/vram" \
        timeout 300 ./swanstation > "$root/run.log" 2>&1) || true
}

for name in "${programs[@]}"; do
    python3 "$src/ps5/tools/make-test-disc.py" "$out/$name.cue" --exe "$PS1_TESTS/gpu/$name/$name.exe" > /dev/null
done
jobs=0
for name in "${programs[@]}"; do
    for renderer in Software Vulkan; do
        run "$name" "$renderer" &
        jobs=$((jobs + 1))
        [[ $jobs -lt ${JOBS:-4} ]] || { wait -n; jobs=$((jobs - 1)); }
    done
done
wait
python3 -I "$here/programs.py" "$out" "$PS1_TESTS" "${programs[@]}"
