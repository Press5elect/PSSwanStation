#!/usr/bin/env bash
# PSSwanStation - texpage- pictures shown (src/core/gpu_hw_texture_pages.cpp),
# on the PC with the Vulkan renderer.
#
#   ps5/tests/texpage-pictures/run.sh
#
# A test disc uploads a 4-bit page and a palette and draws a 128 x 128 sprite
# from texels 0,0 to 127,127 of the page (make-test-disc.py --texpage). A pack
# names that rectangle, its texture hash XXH3-64 of the rectangle's halfwords
# and its palette hash XXH3-64 of entries 0-15 (as the console showed packs
# make them), with a picture green on its left half and magenta on its right.
#   1 with HD Texture Packs on, the picture is shown, the right way round (it
#     is 1030 x 1030: made smaller, to 1028, and in 4 x 4 slots of the atlas);
#   2 with them off, it is not;
#   3 a name whose palette hash is not the palette's is not shown;
#   4 a name whose rectangle the sprite reads beyond (64 x 64, and 127 x 127:
#     a sprite reads its last texels, unlike a polygon its far edges) is not
#     shown;
#   3 and 4 say why in the log ("Texpage picture not shown");
#   6 a polygon drawn from coordinates 0,0 to 64,64 (on a second disc) is
#     shown the 64 x 64 rectangle's picture: it does not read its far edges;
#   7 a name whose rectangle (64 x 65) is one row larger than what such a
#     polygon reads: shown, and (on a third disc, the same texels uploaded
#     again lower in the page, with other texels below them) a polygon
#     reading those is shown it too, by the texels the name matched;
#   8 a polygon within a named rectangle whose texels no name gives says so,
#     with its palette ("Texpage texture not in the pack"), also with a
#     palette no name there has (not for a shape under a quarter of the
#     rectangle: the 64 x 64 polygon in a 256 x 256 one, said for the sprite);
#   9 a name of palette entries 4-9 is shown when its palette hash is of
#     those entries, or (as older packs made it) of entries 0-5;
#  10 by palette: two names of the polygon's palette and rectangle size, the
#     same picture file, neither of its texels: shown, also when they name
#     another rectangle of that size; one such name, or two with different
#     pictures: not.
#  11 at 3x a picture has more detail than the texels it replaces, the same
#     with every texture filter; drawn at 1x it is averaged, not picked from;
#  12 a resolution scale changed while the game runs is drawn at;
#  13 with Downsampling "Adaptive" the game runs on (it ended there: two of
#     its shaders read a texture the renderer does not give them).
#  14 texupload- names (the hash of a whole upload, the rectangle within it):
#     shown, also when the upload came before anything textured was drawn,
#     when another part of it was written over since, when it lies elsewhere
#     than at a page's corner, and when the setting is turned on after it;
#     also in another run that resumes the game's state (where the upload
#     lay is kept in the pack's folder, texupload-places.txt);
#     not shown when the hash is not the upload's, when its rectangle was
#     written over, or when the shape reads beyond it.
#  15 names with STP4 (textures drawn semi-transparent), of both kinds: the
#     picture's pixels of full alpha are opaque, others are blended, 0,0,0,0
#     is nothing; for a shape that is not semi-transparent nothing is
#     blended; beside a P4 name of the same texels, each shape has its own;
#     a name of a kind that is not read is said in the log.
#   5 a picture that cannot be read is not shown, and the game goes on.
# Needs the PC build (build-host), python3 with Pillow, pycdlib and a C compiler.
#
# SPDX-FileCopyrightText: 2026 Press5elect
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
ps5=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
src=$(cd -- "$ps5/.." && pwd)
build="$src/build-host"
cmake --build "$build" --target swanstation >/dev/null
work=${KEEP:-$(mktemp -d)}
mkdir -p "$work"
trap '[[ -n ${KEEP:-} ]] || rm -rf -- "${work:?}"' EXIT
fail=0
check() { if [[ $2 == 1 ]]; then echo "  ok    $1"; else echo "  FAIL  $1"; fail=1; fi; }

