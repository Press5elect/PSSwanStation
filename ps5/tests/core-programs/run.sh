#!/usr/bin/env bash
# PSSwanStation - small programs of our own on the emulator's core (built with
# the sanitizers), and what the core does with the files it is given:
#   - the drive acknowledges Init once, then says it is done
#   - the drive takes the console's time to pause at either speed, and refuses
#     to while it seeks
#   - the drive refuses a command with too many parameters
#   - the MDEC gives grey blocks whole, by DMA of 32 words and by hand
#   - keys the sound processor has taken are gone from its register
#   - an interrupt let in for a moment, a load in flight, coprocessors that are
#     off, and registers read back, with each of the three processor cores
#   - a memory card says when a sector's checksum was wrong
#   - the MDEC takes a table after a command word of zero
#   - a .psf's program is loaded to its last word
#   - a reset with runahead on, and a button pressed right after it, stays one
#   - a memory card file of the wrong size is kept, and not written over
#
#   ps5/tests/core-programs/run.sh
#
# Needs clang, ld.lld, llvm-objcopy, python3. $BUILD as in disc-images.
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
trap '[[ -n ${KEEP:-} ]] || rm -rf -- "${work:?}"' EXIT
guest="$src/tests/guest"
clang -O1 -g -fsanitize=address,undefined -fno-sanitize=function -I"$src/src/libretro" -I"$src/dep/libretro-common/include" \
    "$src/tests/harness/frontend.c" -o "$work/frontend" -ldl \
    -fsanitize-link-c++-runtime -lstdc++
flags="--target=mipsel-unknown-none -march=mips1 -mno-abicalls -fno-pic -G0 -O2 -ffreestanding -fno-builtin -nostdlib"
fail=0
check() { if [[ $1 == "$2" ]]; then echo "  ok    $3"; else echo "  FAIL  $3 (got: $1)"; fail=1; fi; }

# rom NAME: built once. run NAME DIR MODE FRAMES DUMP [content]: its memory in $work/run.log
rom() {
    clang $flags -c "$guest/crt0.S" -o "$work/crt0.o" 2>/dev/null
    clang $flags -c "$1" -o "$work/rom.o" 2> >(grep -v "experimental\|warning generated" >&2)
    ld.lld -T "$guest/rom.ld" "$work/crt0.o" "$work/rom.o" -o "$work/rom.elf"
    llvm-objcopy -O binary -j .reset -j .magic -j .params -j .exc -j .text -j .rodata "$work/rom.elf" "$work/rom.rom"
}
run() {
    mkdir -p "$1"
    python3 "$guest/mkrom.py" "$work/rom.rom" "$1/bios.bin" 1 "$2"
    FE_CPU=${CPU:-Interpreter} FE_FASTMEM=${FASTMEM:-MMap} FE_DIR="$1" RAMDUMP="$4" timeout 200 "$work/frontend" \
        "$build/swanstation_libretro.so" "$3" ${5:-} > "$work/run.log" 2>&1 || { tail -5 "$work/run.log"; fail=1; }
    if grep -q "runtime error\|ERROR: AddressSanitizer" "$work/run.log"; then grep -m3 "runtime error\|ERROR:" "$work/run.log"; fail=1; fi
}
word() { awk -v a="$(printf %08x "$1")" 'NF == 2 && $1 == a { print $2; exit }' "$work/run.log"; }

python3 "$src/tests/make_disc.py" "$work" > /dev/null
rom "$here/cd_init.c"
run "$work/cd" 0 60 0:20 "$work/disc.cue"
kinds=""; for i in 0 1 2; do w=$(word $((4 + i * 8))); kinds+="$((0x${w:-0} & 7)) "; done
check "$kinds" "3 2 0 " "Init: acknowledged once (INT3), then done (INT2)"

rom "$here/cd_pause.c"
run "$work/pause" 0 900 0:16 "$work/disc.cue"
check "$(word 0)" "00c0ffee" "(the pause program ran to its end)"
# psx-spx: 2168860 and 1097107 cycles, 7666 when paused already; a line is 2152.9 of them
near() { local got=$((0x$(word "$1"))); (( got >= $2 - 3 && got <= $2 + 3 )) && echo ok || echo "$got lines"; }
check "$(near 4 1007)" ok "Pause at single speed: 1007 lines"
check "$(near 8 510)" ok "Pause at double speed: 510 lines"
check "$(near 12 4)" ok "Pause when paused: 4 lines"
check "$(( 0x$(word 44) & 7 )) $(( (0x$(word 44) >> 16) & 255 ))" "5 128" "Pause during a seek: refused (INT5, 80h)"
check "$(( 0x$(word 48) & 7 ))" 2 "and the seek ends as it would have"
check "$(( 0x$(word 52) & 7 )) $(( 0x$(word 56) > 0 )) $(( 0x$(word 60) & 7 ))" "3 1 2" "Pause sent again until it is taken"

