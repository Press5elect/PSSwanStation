#!/usr/bin/env bash
# PSSwanStation - Data Location's "A folder of my choice" (after OGBox's Data
# folder), on the PC.
#
#   ps5/tests/data-location/run.sh
#
# The folder is named in the title folder's files-folder.txt and frontend.cfg
# keeps files_at = 0, so that a build before it falls back to the title's
# folder (build 31 clamped an unknown place to the network share). Checked:
#   1 a start with the folder there: the files copied into it, kept there,
#     and frontend.cfg, saved, still says files_at = 0 with the folder kept;
#   2 a start with the folder not there (a drive not plugged in): the title's
#     folder used, that said, and nothing made where the folder would be;
#   3 another place chosen: files-folder.txt removed;
#   4 the folders refused as the menu refuses them: in the title's folder, one
#     that cannot be written to, and one that is not a whole path;
#   5 an old frontend.cfg without files-folder.txt: as it was;
#   6 the library with the data folder also looked in as a drive's folder, or
#     as one of Game Folders: each game once, and no BIOS file as a game.
# Needs the PC build (build-host) and python3.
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
trap '[[ -n ${KEEP:-} ]] || { chmod -R u+w -- "${work:?}" 2>/dev/null; rm -rf -- "${work:?}"; }' EXIT
fail=0
check() { if [[ $2 == 1 ]]; then echo "  ok    $1"; else echo "  FAIL  $1"; fail=1; fi; }
has() { grep -q -- "$2" "$1" 2>/dev/null && echo 1 || echo 0; }

fresh() {
    rm -rf -- "${work:?}/app" "$work/ext1"
    mkdir -p "$work/app/bios" "$work/app/data" "$work/ext1"
    echo "a BIOS stand-in" > "$work/app/bios/test.bin"
    printf 'splash = 0\nseen_build = 1000000\nupdate_check = 0\ncovers = 0\nfiles_at = 0\n' > "$work/app/frontend.cfg"
}
run() {
    SWANSTATION_ROOT="$work/app" SWANSTATION_SCRIPT="$work/script.txt" SWANSTATION_FRAMES=60 \
        "$build/swanstation" > "$work/run.log" 2>&1 || true
}

echo "1 the folder there"
fresh
mkdir -p "$work/ext1/PSSwanStation"
echo "$work/ext1/PSSwanStation" > "$work/app/files-folder.txt"
# A save of the interface's settings with the folder in use (any setting).
printf '10 frontend show_fps 1\n' > "$work/script.txt"
run
log="$work/ext1/PSSwanStation/psswanstation-boot.log"
check "the boot log is in the folder" "$( [[ -f $log ]] && echo 1 || echo 0)"
check "files: names the folder" "$(has "$log" "files: $work/ext1/PSSwanStation/")"
check "the BIOS was copied into it" "$(cmp -s "$work/app/bios/test.bin" "$work/ext1/PSSwanStation/bios/test.bin" && echo 1 || echo 0)"
check "and left in the title's folder" "$( [[ -f $work/app/bios/test.bin ]] && echo 1 || echo 0)"
check "the copy was marked done" "$( [[ -f $work/ext1/PSSwanStation/.migrated ]] && echo 1 || echo 0)"
check "the save happened" "$(has "$work/app/frontend.cfg" "show_fps = 1")"
check "frontend.cfg says files_at = 0" "$(has "$work/app/frontend.cfg" "^files_at = 0$")"
check "files-folder.txt is kept" "$(has "$work/app/files-folder.txt" "$work/ext1/PSSwanStation")"

echo "2 the folder not there"
fresh
echo "$work/ext1/PSSwanStation" > "$work/app/files-folder.txt"
: > "$work/script.txt"
run
log="$work/app/psswanstation-boot.log"
check "the title's folder is used" "$(has "$log" "files: $work/app/\$")"
check "and why is said" "$(has "$log" "cannot be used this start: $work/ext1/PSSwanStation/ is not there")"
check "nothing was made where the folder would be" "$( [[ ! -e $work/ext1/PSSwanStation ]] && echo 1 || echo 0)"
check "files-folder.txt is kept for when it is back" "$( [[ -f $work/app/files-folder.txt ]] && echo 1 || echo 0)"