cat > "$work/hash.c" <<'C'
#define XXH_INLINE_ALL
#include "xxhash.h"
#include <stdio.h>
int main(int argc, char **argv)
{
	FILE *f = fopen(argv[1], "rb");
	static unsigned char data[1 << 20];
	size_t n = fread(data, 1, sizeof(data), f);
	fclose(f);
	printf("%016llX\n", (unsigned long long)XXH3_64bits(data, n));
	return 0;
}
C
cc -O1 -I "$src/dep/xxhash/include" -I "$src/dep/xxhash/src" "$work/hash.c" -o "$work/hash"

serial=SLES-01208
games="$work/games"
mkdir -p "$games"
python3 "$ps5/tools/make-test-disc.py" "$games/Page Test (Europe).cue" --serial $serial --texpage "$work" >/dev/null
mkdir -p "$work/polygon" "$work/copy"
python3 "$ps5/tools/make-test-disc.py" "$work/copy/Page Test (Europe).cue" --serial $serial --texpage "$work/copy" \
    --texpage-copy >/dev/null
python3 "$ps5/tools/make-test-disc.py" "$work/polygon/Page Test (Europe).cue" --serial $serial --texpage "$work/polygon" \
    --texpage-polygon >/dev/null
mkdir -p "$work/early"
python3 "$ps5/tools/make-test-disc.py" "$work/early/Page Test (Europe).cue" --serial $serial --texpage "$work/early" \
    --texpage-early >/dev/null
mkdir -p "$work/semi"
python3 "$ps5/tools/make-test-disc.py" "$work/semi/Page Test (Europe).cue" --serial $serial --texpage "$work/semi" \
    --texpage-semi >/dev/null
# The sprite's rectangle: 128 x 128 texels at 0,0 of the 4-bit page, 32 halfwords a row.
python3 - "$work" <<'PY'
import sys
w = sys.argv[1]
page = open(f"{w}/page.bin", "rb").read()
open(f"{w}/rect.bin", "wb").write(b"".join(page[row * 128:row * 128 + 64] for row in range(128)))
# 127 x 127: 127 * 4 / 16 rounded down = 31 halfwords a row, 127 rows
open(f"{w}/rect127.bin", "wb").write(b"".join(page[row * 128:row * 128 + 62] for row in range(127)))
clut = open(f"{w}/clut.bin", "rb").read()
open(f"{w}/clut4-9.bin", "wb").write(clut[8:20])   # entries 4-9
open(f"{w}/clut0-5.bin", "wb").write(clut[0:12])   # as many from entry 0 (older packs)
open(f"{w}/rect65.bin", "wb").write(b"".join(page[row * 128:row * 128 + 32] for row in range(65)))
open(f"{w}/rect64.bin", "wb").write(b"".join(page[row * 128:row * 128 + 32] for row in range(64)))
PY
rect=$("$work/hash" "$work/rect.bin")
rect64=$("$work/hash" "$work/rect64.bin")
rect127=$("$work/hash" "$work/rect127.bin")
rect65=$("$work/hash" "$work/rect65.bin")
clut49=$("$work/hash" "$work/clut4-9.bin")
clut05=$("$work/hash" "$work/clut0-5.bin")
clut=$("$work/hash" "$work/clut.bin")
page=$("$work/hash" "$work/page.bin")
python3 - "$work/picture.png" <<'PY'
import sys
from PIL import Image
img = Image.new("RGBA", (1030, 1030), (255, 0, 255, 255))
img.paste((0, 255, 0, 255), (0, 0, 515, 1030))
img.save(sys.argv[1])
# another picture: magenta left, green right
img = Image.new("RGBA", (1030, 1030), (0, 255, 0, 255))
img.paste((255, 0, 255, 255), (0, 0, 515, 1030))
img.save(sys.argv[1].replace("picture.png", "other.png"))
PY

