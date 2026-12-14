#!/usr/bin/env bash
# PSSwanStation: the PC's test of the cheats from GameHacking.org
# (src/gamehacking.h, src/gamehacking.cpp).
#
#   ps5/tests/gamehacking/run.sh
#
# The page reading and the codes' conversion (logic_test.cpp, also under
# ASan/UBSan); then build-host's swanstation asks a stand-in for the site
# (server.py, HTTPS with a certificate of the test's own) as the cheats page
# does: the codes of a game it has saved in the title's format with what it
# cannot run left out, and the export asked with the cookies and the form the
# game page gives; a game it has no entry for remembered for a week; Cloudflare's
# block page and a site that does not answer said plainly.
#
# SPDX-FileCopyrightText: 2026 Press5elect
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
src=$(cd -- "$here/../../src" && pwd)
title=${SWANSTATION:-$here/../../../build-host/swanstation}
work=$(mktemp -d)
trap 'kill $(jobs -p) 2>/dev/null || true; rm -rf "$work"' EXIT
cd "$work"

failures=0
c++ -std=c++20 -O1 -Wall -Wextra -Werror -I"$src" -o logic "$here/logic_test.cpp"
./logic || failures=$((failures + 1))
c++ -std=c++20 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -I"$src" -o logic-asan "$here/logic_test.cpp"
./logic-asan > asan.txt || { failures=$((failures + 1)); cat asan.txt; }

openssl req -x509 -newkey rsa:2048 -nodes -keyout ca.key -out ca.pem -days 2 -subj "/CN=Test CA" 2>/dev/null
openssl req -newkey rsa:2048 -nodes -keyout srv.key -out srv.csr -subj "/CN=localhost" 2>/dev/null
printf "subjectAltName=DNS:localhost\nbasicConstraints=CA:FALSE\n" > ext.cnf
openssl x509 -req -in srv.csr -CA ca.pem -CAkey ca.key -CAcreateserial -out srv.pem -days 2 -extfile ext.cnf 2>/dev/null
port=18761
python3 "$here/server.py" $port srv.pem srv.key asked.log &
for _ in $(seq 50); do (exec 3<>/dev/tcp/localhost/$port) 2>/dev/null && break; sleep 0.1; done

mkdir -p root
ask() { # base, "serial|title..."
    SWANSTATION_ROOT="$work/root/" SWANSTATION_CA_FILE="$work/ca.pem" SWANSTATION_GAMEHACKING_BASE="$1" \
        SWANSTATION_GAMEHACKING_TEST="$2" timeout 120 "$title" 2>/dev/null | grep '^gamehacking' || true
}
expect() { # what, text, pattern
    if grep -qE -- "$3" <<< "$2"; then echo "ok    $1"; else echo "FAIL  $1: $2"; failures=$((failures + 1)); fi
}
file() { # what, path, pattern
    if [[ -f $2 ]] && grep -qE -- "$3" "$2"; then echo "ok    $1"; else echo "FAIL  $1 ($2)"; failures=$((failures + 1)); fi
}

base=https://localhost:$port
out=$(ask $base "slus_005.94|Test Game (USA)|Another Name")
expect "a game's codes saved, the encrypted one left out" "$out" "2 cheats for SLUS-00594 saved \(1 it has in other formats left out\)"
saved=root/cheats/SLUS-00594.gamehacking.cht
expect "listed by the cheats page's own reading, both runnable" "$out" "2 from the site, 2 runnable"
expect "a code as the emulator is given it" "$out" "\\[Max Money\\] 800B0000 FFFF\\+800B0002 00FF"
file "in the title's cheat format" $saved '^\[Infinite Health\]$'
file "a GameShark type" $saved '^Type = Gameshark$'
file "the code lines" $saved '^800B0002 00FF$'
file "where they came from" $saved 'gamehacking.org/game/88803'
if grep -q Encrypted $saved; then echo "FAIL  the encrypted code was written"; failures=$((failures + 1)); else echo "ok    the encrypted code not written"; fi
file "the list asked by the title, without its region" asked.log '^GET /system/psx/Test Game cookie=$'
file "the game page asked with the list's cookie" asked.log '^GET /game/88803 cookie=sid=abc123$'
file "the export asked with both cookies and the page as referrer" asked.log "^POST /inc/sub.exportCodes.php cookie=sid=abc123; page=88803 referer=$base/game/88803 type=application/x-www-form-urlencoded"

: > asked.log
out=$(ask $base "SLUS-00999|Test Game")
expect "a serial not in the list" "$out" "no game of serial SLUS-00999"
file "remembered for a week" root/data/cache/gamehacking/SLUS-00999.none 'no game of serial'
: > asked.log
out=$(ask $base "SLUS-00999|Test Game")
expect "not asked again within the week" "$out" "when it was asked this week"
if [[ -s asked.log ]]; then echo "FAIL  the site was asked again"; failures=$((failures + 1)); else echo "ok    the site not asked again"; fi

out=$(ask $base "SLES-00001|Blocked Game")
expect "Cloudflare's block page said plainly" "$out" "Cloudflare's browser check \(HTTP 403\)"
if [[ -e root/data/cache/gamehacking/SLES-00001.none ]]; then echo "FAIL  a block remembered as nothing"; failures=$((failures + 1)); else echo "ok    a block not remembered"; fi

out=$(ask https://localhost:18799 "SLES-00002|Test Game")
expect "a site that does not answer" "$out" "could not be reached"
if [[ -e root/data/cache/gamehacking/SLES-00002.none ]]; then echo "FAIL  no answer remembered as nothing"; failures=$((failures + 1)); else echo "ok    no answer not remembered"; fi

out=$(ask $base "nonsense|Test Game")
expect "a disc without a serial" "$out" "has none"

[[ $failures == 0 ]] && echo "gamehacking: every case passed" || { echo "gamehacking: $failures failed"; exit 1; }