echo "3 another place chosen"
fresh
mkdir -p "$work/ext1/PSSwanStation"
echo "$work/ext1/PSSwanStation" > "$work/app/files-folder.txt"
printf '10 frontend files_at 0\n' > "$work/script.txt"
run
check "files-folder.txt is gone" "$( [[ ! -e $work/app/files-folder.txt ]] && echo 1 || echo 0)"
check "frontend.cfg says files_at = 0" "$(has "$work/app/frontend.cfg" "^files_at = 0$")"

echo "3b from one place to another, and back"
fresh
mkdir -p "$work/ext1/one" "$work/ext1/two"
: > "$work/script.txt"
echo "$work/ext1/one" > "$work/app/files-folder.txt"; run
echo later > "$work/ext1/one/bios/later.bin"
echo "$work/ext1/two" > "$work/app/files-folder.txt"; run
check "what the first place got since is in the second" "$(cmp -s "$work/ext1/one/bios/later.bin" "$work/ext1/two/bios/later.bin" && echo 1 || echo 0)"
echo changed > "$work/ext1/two/bios/later.bin"; echo new > "$work/ext1/two/bios/new.bin"; rm "$work/ext1/two/bios/test.bin"
run
check "a file removed there is not brought back by the next start" "$( [[ ! -e $work/ext1/two/bios/test.bin ]] && echo 1 || echo 0)"
echo "$work/ext1/one" > "$work/app/files-folder.txt"; run
check "back in the first: what is new comes along" "$(has "$work/ext1/one/bios/new.bin" new)"
check "and nothing there is written over" "$(has "$work/ext1/one/bios/later.bin" later)"
mv "$work/ext1/one" "$work/ext1/away"; run
echo "$work/ext1/two" > "$work/app/files-folder.txt"; mv "$work/ext1/away" "$work/ext1/one"
echo more > "$work/ext1/one/bios/more.bin"; run
check "a start that could not use its place changes none of it" "$(has "$work/ext1/two/bios/more.bin" more)"
touch -d "2024-03-05 06:07:08" "$work/ext1/two/bios/more.bin"
rm "$work/app/files-folder.txt"
run
check "the title's folder again: the same" "$(has "$work/app/bios/more.bin" more)"
check "with the file's own time" "$( [[ $(stat -c %Y "$work/app/bios/more.bin") == $(stat -c %Y "$work/ext1/two/bios/more.bin") ]] && echo 1 || echo 0)"
echo home > "$work/app/bios/home.bin"
echo "$work/ext1/two" > "$work/app/files-folder.txt"; run
check "and what the title's folder got since goes along again" "$(has "$work/ext1/two/bios/home.bin" home)"

echo "4 folders refused"
fresh
mkdir -p "$work/app/inside" "$work/ext1/locked" "$work/ext1/fine"
chmod a-w "$work/ext1/locked"
cat > "$work/script.txt" <<SCRIPT
10 filesfolder $work/app/inside
11 filesfolder relative/folder
12 filesfolder $work/ext1/locked
13 filesfolder $work/ext1/fine
SCRIPT
run
log="$work/app/psswanstation-boot.log"
check "in the title's folder: refused" "$(has "$log" "filesfolder $work/app/inside: refused: it is in the title's folder")"
check "not a whole path: refused" "$(has "$log" "filesfolder relative/folder: refused: it is not a whole path")"
if [[ $(id -u) == 0 ]]; then
    echo "  skip  a folder that cannot be written to (root writes anywhere)"
else
    check "cannot be written to: refused" "$(has "$log" "filesfolder $work/ext1/locked: refused: it cannot be written to")"