# run NAME ENABLE [FILE...]: the game with these pack files; the screen in NAME.png
# (the disc in $disc_dir)
# ($extra: more lines of options.cfg, $steps: of the script)
disc_dir=$games extra= steps= frontend= game_file="Page Test (Europe).cue"
run()
{
    local name=$1 enable=$2 root="$work/root-$1"
    shift 2
    rm -rf "$root"
    mkdir -p "$root/data" "$root/textures/$serial"
    # (FILE=SOURCE: that file from $work/SOURCE instead of picture.png)
    for f in "$@"; do
        if [[ $f == *=* ]]; then cp -- "$work/${f#*=}" "$root/textures/$serial/${f%%=*}"
        else cp -- "$work/picture.png" "$root/textures/$serial/$f"; fi
    done
    printf 'splash = 0\nseen_build = 1000000\nupdate_check = 0\ncovers = 0\n' > "$root/frontend.cfg"
    printf '%s' "$frontend" >> "$root/frontend.cfg"
    printf 'swanstation_GPU_Renderer = "Vulkan"\nswanstation_TextureReplacements_EnableTextureBlocks = "%s"\n' \
        "$enable" > "$root/data/options.cfg"
    printf '%s' "$extra" >> "$root/data/options.cfg"
    printf '%s900 shot %s\n' "$steps" "$name" > "$root/script.txt"
    SWANSTATION_FRAME_CLOCK=1 SWANSTATION_ROOT="$root" SWANSTATION_SCRIPT="$root/script.txt" \
        SWANSTATION_FRAMES=920 SWANSTATION_SIZE=1280x720 SWANSTATION_GAME="$disc_dir/$game_file" \
        timeout 300 "$build/swanstation" > "$root/run.log" 2>&1 || true
    [[ -f $root/$name.png ]] || { echo "texpage-pictures: $name took no picture"; tail -20 "$root/psswanstation-boot.log"; exit 1; }
}
# lower NAME: "green magenta" pixel counts where the third disc draws its copy (rows 120-184 of 240)
lower()
{
    python3 -I - "$work/root-$1/$1.png" <<'PY'
import sys
from PIL import Image
img = Image.open(sys.argv[1]).convert("RGB")
# (rows 125-187 of 240: below the first polygon, which ends at 96; the sprite there keeps its own texels)
g = m = 0
for y in range(int(img.height * 125 / 240), int(img.height * 187 / 240), 2):
    for x in range(0, img.width, 2):
        r, gg, b = img.getpixel((x, y))
        if gg > 200 and r < 60 and b < 60:
            g += 1
        elif r > 200 and b > 200 and gg < 60:
            m += 1
print(g, m)
PY
}
# colours NAME: "green magenta" pixel counts, and whether the green ones are left of the magenta ones
colours()
{
    python3 -I - "$work/root-$1/$1.png" <<'PY'
import sys
from PIL import Image
img = Image.open(sys.argv[1]).convert("RGB")
g = m = 0
gx = mx = 0
for y in range(0, img.height, 2):
    for x in range(0, img.width, 2):
        r, gg, b = img.getpixel((x, y))
        if gg > 200 and r < 60 and b < 60:
            g += 1; gx += x
        elif r > 200 and b > 200 and gg < 60:
            m += 1; mx += x
left = g > 0 and m > 0 and gx / g < mx / m
print(g, m, 1 if left else 0)
PY
}
shown() { grep -q "Texpage picture shown: texpage-P4-$1" "$work/root-$2/psswanstation-boot.log" && echo 1 || echo 0; }

good="texpage-P4-$rect-$clut-64x256-0-0-128x128-P0-15.png"
run on true "$good"
read -r g m left < <(colours on)
echo "  with the picture: $g green, $m magenta (a pixel in four)"
check "on: the picture is shown (log)" "$(shown "$rect-$clut" on)"
check "on: its colours on the screen" "$([[ $g -gt 2000 && $m -gt 2000 ]] && echo 1 || echo 0)"
check "on: green on the left, magenta on the right" "$left"
check "on: counted when the game stopped" "$(grep -q "Texpage pictures shown: 1 different" "$work/root-on/psswanstation-boot.log" && echo 1 || echo 0)"

run off false "$good"
read -r g m _ < <(colours off)
check "off: not shown" "$([[ $g -lt 50 && $m -lt 50 ]] && echo 1 || echo 0)"
check "off: nothing in the log" "$(shown "$rect" off | sed 's/1/0/;t;s/0/1/')"

run palette true "texpage-P4-$rect-0123456789ABCDEF-64x256-0-0-128x128-P0-15.png"
read -r g m _ < <(colours palette)
check "another palette: not shown" "$([[ $g -lt 50 && $m -lt 50 ]] && echo 1 || echo 0)"
check "another palette: said why" "$(grep -q "Texpage picture not shown: texpage-P4-$rect-0123456789ABCDEF-.*: the palette at 0,480 is another (its hash $clut)" "$work/root-palette/psswanstation-boot.log" && echo 1 || echo 0)"

