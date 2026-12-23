#!/usr/bin/env bash
# PSSwanStation - the texpage hash finder (src/core/gpu_hw_texpage_finder.cpp),
# on the PC with the Vulkan renderer.
#
#   ps5/tests/texpage-finder/run.sh
#
# A test disc uploads a 4-bit page and a palette and draws from them
# (make-test-disc.py --texpage). A pack of texpage- names is made whose hashes
# are of that page and palette, made in known ways, here with the repository's
# own xxHash. The finder must:
#   1 read the names (and only the well-formed ones; a mistyped one is passed over);
#   2 find the whole page's hash made with XXH64, from the upload and from the page;
#   3 find a palette hash made with XXH3-64 over entries 0-15;
#   4 find a named rectangle's hash made with the low half of XXH3-128;
#   5 find a palette hash made with XXH64 over a named range (4-9);
#   6 not report the decoy name's made-up hashes;
#   7 run only while "Write Out Texture Blocks" is on as well (since
#     texpage- pictures are shown, it is a diagnosis).
# This checks the finder's machinery only; what it says about a real pack is
# for the console. (The pictures themselves: ps5/tests/texpage-pictures.) Needs the PC build (build-host), python3, pycdlib and a C compiler.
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

# The hashes, with the xxHash the emulator is built with.
cat > "$work/hash.c" <<'C'
#define XXH_INLINE_ALL
#include "xxhash.h"
#include <stdio.h>
#include <stdlib.h>
int main(int argc, char **argv)
{
	FILE *f = fopen(argv[1], "rb");
	static unsigned char data[1 << 20];
	size_t n = fread(data, 1, sizeof(data), f);
	fclose(f);
	XXH128_hash_t wide = XXH3_128bits(data, n);
	printf("%016llX %016llX %016llX %016llX\n", (unsigned long long)XXH3_64bits(data, n),
	       (unsigned long long)XXH64(data, n, 0), (unsigned long long)wide.low64, (unsigned long long)wide.high64);
	return 0;
}
C
cc -O1 -I "$src/dep/xxhash/include" -I "$src/dep/xxhash/src" "$work/hash.c" -o "$work/hash"

root="$work/run"
serial=SLES-01208
mkdir -p "$root/games" "$root/data" "$root/textures/$serial/replacements/more"
python3 "$ps5/tools/make-test-disc.py" "$root/games/Page Test (Europe).cue" --serial $serial --texpage "$work" >/dev/null
printf 'splash = 0\nseen_build = 1000000\nupdate_check = 0\ncovers = 0\n' > "$root/frontend.cfg"
# The finder reads the pack while HD Texture Packs is on (off at first on the
# PS5) and texture blocks are written out.
printf 'swanstation_GPU_Renderer = "Vulkan"\nswanstation_TextureReplacements_EnableTextureBlocks = "true"\nswanstation_TextureReplacements_DumpTextureBlocks = "true"\n' \
    > "$root/data/options.cfg"

# The parts hashed: the page (64 x 256 halfwords), its palette, the palette's
# entries 4-9, and the rectangle 128 x 128 texels at 0,0 (32 halfwords a row).
python3 - "$work" <<'PY'
import sys
w = sys.argv[1]
page = open(f"{w}/page.bin", "rb").read()
clut = open(f"{w}/clut.bin", "rb").read()
open(f"{w}/range.bin", "wb").write(clut[4 * 2:10 * 2])
open(f"{w}/rect.bin", "wb").write(b"".join(page[row * 128:row * 128 + 64] for row in range(128)))
# 32 x 32 texels at X 64 texels (16 halfwords), Y 32: a rectangle off the left edge.
open(f"{w}/rect2.bin", "wb").write(b"".join(page[row * 128 + 32:row * 128 + 48] for row in range(32, 64)))
PY
read -r _ page64 _ _ < <("$work/hash" "$work/page.bin")
read -r clut3 _ _ _ < <("$work/hash" "$work/clut.bin")
read -r _ _ rectlo _ < <("$work/hash" "$work/rect.bin")
read -r _ range64 _ _ < <("$work/hash" "$work/range.bin")
read -r rect2 _ _ _ < <("$work/hash" "$work/rect2.bin")
pack="$root/textures/$serial/replacements"
picture() { printf '\x89PNG\r\n\x1a\n' > "$1"; }
picture "$pack/texpage-P4-$page64-$clut3-64x256-0-0-128x128-P0-15.png"
picture "$pack/more/texpage-P4-$rectlo-$range64-64x256-0-0-128x128-P4-9.png"
picture "$pack/more/texpage-P4-$rect2-$clut3-64x256-64-32-32x32-P0-15.png"
picture "$pack/texpage-P4-0123456789ABCDEF-FEDCBA9876543210-64x256-16-16-32x32-P0-15.png"
picture "$pack/texpage-P4-XYZ-mistyped.png"

