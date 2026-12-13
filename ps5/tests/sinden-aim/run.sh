#!/usr/bin/env bash
# PSSwanStation - the Sinden Lightgun from its camera's pictures to the
# emulated PlayStation, on the PC: a stand-in gun (src/host/sinden_host.cpp,
# SWANSTATION_SINDEN_FAKE) sends pictures of the screen with its white border
# and the gun pointing at a known place, with buttons held; the title's
# tracker, aim, button mapping and host.cpp's light gun carry them to the
# GunCon in port 1, and gun_poll.c, run in place of the BIOS, reads the
# GunCon's reply into RAM, written out by SWANSTATION_RAM_DUMP.
#
#   ps5/tests/sinden-aim/run.sh
#
# Checks: the trigger on the picture is a shot at a place that moves the way
# the gun does; the trigger off the picture and the pump anywhere are shots
# off the screen (the GunCon's reload); the keys a and c are the GunCon's A,
# b and d and the third mouse button its B; nothing held is nothing pressed;
# the title's calibration moves the aim. Needs the PC build (build-host),
# clang, ld.lld, llvm-objcopy, python3.
#
# SPDX-FileCopyrightText: 2026 Press5elect
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
src=$(cd -- "$here/../../.." && pwd)
guest="$src/tests/guest"
out=$(mkdir -p "${OUT:-$src/build-host/sinden-aim-test}" && cd -- "${OUT:-$src/build-host/sinden-aim-test}" && pwd)

cmake --build "$src/build-host" --target swanstation >/dev/null
flags="--target=mipsel-unknown-none -march=mips1 -mno-abicalls -fno-pic -G0 -O2 -ffreestanding -fno-builtin -nostdlib"
clang $flags -c "$guest/crt0.S" -o "$out/crt0.o" 2>/dev/null
clang $flags -c "$here/gun_poll.c" -o "$out/gun_poll.o" 2> >(grep -v experimental >&2)
ld.lld -T "$guest/rom.ld" "$out/crt0.o" "$out/gun_poll.o" -o "$out/gun_poll.elf"
llvm-objcopy -O binary -j .reset -j .magic -j .params -j .exc -j .text -j .rodata "$out/gun_poll.elf" "$out/gun_poll.rom"
clang $flags -DSLOT2 -c "$here/gun_poll.c" -o "$out/gun_poll2.o" 2> >(grep -v experimental >&2)
ld.lld -T "$guest/rom.ld" "$out/crt0.o" "$out/gun_poll2.o" -o "$out/gun_poll2.elf"
llvm-objcopy -O binary -j .reset -j .magic -j .params -j .exc -j .text -j .rodata "$out/gun_poll2.elf" "$out/gun_poll2.rom"

# run NAME FAKE [FRONTEND-LINES]: prints the GunCon's reply as "buttons x y"
run()
{
    local name=$1 fake=$2 extra=${3:-} root="$out/root-$1"
    rm -rf "$root"
    mkdir -p "$root/bios" "$root/data"
    python3 "$guest/mkrom.py" "$out/${ROM:-gun_poll}.rom" "$root/bios/scph5501.bin" 1 0
    cp -- "$src/ps5/CHANGELOG.txt" "$root/"
    {
        printf 'splash = 0\nseen_build = 1000000\nupdate_check = 0\ncovers = 0\n'
        printf '%b' "${PORTS:-controller1 = 5\nsinden = 1\n}"
        printf 'sinden_border = 3\n'
        printf '%s\n' "$extra"
    } > "$root/frontend.cfg"
    printf 'swanstation_GPU_Renderer = "Software"\nswanstation_BIOS = "scph5501.bin"\n' > "$root/data/options.cfg"
    (cd "$src/build-host" && env ${ENVS:-} SWANSTATION_BOOT_BIOS=1 SWANSTATION_FRAME_CLOCK=1 SWANSTATION_ROOT="$root" \
        SWANSTATION_FRAMES=${FRAMES:-130} SWANSTATION_SIZE=1280x720 SWANSTATION_SINDEN_FAKE="$fake" \
        SWANSTATION_RAM_DUMP="120:$out/$name.ram" timeout 300 ./swanstation > "$root/run.log" 2>&1) || true
    [[ -f $out/$name.ram || -n ${ENVS:-} ]] || { echo "sinden-aim: $name wrote no RAM"; tail -20 "$root/psswanstation-boot.log"; exit 1; }
    [[ -f $out/$name.ram ]] || return 0
    python3 - "$out/$name.ram" <<'EOF'
import sys
ram = open(sys.argv[1], 'rb').read()
r = ram[0x100:0x109]
reads = int.from_bytes(ram[0:4], 'little')
if r[0] != 0x63 or r[1] != 0x5A or reads == 0:
    print('no-guncon %s reads=%d' % (r.hex(), reads)); sys.exit(0)
buttons = r[2] | (r[3] << 8)
x = r[4] | (r[5] << 8)
y = r[6] | (r[7] << 8)
print('%04x %d %d' % (buttons, x, y))
EOF
}

fail=0
check()
{
    local what=$1 ok=$2
    if [[ $ok == 1 ]]; then echo "  ok    $what"; else echo "  FAIL  $what"; fail=1; fi
}
# GunCon buttons, active low: trigger bit 13, A bit 3, B bit 14.
has() { (( (0x$1 & $2) == 0 )) && echo 1 || echo 0; }
hasnt() { (( (0x$1 & $2) != 0 )) && echo 1 || echo 0; }
offscreen() { [[ $2 == 1 && $3 == 10 ]] && echo 1 || echo 0; }