run small true "texpage-P4-$rect64-$clut-64x256-0-0-64x64-P0-15.png"
read -r g m _ < <(colours small)
check "a rectangle the sprite reads beyond: not shown" "$([[ $g -lt 50 && $m -lt 50 ]] && echo 1 || echo 0)"
check "a rectangle the sprite reads beyond: said why" "$(grep -q "Texpage picture not shown: texpage-P4-$rect64-$clut-.*: the shape reads texels 0-127 x 0-127, beyond the rectangle" "$work/root-small/psswanstation-boot.log" && echo 1 || echo 0)"

run edge true "texpage-P4-$rect127-$clut-64x256-0-0-127x127-P0-15.png"
read -r g m _ < <(colours edge)
check "a sprite's last texels past the rectangle: not shown" "$([[ $g -lt 50 && $m -lt 50 ]] && echo 1 || echo 0)"
check "a sprite's last texels past the rectangle: said why" "$(grep -q "Texpage picture not shown: texpage-P4-$rect127-.*beyond the rectangle" "$work/root-edge/psswanstation-boot.log" && echo 1 || echo 0)"

disc_dir="$work/polygon"
run polygon true "texpage-P4-$rect64-$clut-64x256-0-0-64x64-P0-15.png"
disc_dir=$games
read -r g m _ < <(colours polygon)
check "a polygon to its rectangle's far edges: shown (log)" "$(shown "$rect64-$clut" polygon)"
check "a polygon to its rectangle's far edges: on the screen" "$([[ $g -gt 500 && $m -gt 500 ]] && echo 1 || echo 0)"
check "a polygon to its rectangle's far edges: the sprite beyond it said why" "$(grep -q "Texpage picture not shown: texpage-P4-$rect64-$clut-.*: the shape reads texels 0-127 x 0-127, beyond the rectangle" "$work/root-polygon/psswanstation-boot.log" && echo 1 || echo 0)"

disc_dir="$work/copy"
run copy true "texpage-P4-$rect65-$clut-64x256-0-0-64x65-P0-15.png"
disc_dir=$games
read -r g m < <(lower copy)
echo "  the copy: $g green, $m magenta"
check "a rectangle a row larger than the polygon reads: shown (log)" "$(shown "$rect65-$clut" copy)"
check "the same texels elsewhere, other texels around: shown (log)" "$(grep -q "Texpage picture shown by the texels it matched before: texpage-P4-$rect65-$clut-.*, at 0,128 of page 640,0" "$work/root-copy/psswanstation-boot.log" && echo 1 || echo 0)"
check "the same texels elsewhere, other texels around: on the screen" "$([[ $g -gt 300 && $m -gt 300 ]] && echo 1 || echo 0)"