SWANSTATION_FRAME_CLOCK=1 SWANSTATION_ROOT="$root" SWANSTATION_FRAMES=1500 \
    SWANSTATION_GAME="$root/games/Page Test (Europe).cue" "$build/swanstation" > "$root/run.log" 2>&1 || true
log="$root/psswanstation-boot.log"
grep -h "Texpage hash finder\|Texture blocks on" "$log" | sed 's/^\[ *[0-9.]*\] *//' || true
has() { grep -q -- "$1" "$log" && echo 1 || echo 0; }
check "the four good names read, the mistyped one passed over" "$(has "Texpage hash finder on: 4 names (4 of 4 bits")"
check "the page by XXH64, from its upload" "$(has "texture (4 bits) hash $page64 is in the pack: XXH64 of upload 64x256 at 640,0")"
check "the page by XXH64, from the page drawn from" "$(has "texture (4 bits) hash $page64 is in the pack: XXH64 of page 64x256 (W as halfwords) at 640,0")"
check "the palette by XXH3-64 of entries 0-15" "$(has "palette (4 bits) hash $clut3 is in the pack: XXH3-64 of palette entries 0-15 at 0,480")"
check "the rectangle by XXH3-128's low half" "$(has "texture hash $rectlo is in the pack: XXH3-128 low of the rectangle 128x128 at 0,0 of the 4-bit page at 640,0")"
check "a rectangle at X 64 by XXH3-64, X as texels" "$(has "texture hash $rect2 is in the pack: XXH3-64 of the rectangle 32x32 at 64,32 (X as texels) of the 4-bit page at 640,0")"
check "... and not as halfwords" "$( ! grep -q "texture hash $rect2 .*(X as halfwords)" "$log" && echo 1 || echo 0)"
check "the palette range 4-9 by XXH64" "$(has "palette (4 bits) hash $range64 is in the pack: XXH64 of palette entries 4-9 at 0,480")"
check "the decoy's hashes not reported" "$( ! grep -v "Texpage hash finder: name [0-9]*:" "$log" | grep -q "0123456789ABCDEF\|FEDCBA9876543210" && echo 1 || echo 0)"
check "a summary counted them" "$(has "Texpage hash finder: so far 3 of 4 texture hashes and 2 of 3 palette hashes found")"
check "the names listed" "$(has "Texpage hash finder: name 1: P4 ")"
check "a summary when the game stopped" "$(has "Texpage hash finder, at the end: .* pages matched nothing; ")"
check "the pack's folder and the settings named" "$(has "texture blocks for '$serial' in '.*/textures/$serial' (texture blocks on")"

# With Write Out Texture Blocks on as well: the pages and palettes looked at,
# written raw and listed; the page as uploaded, byte for byte.
printf 'swanstation_GPU_Renderer = "Vulkan"\nswanstation_TextureReplacements_EnableTextureBlocks = "true"\nswanstation_TextureReplacements_DumpTextureBlocks = "true"\n' \
    > "$root/data/options.cfg"
rm -f "$log"
rm -rf "$root/textures/$serial/dump"
SWANSTATION_FRAME_CLOCK=1 SWANSTATION_ROOT="$root" SWANSTATION_FRAMES=600 \
    SWANSTATION_GAME="$root/games/Page Test (Europe).cue" "$build/swanstation" > "$root/run-capture.log" 2>&1 || true
cap="$root/textures/$serial/dump/texpage-finder"
check "capture: said once" "$([[ $(grep -c "written raw to dump/texpage-finder" "$log") == 1 ]] && echo 1 || echo 0)"
check "capture: the page as uploaded" "$(for f in "$cap"/g*-page-4-640-0-*.bin; do cmp -s <(head -c 32768 "$f") "$work/page.bin" && echo 1 && break; done | grep -q 1 && echo 1 || echo 0)"
check "capture: the palette as uploaded" "$(for f in "$cap"/g*-clut-4-0-480-*.bin; do cmp -s "$f" "$work/clut.bin" && echo 1 && break; done | grep -q 1 && echo 1 || echo 0)"
check "capture: listed in index.txt" "$(grep -q "^g[0-9]*-page-4-640-0-1.bin 64x256 halfwords, drawn with the palette at 0,480" "$cap/index.txt" && grep -q "^g[0-9]*-clut-4-0-480-[0-9]*.bin 16 entries" "$cap/index.txt" && echo 1 || echo 0)"
check "capture: counted at the end" "$(has "Texpage hash finder, at the end: .* [1-9][0-9]* pages and [1-9][0-9]* palettes captured")"
rm -rf "$root/textures/$serial/dump"

# HD Texture Packs on, nothing written out: the finder is off (and captures nothing).
printf 'swanstation_GPU_Renderer = "Vulkan"\nswanstation_TextureReplacements_EnableTextureBlocks = "true"\n' \
    > "$root/data/options.cfg"
rm -f "$log"
# (Long enough for the disc to draw the page, ~300 frames in, so that the
# finder had something to look at: a name it matches says why it is not shown.)
SWANSTATION_FRAME_CLOCK=1 SWANSTATION_ROOT="$root" SWANSTATION_FRAMES=920 \
    SWANSTATION_GAME="$root/games/Page Test (Europe).cue" "$build/swanstation" > "$root/run-quiet.log" 2>&1 || true
check "not writing out: the page was drawn" "$(has "Texpage picture not shown: texpage-P4-.*: the palette at 0,480 is another")"
check "not writing out: the finder not on" "$( ! grep -q "Texpage hash finder on" "$log" && echo 1 || echo 0)"
check "not writing out: nothing captured" "$([[ ! -e "$root/textures/$serial/dump/texpage-finder" ]] && echo 1 || echo 0)"

# With HD Texture Packs off (VRAM write replacements on) the finder stays
# off, and the log says why.
printf 'swanstation_GPU_Renderer = "Vulkan"\nswanstation_TextureReplacements_EnableTextureBlocks = "false"\nswanstation_TextureReplacements_EnableVRAMWriteReplacements = "true"\n' \
    > "$root/data/options.cfg"
rm -f "$log"
SWANSTATION_FRAME_CLOCK=1 SWANSTATION_ROOT="$root" SWANSTATION_FRAMES=300 \
    SWANSTATION_GAME="$root/games/Page Test (Europe).cue" "$build/swanstation" > "$root/run-off.log" 2>&1 || true
check "off: the names counted and the setting named" "$(has "4 texpage- and texupload- names in the pack, not shown while texture blocks")"
check "off: the finder not on" "$( ! grep -q "Texpage hash finder on" "$log" && echo 1 || echo 0)"

# Both off: the folder is not read, and the log says so.
printf 'swanstation_GPU_Renderer = "Vulkan"\nswanstation_TextureReplacements_EnableTextureBlocks = "false"\n' \
    > "$root/data/options.cfg"
rm -f "$log"
SWANSTATION_FRAME_CLOCK=1 SWANSTATION_ROOT="$root" SWANSTATION_FRAMES=300 \
    SWANSTATION_GAME="$root/games/Page Test (Europe).cue" "$build/swanstation" > "$root/run-none.log" 2>&1 || true
check "all off: said, the folder named" "$(has "Texture replacement off (texture blocks and VRAM write replacements); '.*/textures/$serial' not read")"

[[ $fail == 0 ]] && echo "texpage-finder: passed"
exit $fail