rom "$here/cd_params.c"
run "$work/params" 0 300 0:40 "$work/disc.cue"
check "$(word 0)" "00c0ffee" "(the parameter program ran to its end)"
got=""; for i in 1 2 3 4 5 6 7 8; do got+="$(word $((i * 4))) "; done
# interrupt, answers, their second byte: Getstat, Setmode, Setloc and Play with one too many, Setloc right,
# GetTD of track 0Ah and 01h, Test 05h
check "$got" "00200205 00200205 00200205 00200205 00000001 00100205 00000003 00000002 " \
    "too many parameters (20h) and a track that is no number (10h): refused; Test 05h: two answers"

rom "$here/mdec_mono.c"
run "$work/mono" 0 200 0:20
[[ -z ${KEEP:-} ]] || cp "$work/run.log" "$KEEP"
check "$(word 0)" "00c0ffee" "(the grey-block program ran to its end)"
check "$(word 4) $(word 8)" "00000000 00000000" "grey blocks by DMA of 32 words: every word, 8 and 4 bits"
check "$(word 12) $(word 16)" "00000000 00000000" "and read by hand"
check "$(word 20)" "$(printf %08x $((0x80000000 | 0xffff)))" "the MDEC's status after a table: no parameters left (FFFFh)"
check "$(word 24)" "00000000" "keys taken are gone from KON at once"

rom "$here/cpu_edges.c"
for cpu in Interpreter CachedInterpreter Recompiler; do
    CPU=$cpu FASTMEM=$([[ $cpu == Recompiler ]] && echo Disabled || echo MMap) run "$work/edges" 0 60 0:20
    check "$(word 0)" "00c0ffee" "$cpu (the program ran to its end)"
    check "$(word 4) $(word 8)" "00000001 00000001" "$cpu: an interrupt let in for a moment is taken"
    check "$(word 12)" "44556677" "$cpu: lwl by the old address, lwr by the one just loaded"
    check "$(word 16) $(word 20)" "19191919 00000000" "$cpu: a coprocessor that is off raises an exception"
    got=""; for i in 6 7 8 9 10 11 12 13 14; do got+="$(word $((i * 4))) "; done
    check "$got" "00003f2f 00000038 00001f2f 00000078 80040000 14802000 00000002 00000000 0007fc05 " "$cpu: registers read back"
done

rom "$here/card_write.c"
FE_CARD=Shared run "$work/cardwrite" 0 120 0:12
check "$(word 0)" "00c0ffee" "(the card program ran to its end)"
check "$(( 0x$(word 32) )) $(( 0x$(word 36) ))" "92 93" "a card acknowledges a sector (5Ch, 5Dh)"
check "$(( 0x$(word 4) )) $(( 0x$(word 8) )) $(( 0x$(word 12) ))" "71 78 71" "and says 47h, 4Eh for a wrong checksum, 47h again"

rom "$here/mdec_nop.c"
run "$work/mdec" 0 60 0:8
check "$(word 12)" "$(word 20)" "the MDEC is ready again after a table that followed a zero"
check "$(word 24)" "00c0ffee" "(the program ran to its end)"

rom "$guest/pad_poll.c"
python3 - "$work" <<'PY'
import struct, sys, zlib
for size in (2048, 4096):
    head = bytearray(2048)
    head[0:8] = b"PS-X EXE"
    struct.pack_into("<IIII", head, 0x10, 0x80010000, 0, 0x80100000, size)
    struct.pack_into("<I", head, 0x30, 0x801FF000)
    packed = zlib.compress(bytes(head) + b"".join(struct.pack("<I", 0xAB000000 | i) for i in range(size // 4)))
    open("%s/p%d.psf" % (sys.argv[1], size), "wb").write(b"PSF\x01" + struct.pack("<III", 0, len(packed), zlib.crc32(packed)) + packed)
PY
for size in 2048 4096; do
    run "$work/psf" 0 1 "$((0x100000 + size - 4)):1" "$work/p$size.psf"
    check "$(word $((0x100000 + size - 4)))" "$(printf ab%06x $((size / 4 - 1)))" "a .psf of $size bytes: its last word"
done

if FE_RUNAHEAD=2 RESETTEST=1 run "$work/reset" 0 120 0:1 && grep -q "reset test:" "$work/run.log"; then
    read -r _ _ before _ after _ < <(grep "reset test:" "$work/run.log" | tr -d ,)
    check "$(( after < before / 4 ))" 1 "a reset with runahead on stays a reset ($before, then $after)"
fi

card="$work/card/duckstation_shared_card_1.mcd"
mkdir -p "$work/card"
head -c 134976 /dev/urandom > "$card"
before=$(sha256sum < "$card")
FE_CARD=Shared run "$work/card" 0 120 0:1
kept=$(ls "$work/card"/*.unreadable 2>/dev/null | head -1 || true)
[[ -n $kept ]] || kept=$card
check "$(sha256sum < "$kept")" "$before" "a memory card file of the wrong size is kept"
check "$(stat -c %s "$card" 2>/dev/null)" "131072" "and an empty card is in its place"

[[ $fail == 0 ]] && echo "core-programs: passed" || echo "core-programs: FAILED"
exit $fail