# 14: texupload- names. The page is one upload of 64 x 256 halfwords; the third disc's copy one of
# 16 x 64 at 0,128 of it, over what the first upload had there.
uploaded() { grep -q "Texpage picture shown: texupload-P4-$1" "$work/root-$2/psswanstation-boot.log" && echo 1 || echo 0; }
up="texupload-P4-$page-$clut-64x256-0-0-128x128-P0-15.png"
run upload true "$up"
read -r g m left < <(colours upload)
check "an upload's rectangle: shown ($g green, $m magenta)" $((g > 2000 && m > 2000 && left == 1 && $(uploaded "$page-$clut" upload)))
check "an upload's rectangle: the name counted" "$(grep -q "1 texupload- names in the pack" "$work/root-upload/psswanstation-boot.log" && echo 1 || echo 0)"
disc_dir="$work/early"
run uploadearly true "$up"
disc_dir=$games
read -r g m left < <(colours uploadearly)
check "uploaded before anything textured was drawn: shown" $((g > 2000 && m > 2000 && left == 1))
steps=$'300 option swanstation_TextureReplacements_EnableTextureBlocks true\n' run uploadlate false "$up"
read -r g m left < <(colours uploadlate)
check "the setting turned on after the upload: shown" $((g > 2000 && m > 2000 && left == 1))
run uploadoff false "$up"
read -r g m _ < <(colours uploadoff)
check "off: an upload's rectangle not shown" $((g < 50 && m < 50))
run uploadother true "texupload-P4-$rect-$clut-64x256-0-0-128x128-P0-15.png"
read -r g m _ < <(colours uploadother)
check "the hash of the rectangle, not of the upload: not shown" $((g < 50 && m < 50))
run uploadbeyond true "texupload-P4-$page-$clut-64x256-0-0-64x64-P0-15.png"
read -r g m _ < <(colours uploadbeyond)
check "a shape reading beyond an upload's rectangle: not shown, said why" $((g < 50 && m < 50 && $(grep -c "Texpage picture not shown: texupload-P4-$page-$clut-.*beyond the rectangle" "$work/root-uploadbeyond/psswanstation-boot.log") == 1))
disc_dir="$work/copy"
run uploadpart true "$up"
read -r g m _ < <(colours uploadpart)
# (green and magenta lie anyhow here: the polygons show the picture's left half as well)
check "another part of the upload written over since: shown ($g green, $m magenta)" $((g > 2000 && m > 2000))
# resumed NAME: the game left and resumed in another run, whose uploads came before it
resumed()
{
    local root="$work/root-$1"
    rm -f "$root/$1.png"
    printf '100 shot %s\n' "$1" > "$root/script.txt"
    SWANSTATION_RESUME=1 SWANSTATION_FRAME_CLOCK=1 SWANSTATION_ROOT="$root" SWANSTATION_SCRIPT="$root/script.txt" \
        SWANSTATION_FRAMES=120 SWANSTATION_SIZE=1280x720 SWANSTATION_GAME="$disc_dir/$game_file" \
        timeout 300 "$build/swanstation" > "$root/run.log" 2>&1 || true
    grep -q "state: slot .* loaded" "$root/psswanstation-boot.log" || echo "  (no state was loaded)"
}
frontend=$'auto_save = 1\n' run uploadstate true "$up"
places="$work/root-uploadstate/textures/$serial/texupload-places.txt"
check "where the upload lay is kept with the pack" "$(grep -q "^P4 $page 64x256 at 640,0: 0,0 128x128 [0-9A-F]*$" "$places" && echo 1 || echo 0)"
resumed uploadstate
read -r g m _ < <(colours uploadstate)
check "resumed in another run, the upload partly written over: shown" $((g > 2000 && m > 2000))
# a file of nonsense, and places outside video memory: nothing shown for them, and the game goes on
printf 'P4 %s 64x256 at 4294967295,4294967295: 0,0 128x128 0\nP4 %s 64x256 at 640,0: 0,0 128x128 0123456789ABCDEF\n\nx\nP4' \
    "$page" "$page" > "$places"
resumed uploadstate
read -r g m _ < <(colours uploadstate)
check "a damaged list of places: not shown, the game runs on" $((g < 50 && m < 50))
run uploadcopy true "texupload-P4-$rect64-$clut-16x64-0-0-64x64-P0-15.png"
read -r g m < <(lower uploadcopy)
check "an upload within a page: shown where it lies ($g green, $m magenta)" $((g > 300 && m > 300 && $(uploaded "$rect64-$clut" uploadcopy)))
run uploadover true "texupload-P4-$page-$clut-64x256-0-128-64x64-P0-15.png"
read -r g m < <(lower uploadover)
check "an upload's rectangle written over since: not shown" $((g < 50 && m < 50))
disc_dir=$games