read -r b0 x0 y0 < <(run idle "0,0,0,0")
echo "idle: buttons $b0 at $x0,$y0"
check "nothing held: no button" "$(( $(hasnt "$b0" 0x2000) && $(hasnt "$b0" 0x0008) && $(hasnt "$b0" 0x4000) ))"

read -r bl xl yl < <(run left "-0.5,-0.4,1,0")
read -r br xr yr < <(run right "0.5,0.4,1,0")
echo "trigger at -0.5,-0.4: $bl at $xl,$yl; at 0.5,0.4: $br at $xr,$yr"
check "trigger on the picture fires" "$(( $(has "$bl" 0x2000) && $(has "$br" 0x2000) ))"
check "the shot is on the screen" "$(( ! $(offscreen "$bl" "$xl" "$yl") && ! $(offscreen "$br" "$xr" "$yr") ))"
check "the aim moves right and down with the gun" "$(( xr > xl && yr > yl ))"

read -r bo xo yo < <(run off "1.6,0,1,0")
echo "trigger off the picture: $bo at $xo,$yo"
check "trigger off the picture: a shot off the screen" "$(( $(has "$bo" 0x2000) && $(offscreen "$bo" "$xo" "$yo") ))"

read -r bp xp yp < <(run pump "0,0,2,0")
echo "pump on the picture: $bp at $xp,$yp"
check "the pump: a shot off the screen (reload)" "$(( $(has "$bp" 0x2000) && $(offscreen "$bp" "$xp" "$yp") ))"

for k in 4:a 6:c; do
    read -r bk xk yk < <(run "key-${k#*:}" "0,0,0,${k%%:*}")
    check "key ${k#*:}: the GunCon's A ($bk)" "$(( $(has "$bk" 0x0008) && $(hasnt "$bk" 0x4000) && $(hasnt "$bk" 0x2000) ))"
done
for k in 5:b 7:d; do
    read -r bk xk yk < <(run "key-${k#*:}" "0,0,0,${k%%:*}")
    check "key ${k#*:}: the GunCon's B ($bk)" "$(( $(has "$bk" 0x4000) && $(hasnt "$bk" 0x0008) && $(hasnt "$bk" 0x2000) ))"
done
read -r bm xm ym < <(run middle "0,0,4,0")
check "third mouse button: the GunCon's B ($bm)" "$(( $(has "$bm" 0x4000) && $(hasnt "$bm" 0x2000) ))"
# Player 2's gun with one pad in the console (port 2 has none): before build
# 30 a port without a pad gave the game nothing, the gun's shots included.
read -r b2 x2 y2 < <(ROM=gun_poll2 PORTS='controller2 = 5\nsinden = 2\n' run player2 "0.5,0.4,1,0")
echo "player 2, no pad there: buttons $b2 at $x2,$y2"
check "player 2's gun without a pad: the trigger fires on the screen" "$(( $(has "$b2" 0x2000) && ! $(offscreen "$b2" "$x2" "$y2") ))"

read -r bc xc yc < <(run centre "0,0,1,0")
read -r bk xk yk < <(run calibrated "0,0,1,0" "sinden_offset_x = 1000")
echo "trigger at the middle: $xc,$yc; with the title's calibration +10% right: $xk,$yk"
check "the title's calibration moves the aim right" "$(( xk > xc ))"

# The calibration page: the gun held 10% right and 5% up of the middle, the
# confirm button pressed (as the trigger would); the title's calibration must
# take that away, and the next run with it aims at the middle.
printf '200 cross\n' > "$out/calibrate.script"
FRAMES=260 ENVS="SWANSTATION_SINDEN_PAGE=aim SWANSTATION_SCRIPT=$out/calibrate.script" run calibrate "0.1,-0.05,0,0" > /dev/null
cx=$(sed -n 's/^sinden_offset_x *= *//p' "$out/root-calibrate/frontend.cfg" | tr -d '"')
cy=$(sed -n 's/^sinden_offset_y *= *//p' "$out/root-calibrate/frontend.cfg" | tr -d '"')
echo "calibrated with the gun at 0.1,-0.05: the title's calibration ${cx:-none}, ${cy:-none} (about -500, 250)"
check "calibration takes the gun's aim away" "$(( ${cx:-0} >= -540 && ${cx:-0} <= -460 && ${cy:-0} >= 210 && ${cy:-0} <= 290 ))"
read -r b1 x1 y1 < <(run after "0.1,-0.05,1,0" "sinden_offset_x = ${cx:-0}
sinden_offset_y = ${cy:-0}")
echo "after it, the gun at the same place: $x1,$y1 (the middle: $xc,$yc)"
check "after it, the shot is at the middle" "$(( x1 - xc <= 2 && xc - x1 <= 2 && y1 - yc <= 2 && yc - y1 <= 2 ))"

# The status page, with key a held and the gun at 30% right, 20% down: a picture
# for a person to look at (sinden-status.png).
printf '200 shot sinden-status\n' > "$out/status.script"
FRAMES=260 ENVS="SWANSTATION_SINDEN_PAGE=status SWANSTATION_SCRIPT=$out/status.script" run status "0.3,0.2,0,4" > /dev/null
if [[ -f $out/root-status/sinden-status.png ]]; then
    cp -- "$out/root-status/sinden-status.png" "$out/"
    echo "  the status page: $out/sinden-status.png"
else
    check "the status page's picture" 0
fi

[[ $fail == 0 ]] && echo "sinden-aim: all checks passed"
exit $fail