fi
check "a folder that can be: named" "$(has "$log" "filesfolder $work/ext1/fine: named")"
check "files-folder.txt names it" "$(has "$work/app/files-folder.txt" "^$work/ext1/fine/\$")"
check "frontend.cfg still says files_at = 0" "$(has "$work/app/frontend.cfg" "^files_at = 0$")"
check "no write-test file left behind" "$( [[ ! -e $work/ext1/fine/.psswanstation-write-test ]] && echo 1 || echo 0)"

echo "5 an old frontend.cfg"
fresh
printf '10 frontend show_fps 1\n' > "$work/script.txt"
run
check "the title's folder is used" "$(has "$work/app/psswanstation-boot.log" "files: $work/app/\$")"
check "no files-folder.txt is made" "$( [[ ! -e $work/app/files-folder.txt ]] && echo 1 || echo 0)"
check "frontend.cfg says files_at = 0" "$(has "$work/app/frontend.cfg" "^files_at = 0$")"

echo "6 the library, with the data folder on a drive"
library() { grep -o "library: $1: [0-9]* game" "$2" | tail -n 1 | grep -o '[0-9]*' || echo none; }
counts() { # what, log, internal, usb
    local i u
    i=$(library Internal "$2") u=$(library USB "$2")
    check "$1: Internal $i, USB $u (to be $3, $4)" "$( [[ $i == "$3" && $u == "$4" ]] && echo 1 || echo 0)"
}
files="$work/ext1/PSSwanStation"
drive() { # a data folder on the drive: two games in games/ (one of two discs), one beside it, BIOS files
    fresh
    mkdir -p "$files/games/Two Discs" "$files/bios" "$files/data/cache"
    echo a > "$files/games/One.chd"
    echo b > "$files/games/Two Discs/Two (Disc 1).chd"
    echo c > "$files/games/Two Discs/Two (Disc 2).chd"
    echo d > "$files/Beside.chd"
    echo e > "$files/bios/scph1001.bin"
    echo f > "$files/bios/scph5502.bin"
}
: > "$work/script.txt"
drive
echo "$files" > "$work/app/files-folder.txt"
printf 'game_folder = %s\n' "$files" > "$work/app/folders.cfg"
run
counts "looked in as the console's own storage" "$files/psswanstation-boot.log" 3 none
check "a game's discs are listed once" "$( [[ $(wc -l < "$files/data/cache/playlists/Two.m3u") == 2 ]] && echo 1 || echo 0)"
drive
echo "$files" > "$work/app/files-folder.txt"
SWANSTATION_USB="$files" run
counts "looked in as a USB drive's folder" "$files/psswanstation-boot.log" 2 1
drive
SWANSTATION_USB="$files" run
counts "a data folder not in use" "$work/app/psswanstation-boot.log" 0 3
drive
mkdir -p "$work/ext1/psx"
echo h > "$work/ext1/psx/Two (Disc 1).chd"
echo i > "$work/ext1/psx/Two (Disc 2).chd"
echo "$files" > "$work/app/files-folder.txt"
SWANSTATION_USB="$work/ext1/psx" run; SWANSTATION_USB="$work/ext1/psx" run
counts "a game of two discs in two places" "$files/psswanstation-boot.log" 2 1
check "each has a playlist of its own discs" "$( [[ $(grep -l "$files/games/Two Discs/" "$files"/data/cache/playlists/{,*/}Two.m3u | wc -l) == 1 && $(grep -l "$work/ext1/psx/" "$files"/data/cache/playlists/{,*/}Two.m3u | wc -l) == 1 ]] && echo 1 || echo 0)"
drive
mv "$files" "$work/ext1/psx"
echo "$work/ext1/psx" > "$work/app/files-folder.txt"
printf 'game_folder = %s\n' "$work/ext1" > "$work/app/folders.cfg"
run
counts "by another name, its drive a game folder" "$work/ext1/psx/psswanstation-boot.log" 3 none
drive
mkdir -p "$work/ext1/psx"
echo g > "$work/ext1/psx/Plain.bin"
SWANSTATION_USB="$work/ext1/psx" run
counts "a plain games folder" "$work/app/psswanstation-boot.log" 0 1

[[ $fail == 0 ]] && echo "data-location: passed"
exit $fail