# 15: STP names. The picture is green: opaque in its left half, alpha 110 in the next quarter, nothing in the last.
python3 -I - "$work/stp.png" <<'PY'
import sys
from PIL import Image
img = Image.new("RGBA", (512, 512), (0, 0, 0, 0))
img.paste((0, 255, 0, 255), (0, 0, 256, 512))
img.paste((0, 255, 0, 110), (256, 0, 384, 512))
img.save(sys.argv[1])
PY
# parts NAME: what the sprite's three parts and the ground beside it look like: g green, h half green and half ground,
# b the ground, x something else
parts()
{
    python3 -I - "$work/root-$1/$1.png" <<'PY'
import sys
from PIL import Image
img = Image.open(sys.argv[1]).convert("RGB")
w, h = img.size
# (the picture is 4:3 in the middle; the sprite is 32-160 of 320 across, 32-160 of 240 down)
def at(x, y):
    return img.getpixel((int(w / 2 + (x - 160) / 320 * h * 4 / 3), int(y * h / 240)))
def near(a, b):
    return max(abs(p - q) for p, q in zip(a, b)) <= 14
ground = at(16, 100)
green = (0, 255, 0)
half = tuple((p + q) // 2 for p, q in zip(ground, green))
out = ""
for x in (64, 112, 144):
    kinds = {"b" if near(c, ground) else "g" if near(c, green) else "h" if near(c, half) else "x"
             for c in (at(x + dx, y) for dx in (-8, 0, 8) for y in (50, 90, 140))}
    out += kinds.pop() if len(kinds) == 1 else "x"
print(out)
PY
}
stp="texpage-STP4-$rect-$clut-64x256-0-0-128x128-P0-15.png"
upstp="texupload-STP4-$page-$clut-64x256-0-0-128x128-P0-15.png"
disc_dir="$work/semi"
run stp true "$stp=stp.png"
check "STP4: opaque, half and nothing ($(parts stp))" "$([[ $(parts stp) == ghb ]] && echo 1 || echo 0)"
run stpboth true "$stp=stp.png" "$good"
check "STP4 beside P4, a semi-transparent shape: the STP4 picture ($(parts stpboth))" "$([[ $(parts stpboth) == ghb ]] && echo 1 || echo 0)"
run stpupload true "$upstp=stp.png"
check "STP4 of an upload ($(parts stpupload))" "$([[ $(parts stpupload) == ghb ]] && echo 1 || echo 0)"
extra=$'swanstation_GPU_ResolutionScale = "3"\nswanstation_GPU_TextureFilter = "xBR"\n' run stpxbr true "$stp=stp.png"
check "STP4 at 3x with a texture filter ($(parts stpxbr))" "$([[ $(parts stpxbr) == ghb ]] && echo 1 || echo 0)"
disc_dir=$games
run stpopaque true "$stp=stp.png" "texpage-C16-$rect-64x256-0-0-64x64.png"
check "STP4, a shape that is not semi-transparent: nothing blended ($(parts stpopaque))" "$([[ $(parts stpopaque) == ggb ]] && echo 1 || echo 0)"
check "a kind of name that is not read: said" "$(grep -q "1 pictures in the pack have names of a kind that is not read, the first 'texpage-C16-" "$work/root-stpopaque/psswanstation-boot.log" && echo 1 || echo 0)"
run stpother true "$stp=stp.png" "$good"
read -r g m left < <(colours stpother)
check "STP4 beside P4, a shape that is not semi-transparent: the P4 picture" $((g > 2000 && m > 2000 && left == 1))

disc_dir="$work/polygon"
run unknown true "texpage-P4-0123456789ABCDEF-$clut-64x256-0-0-64x65-P0-15.png"
disc_dir=$games
check "texels no name gives, the palette one does: said" "$(grep -q "Texpage texture not in the pack: P4 0,0 64x65 of page 640,0, its hash $rect65; the shape reads 0-63 x 0-63; palette at 0,480, entries 0-15 hash $clut (1 of the pack's 1 names there have its palette)" "$work/root-unknown/psswanstation-boot.log" && echo 1 || echo 0)"

run range true "texpage-P4-$rect-$clut49-64x256-0-0-128x128-P4-9.png"
check "palette entries 4-9: shown (log)" "$(shown "$rect-$clut49" range)"
run older true "texpage-P4-$rect-$clut05-64x256-0-0-128x128-P4-9.png"
read -r g m _ < <(colours older)
check "palette entries 4-9 hashed from entry 0 (older packs): shown" "$([[ $(shown "$rect-$clut05" older) == 1 && $g -gt 2000 && $m -gt 2000 ]] && echo 1 || echo 0)"

disc_dir="$work/polygon"
run unknown2 true "texpage-P4-0123456789ABCDEF-0123456789ABCDEF-64x256-0-0-64x65-P0-15.png"
disc_dir=$games
check "texels and palette no name gives: said" "$(grep -q "Texpage texture not in the pack: P4 0,0 64x65 of page 640,0, its hash $rect65; the shape reads 0-63 x 0-63; palette at 0,480, entries 0-15 hash $clut (0 of the pack's 1 names there have its palette)" "$work/root-unknown2/psswanstation-boot.log" && echo 1 || echo 0)"

disc_dir="$work/polygon"
run large true "texpage-P4-0123456789ABCDEF-$clut-64x256-0-0-256x256-P0-15.png"
disc_dir=$games
check "a shape much smaller than a large rectangle: nothing said" "$(! grep -q "Texpage texture not in the pack: P4 0,0 256x256 of page 640,0, .*the shape reads 0-63 x 0-63" "$work/root-large/psswanstation-boot.log" && grep -q "Texpage texture not in the pack: P4 0,0 256x256 of page 640,0, .*the shape reads 0-127 x 0-127" "$work/root-large/psswanstation-boot.log" && echo 1 || echo 0)"

disc_dir="$work/polygon"
run bypal true "texpage-P4-0123456789ABCDEF-$clut-64x256-0-0-64x65-P0-15.png" \
    "texpage-P4-FEDCBA9876543210-$clut-64x256-0-0-64x65-P0-15.png"
read -r g m left < <(colours bypal)
check "by palette, two names one picture: shown" "$([[ $g -gt 500 && $m -gt 500 && $left == 1 ]] && grep -q "Texpage picture shown by its palette (2 of the pack's 2 names of it agree; the texels no name's): texpage-P4-.*-$clut-...-0-0-64x65, at 0,0 of page 640,0" "$work/root-bypal/psswanstation-boot.log" && echo 1 || echo 0)"
run bypalelse true "texpage-P4-0123456789ABCDEF-$clut-64x256-0-128-64x65-P0-15.png" \
    "texpage-P4-FEDCBA9876543210-$clut-64x256-0-128-64x65-P0-15.png" \
    "texpage-P4-0011223344556677-0123456789ABCDEF-64x256-0-0-64x65-P0-15.png=other.png"
read -r g m left < <(colours bypalelse)
check "by palette, the palette named in another rectangle of the size: shown" "$([[ $g -gt 500 && $m -gt 500 && $left == 1 ]] && grep -q "Texpage picture shown by its palette (2 of the pack's 2 names of it agree; the texels no name's): texpage-P4-.*-$clut-...-0-128-64x65, at 0,0 of page 640,0" "$work/root-bypalelse/psswanstation-boot.log" && echo 1 || echo 0)"
run bypal1 true "texpage-P4-0123456789ABCDEF-$clut-64x256-0-0-64x65-P0-15.png"
read -r g m _ < <(colours bypal1)
check "by palette, one name: not shown" "$([[ $g -lt 50 && $m -lt 50 ]] && ! grep -q "shown by its palette" "$work/root-bypal1/psswanstation-boot.log" && echo 1 || echo 0)"
run bypal2 true "texpage-P4-0123456789ABCDEF-$clut-64x256-0-0-64x65-P0-15.png" \
    "texpage-P4-FEDCBA9876543210-$clut-64x256-0-0-64x65-P0-15.png=other.png"
read -r g m _ < <(colours bypal2)
check "by palette, two names two pictures: not shown" "$([[ $g -lt 50 && $m -lt 50 ]] && ! grep -q "shown by its palette" "$work/root-bypal2/psswanstation-boot.log" && echo 1 || echo 0)"
disc_dir=$games

run broken true "$good"
printf 'not a picture' > "$work/root-broken/textures/$serial/$good"
run_broken_root="$work/root-broken"
# (run copies the picture again; write the broken one and run the game by hand)
SWANSTATION_FRAME_CLOCK=1 SWANSTATION_ROOT="$run_broken_root" SWANSTATION_SCRIPT="$run_broken_root/script.txt" \
    SWANSTATION_FRAMES=920 SWANSTATION_SIZE=1280x720 SWANSTATION_GAME="$games/Page Test (Europe).cue" \
    timeout 300 "$build/swanstation" > "$run_broken_root/run.log" 2>&1 || true
read -r g m _ < <(colours broken)
check "a broken picture: not shown" "$([[ $g -lt 50 && $m -lt 50 ]] && echo 1 || echo 0)"
check "a broken picture: said, and the game ran on" "$(grep -q "Failed to load '.*$good'" "$run_broken_root/psswanstation-boot.log" && grep -q "game: stopped\|quit" "$run_broken_root/psswanstation-boot.log" && echo 1 || echo 0)"

# 11, 12: stripes of 5 pixels in a picture of 1024, 8 to a texel: not in
# step with the texels, so that reading one point of each shows.
python3 - "$work/stripes.png" <<'PY'
import sys
from PIL import Image
img = Image.new("RGBA", (1024, 1024), (240, 240, 240, 255))
for x in range(0, 1024, 10):
    img.paste((16, 16, 16, 255), (x, 0, x + 5, 1024))
img.save(sys.argv[1])
PY
# stripes NAME: how much neighbouring pixels differ in the sprite's middle, on average
stripes()
{
    python3 -I - "$work/root-$1/$1.png" <<'PY'
import sys
from PIL import Image
img = Image.open(sys.argv[1]).convert("L")
w, h = img.size
y, x0, x1 = h * 80 // 240, w * 12 // 32, w * 15 // 32
row = [img.getpixel((x, y)) for x in range(x0, x1)]
print(sum(abs(a - b) for a, b in zip(row, row[1:])) // (len(row) - 1))
PY
}
# same NAME NAME: whether the sprite's middle is the same in both
same()
{
    python3 -I - "$work/root-$1/$1.png" "$work/root-$2/$2.png" <<'PY'
import sys
from PIL import Image, ImageChops
a, b = (Image.open(f).convert("RGB") for f in sys.argv[1:3])
w, h = a.size
box = (w * 9 // 32, h * 60 // 240, w * 15 // 32, h * 120 // 240)
print(1 if max(m for _, m in ImageChops.difference(a.crop(box), b.crop(box)).getextrema()) <= 2 else 0)
PY
}
x3='swanstation_GPU_ResolutionScale = "3"'$'\n'
extra=$x3 run x3 true "$good=stripes.png"
for filter in Bilinear JINC2 xBR; do
    extra=$x3'swanstation_GPU_TextureFilter = "'$filter'"'$'\n' run "x3$filter" true "$good=stripes.png"
    check "the picture is the same with $filter as with Nearest" "$(same x3 "x3$filter")"
done
steps=$'300 option swanstation_GPU_ResolutionScale 3\n' run switch true "$good=stripes.png"
check "a scale changed while the game runs is drawn at" "$(same x3 switch)"
extra=$x3'swanstation_GPU_DownsampleMode = "Adaptive"'$'\n' run adaptive true "$good"
read -r g m left < <(colours adaptive)
check "Adaptive downsampling: the picture is there ($g green, $m magenta)" $((g > 1000 && m > 1000 && left == 1))
run x1 true "$good=stripes.png"
v1=$(stripes x1) v3=$(stripes x3)
check "at 3x the picture has its detail ($v3)" $((v3 > 20))
check "at 1x it is averaged ($v1)" $((v1 < 18))

# Preloaded, and a set of discs whose second has no pack of its own.
extra='swanstation_TextureReplacements_PreloadTextures = "true"'$'\n' run preload true "$good"
read -r g m left < <(colours preload)
check "preloaded: the picture is the same ($g green, $m magenta)" $((g > 2000 && m > 2000 && left == 1))
check "preloaded: said in the log" "$(grep -q "Preloaded 1 of 1 pictures" "$work/root-preload/run.log" "$work/root-preload/psswanstation-boot.log" && echo 1 || echo 0)"
set_dir="$work/set"
mkdir -p "$set_dir"
python3 "$ps5/tools/make-test-disc.py" "$set_dir/one.cue" --serial "$serial" --colour 205030 > /dev/null
python3 "$ps5/tools/make-test-disc.py" "$set_dir/two.cue" --serial SLES-09999 --colour 205030 --texpage "$set_dir" > /dev/null
printf 'one.cue\ntwo.cue\n' > "$set_dir/Page Test (Europe).cue.m3u"
game_file="Page Test (Europe).cue.m3u" disc_dir=$set_dir
export SWANSTATION_DISC=2
run second true "$good"
unset SWANSTATION_DISC
read -r g m left < <(colours second)
check "disc 2 of a set has disc 1's pack ($g green, $m magenta)" $((g > 2000 && m > 2000 && left == 1))

[[ $fail == 0 ]] && echo "texpage-pictures: passed"
exit $fail
