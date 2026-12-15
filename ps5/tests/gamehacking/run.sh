#!/usr/bin/env bash
# PSSwanStation: the PC's test of the cheats from GameHacking.org
# (src/gamehacking.h, src/gamehacking.cpp, src/retroarch_cht.h, their reading
# in src/cheats.cpp) and of their place in the libretro database
# (tools/make-libretro-cheats.py --gamehacking).
#
#   ps5/tests/gamehacking/run.sh
#
# The page reading, the matching and the RetroArch file's reading
# (logic_test.cpp, also under ASan/UBSan); then build-host's swanstation asks a
# stand-in for the site (server.py, HTTPS with a certificate of the test's own;
# its pages as browsers save the site's, the names made up) as the cheats page
# does; then the database's script with downloaded files. Not the site itself:
# it refuses this container (Cloudflare), so nothing here says the real site
# answers so.
#
# SPDX-FileCopyrightText: 2026 Press5elect
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
src=$(cd -- "$here/../../src" && pwd)
tools=$(cd -- "$here/../../tools" && pwd)
title=${SWANSTATION:-$here/../../../build-host/swanstation}
work=$(mktemp -d)
trap 'kill $(jobs -p) 2>/dev/null || true; rm -rf "$work"' EXIT
cd "$work"

failures=0
c++ -std=c++20 -O1 -Wall -Wextra -Werror -I"$src" -o logic "$here/logic_test.cpp"
./logic || failures=$((failures + 1))
c++ -std=c++20 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -I"$src" -o logic-asan "$here/logic_test.cpp"
./logic-asan > asan.txt || { failures=$((failures + 1)); cat asan.txt; }

# (Certificates as strict checkers want them: Python's checks key usage.)
openssl req -x509 -newkey rsa:2048 -nodes -keyout ca.key -out ca.pem -days 2 -subj "/CN=Test CA" \
    -addext "basicConstraints=critical,CA:TRUE" -addext "keyUsage=critical,keyCertSign,cRLSign" 2>/dev/null
openssl req -newkey rsa:2048 -nodes -keyout srv.key -out srv.csr -subj "/CN=localhost" 2>/dev/null
printf "subjectAltName=DNS:localhost\nbasicConstraints=CA:FALSE\nkeyUsage=critical,digitalSignature,keyEncipherment\nextendedKeyUsage=serverAuth\nauthorityKeyIdentifier=keyid,issuer\n" > ext.cnf
openssl x509 -req -in srv.csr -CA ca.pem -CAkey ca.key -CAcreateserial -out srv.pem -days 2 -extfile ext.cnf 2>/dev/null
port=18761
mkdir -p control
python3 "$here/server.py" $port srv.pem srv.key asked.log control &
for _ in $(seq 50); do (exec 3<>/dev/tcp/localhost/$port) 2>/dev/null && break; sleep 0.1; done

mkdir -p root
ask() { # base, "serial|disc name|title...", [refresh]
    SWANSTATION_ROOT="$work/root/" SWANSTATION_CA_FILE="$work/ca.pem" SWANSTATION_GAMEHACKING_BASE="$1" \
        SWANSTATION_GAMEHACKING_REFRESH="${3:-0}" SWANSTATION_GAMEHACKING_TEST="$2" timeout 300 "$title" 2>/dev/null \
        | grep '^gamehacking' || true
}
expect() { # what, text, pattern
    if grep -qE -- "$3" <<< "$2"; then echo "ok    $1"; else echo "FAIL  $1: $2"; failures=$((failures + 1)); fi
}
refuse() { # what, text, pattern that must not be there
    if grep -qE -- "$3" <<< "$2"; then echo "FAIL  $1: $2"; failures=$((failures + 1)); else echo "ok    $1"; fi
}
file() { # what, path, pattern
    if [[ -f $2 ]] && grep -qE -- "$3" "$2"; then echo "ok    $1"; else echo "FAIL  $1 ($2)"; failures=$((failures + 1)); fi
}
absent() { # what, path
    if [[ -e $2 ]]; then echo "FAIL  $1 ($2 is there)"; failures=$((failures + 1)); else echo "ok    $1"; fi
}

base=https://localhost:$port
cheats=root/cheats
cache=root/data/cache/gamehacking

# 1, 4, 8, 9, 11: a game with several codes, by its exact serial (as a disc's
# file may write it), the site's RetroArch file kept as it is.
mkdir -p $cheats
printf '[Infinite Health]\nType = Gameshark\nActivation = EndFrame\n800A9999 0001\n' > $cheats/SLUS-00594.cht
own_before=$(sha256sum $cheats/SLUS-00594.cht)
out=$(ask $base "slus_005.94|Test Game (USA)|Test Game (USA)|Another Name")
expect "1 a game's codes saved" "$out" "gamehacking: GameHacking.org: 4 cheats for SLUS-00594 saved \(1 in a format this emulator does not run are listed, greyed\)"
saved=$cheats/SLUS-00594.gamehacking.cht
if cmp -s $saved <(python3 -c "import sys; sys.path.insert(0, '$here'); sys.argv=['x','0','a','b','c','d']; exec(open('$here/server.py').read().split('BLOCKED =')[0]); print(EXPORTS[88803], end='')"); then
    echo "ok    8 the site's RetroArch file kept byte for byte"; else echo "FAIL  8 the file is not the site's"; failures=$((failures + 1)); fi
expect "9 a code of several lines reaches the emulator" "$out" "\\[Max Money\\] 800B0000 FFFF\\+800B0002 00FF$"
expect "  a value to fill in: a range to pick from" "$out" "\\[Level Select\\] 800C0000 00\\?\\? \\(range 0-255\\)"
expect "  an encrypted code listed, greyed, as written" "$out" "\\[Encrypted\\] \\\$1234ABCD \\(greyed\\)"
expect "10 your own code of the same name kept; the site's told apart" "$out" "\\[Infinite Health \\(GameHacking.org\\)\\] 800A1234 0063$"
expect "  all of them listed with your own" "$out" "SLUS-00594: 4 from the site, 3 runnable, 5 entries in all"
if [[ "$(sha256sum $cheats/SLUS-00594.cht)" == "$own_before" ]]; then echo "ok    10 your own file not touched"; else echo "FAIL  10 your own file changed"; failures=$((failures + 1)); fi
file "4 the release of the serial and no revision: the first" $cache/SLUS-00594.source '^page https://localhost:[0-9]+/game/88803$'
file "  where it came from noted: release, serials, CRC32, format" $cache/SLUS-00594.source '^crc32 1A2B3C4D '
file "  matched by its serial" $cache/SLUS-00594.source 'matched by its serial, the first release'
file "11 the list asked without the region, with no cookie yet" asked.log '^GET /system/psx/Test Game cookie=$'
file "11 the game page asked with the list's cookie" asked.log '^GET /game/88803 cookie=sid=abc123$'
file "11 the export with both cookies, the page as referrer, the page's form" asked.log \
    "^POST /inc/sub.exportCodes.php cookie=sid=abc123; page=88803 referer=$base/game/88803 type=application/x-www-form-urlencoded form=.*'codID', \\['455501,455502,455503,455504'\\].*'codMods\\[455503\\]\\[0\\]', \\['5'\\].*'format', \\['Libretro'\\].*'sysID', \\['77'\\]"
refuse "  the stand-in never refused the export" "$(cat asked.log)" "not as the page"

# 3: a revision.
: > asked.log
rm -rf root2; mkdir -p root2
out=$(SWANSTATION_ROOT="$work/root2/" SWANSTATION_CA_FILE="$work/ca.pem" SWANSTATION_GAMEHACKING_BASE=$base \
    SWANSTATION_GAMEHACKING_TEST="SLUS-00594|Test Game (USA) (Rev 1)|Test Game" timeout 300 "$title" 2>/dev/null | grep '^gamehacking' || true)
expect "3 the disc's revision: its own release's codes" "$out" "\\[Infinite Health \\(Rev 1\\)\\] 800A1240 0063$"
file "3 the revision's page asked" asked.log '^GET /game/88805 '
out=$(SWANSTATION_ROOT="$work/root2/" SWANSTATION_CA_FILE="$work/ca.pem" SWANSTATION_GAMEHACKING_BASE=$base \
    SWANSTATION_GAMEHACKING_REFRESH=1 SWANSTATION_GAMEHACKING_TEST="SLUS-00594|Test Game (USA) (Rev 2)|Test Game" \
    timeout 300 "$title" 2>/dev/null | grep '^gamehacking' || true)
expect "3 a revision the list has not: none, said" "$out" "differ by revision, and none is this disc's \\(rev 2\\)"

# 2: another region's release of the same game.
out=$(ask $base "SLES-00123|Test Game (Europe)|Test Game")
expect "2 another region's serial: its own release" "$out" "\\[Europe Code\\] 800D0000 0001$"
file "2 the Europe release's page" $cache/SLES-00123.source '/game/88804$'

# 5, 6: no serial in the list: the exact title of the disc's region, once.
out=$(ask $base "SLUS-01000|Plain Game (USA)|Plain Game")
expect "6 no serial listed: the exact title, the release of the region" "$out" "\\[Plain Code\\] 800E0000 0002$"
file "5 no CRC32 compared, said in the note" $cache/SLUS-01000.source 'not compared with the disc'
file "6 how it was matched" $cache/SLUS-01000.source 'matched by its exact title and region'
out=$(ask $base "SLUS-01001|Twin Game (USA)|Twin Game")
expect "6 two releases of the title and no serial: ambiguous, none" "$out" "several releases of the title in this region"
absent "6 nothing saved for it" $cheats/SLUS-01001.gamehacking.cht

# 7: no codes; a serial not in the list; remembered; a refresh asks again.
out=$(ask $base "SLUS-01003|Empty Game (USA)|Empty Game")
expect "7 a game without codes" "$out" "page for SLUS-01003 has no codes"
file "12 remembered for a week" $cache/SLUS-01003.none 'has no codes'
: > asked.log
out=$(ask $base "SLUS-01003|Empty Game (USA)|Empty Game")
expect "12 not asked again within the week" "$out" "when it was asked this week"
expect "  with the reason it was given then" "$out" "page for SLUS-01003 has no codes"
if [[ -s asked.log ]]; then echo "FAIL  12 the site was asked again"; failures=$((failures + 1)); else echo "ok    12 the site not asked again"; fi
out=$(ask $base "SLUS-01003|Empty Game (USA)|Empty Game" 1)
file "12 Update asks again" asked.log '^GET /system/psx/Empty Game '
out=$(ask $base "SLUS-00999|Test Game (USA)|Test Game")
expect "  a serial the game has not: no other release's codes" "$out" "the list has the game, but no release of serial SLUS-00999"

# A page without RetroArch's format: said, with what it offers; not remembered.
out=$(ask $base "SLUS-01002|Format Game (USA)|Format Game")
expect "  no RetroArch format on the page: said, not guessed" "$out" "offers no RetroArch format \\(it offers: Gecko, Text\\)"
absent "  not remembered as nothing" $cache/SLUS-01002.none

# 13: an export that is not a cheat file.
out=$(ask $base "SLUS-01004|Broken Game (USA)|Broken Game")
expect "13 an error page for an export: said" "$out" "answered with something that is not a cheat file"
absent "13 nothing saved" $cheats/SLUS-01004.gamehacking.cht
absent "13 not remembered as nothing" $cache/SLUS-01004.none

# 14: an update that fails keeps what was there; one that works replaces it.
before=$(sha256sum $saved)
touch control/fail-88803
out=$(ask $base "SLUS-00594|Test Game (USA)|Test Game" 1)
expect "14 a failed update said" "$out" "not a cheat file"
if [[ "$(sha256sum $saved)" == "$before" ]]; then echo "ok    14 the file kept whole"; else echo "FAIL  14 the file changed"; failures=$((failures + 1)); fi
absent "14 no temporary file left" $saved.tmp
rm control/fail-88803

# A file changed by hand is kept, not overwritten unseen.
echo 'cheat9_desc = "Mine"' >> $saved
out=$(ask $base "SLUS-00594|Test Game (USA)|Test Game" 1)
expect "10 a changed download kept beside the new one" "$out" "Your changed file was kept as SLUS-00594.gamehacking.cht.edited"
file "10 with the change" $saved.edited 'cheat9_desc = "Mine"'
refuse "  the new file is the site's" "$(cat $saved)" 'Mine'
# Changed again: the first kept change is not overwritten by the second.
echo 'cheat9_desc = "Mine again"' >> $saved
out=$(ask $base "SLUS-00594|Test Game (USA)|Test Game" 1)
expect "10 a second change kept beside the first" "$out" "Your changed file was kept as SLUS-00594.gamehacking.cht.edited.2"
file "  the first change still there" $saved.edited 'cheat9_desc = "Mine"$'
file "  the second change kept" $saved.edited.2 'Mine again'
rm -f $saved.edited.2
# A change kept only once the new download is saved: a download that cannot
# be saved (here a folder where its temporary file goes) leaves the changed
# file in place.
echo 'cheat9_desc = "Mine, unsaved"' >> $saved
mkdir $saved.tmp
out=$(ask $base "SLUS-00594|Test Game (USA)|Test Game" 1)
rmdir $saved.tmp
expect "  a download that cannot be saved: said" "$out" "could not be saved"
file "  the changed file left in place" $saved 'Mine, unsaved'
absent "  and not renamed" $saved.edited.2

# Every downloaded game brought up to date, one after another.
: > asked.log
out=$(ask $base "ALL||Test Game")
expect "  every downloaded game asked again" "$out" "gamehacking: [0-9]+ downloaded before"
expect "  each said" "$out" "of [0-9]+ games brought up to date"
n=$(grep -c '^GET /system/psx/' asked.log || true)
[[ $n -ge 3 ]] && echo "ok    only downloaded games asked ($n searches)" || { echo "FAIL  only downloaded games asked ($n)"; failures=$((failures + 1)); }
refuse "  never a game not downloaded" "$(cat asked.log)" "Empty Game|Format Game|Broken Game"

# Cloudflare and no answer: said plainly, not remembered.
out=$(ask $base "SLES-00001|Blocked Game|Blocked Game")
expect "Cloudflare's block page said plainly" "$out" "Cloudflare's browser check \(HTTP 403\)"
absent "a block not remembered" $cache/SLES-00001.none
out=$(ask https://localhost:18799 "SLES-00002|Test Game|Test Game")
expect "a site that does not answer" "$out" "could not be reached"
absent "no answer not remembered" $cache/SLES-00002.none
out=$(ask $base "nonsense||Test Game")
expect "a disc without a serial" "$out" "has none"

# 15: the libretro database with the downloads beside it.
mkdir -p db/metadat/redump "db/cht/Sony - PlayStation"
cat > "db/metadat/redump/Sony - PlayStation.dat" <<'EOF'
clrmamepro (
	name "Sony - PlayStation"
)

game (
	name "Test Game (USA)"
	rom ( name "Test Game (USA).cue" serial "SLUS-00594" )
)
game (
	name "Lib Game (Europe)"
	rom ( name "Lib Game (Europe).cue" serial "SLES-02000" )
)
EOF
printf 'cheats = 2\n\ncheat0_desc = "Infinite Health"\ncheat0_code = "800A1234+0063"\ncheat0_enable = false\n\ncheat1_desc = "Lib Only"\ncheat1_code = "80111111+0001"\ncheat1_enable = false\n' \
    > "db/cht/Sony - PlayStation/Test Game (USA) (GameShark).cht"
printf 'cheats = 1\n\ncheat0_desc = "Lib Code"\ncheat0_code = "80222222+0002"\ncheat0_enable = false\n' \
    > "db/cht/Sony - PlayStation/Lib Game (Europe) (GameShark).cht"
python3 "$tools/make-libretro-cheats.py" db plain.zip > plain.txt
python3 "$tools/make-libretro-cheats.py" db with.zip --gamehacking $cheats --gamehacking-notes $cache > with.txt
python3 "$tools/make-libretro-cheats.py" db with2.zip --gamehacking $cheats --gamehacking-notes $cache > /dev/null
if cmp -s with.zip with2.zip; then echo "ok    15 the database made the same twice"; else echo "FAIL  15 not reproducible"; failures=$((failures + 1)); fi
python3 - plain.zip with.zip <<'EOF' > zip.txt
import sys, zipfile
for z in sys.argv[1:]:
    with zipfile.ZipFile(z) as f:
        for n in sorted(f.namelist()):
            print(z, n, f.read(n).decode().replace("\n", "|"))
EOF
expect "15 the libretro database's files as before" "$(grep '^plain.zip SLES-02000.cht' zip.txt)" "Lib Code"
expect "15 GameHacking.org's codes added to a serial's file" "$(grep '^with.zip SLUS-00594.cht' zip.txt)" "\\[Max Money\\]"
expect "15 the libretro entries kept" "$(grep '^with.zip SLUS-00594.cht' zip.txt)" "\\[Lib Only\\]"
expect "15 an entry both have (same name, same code) once" "$(grep -o 'Infinite Health\]' <<< "$(grep '^with.zip SLUS-00594.cht' zip.txt)" | wc -l)" "^1$"
expect "15 where each came from" "$(grep '^with.zip SLUS-00594.cht' zip.txt)" "From GameHacking.org \\(gamehacking.org/game/"
expect "15 a serial only GameHacking.org has" "$(grep '^with.zip SLES-00123.cht' zip.txt)" "Europe Code"
expect "15 a value to fill in kept as a range" "$(grep '^with.zip SLUS-00594.cht' zip.txt)" "OptionRange = 0:255"
expect "15 what was not added said, not dropped silently" "$(cat with.txt)" "not GameShark codes: [0-9]+"
expect "15 the other serials' files as before" "$(grep '^with.zip SLES-02000.cht' zip.txt)" "Lib Code"
# Two releases' files of one serial with an entry of the same name: told apart.
mkdir two
printf 'cheats = 1\ncheat0_desc = "Same Name"\ncheat0_code = "800A0000+0001"\n' > two/SLES-03000.gamehacking.cht
printf 'cheats = 1\ncheat0_desc = "Same Name"\ncheat0_code = "800B0000+0002"\n' > two/SLES-03000.gamehacking.2.cht
python3 "$tools/make-libretro-cheats.py" db two.zip --gamehacking two > /dev/null 2>&1 || true
names=$(python3 -c 'import sys, zipfile; print(zipfile.ZipFile(sys.argv[1]).read("SLES-03000.cht").decode())' two.zip 2>&1 | grep '^\[')
expect "15 one serial's two files: no two entries of one name" "$names" "^\\[Same Name \\(GameHacking.org\\)\\]$"
# The script's own download, as the title's: one serial named, then --update.
fetchpy() {
    SSL_CERT_FILE="$work/ca.pem" NO_PROXY=localhost no_proxy=localhost SWANSTATION_GAMEHACKING_BASE=$base \
        python3 "$tools/make-libretro-cheats.py" --fetch-gamehacking fetched --notes fetched-notes \
        --redump "db/metadat/redump/Sony - PlayStation.dat" "$@" 2>&1 || true
}
: > asked.log
out=$(fetchpy SLUS-00594)
expect "the script downloads a serial named" "$out" "^SLUS-00594: saved, 4 entries$"
if cmp -s fetched/SLUS-00594.gamehacking.cht $cheats/SLUS-00594.gamehacking.cht; then
    echo "ok    the same file as the title's download"; else echo "FAIL  not the title's file"; failures=$((failures + 1)); fi
file "  the export asked as the page's form asks" asked.log "^POST /inc/sub.exportCodes.php cookie=.*sid=abc123.*page=88803"
refuse "  never refused by the stand-in" "$(cat asked.log)" "not as the page"
out=$(fetchpy --update)
expect "the script's --update asks the downloaded serials again" "$out" "^SLUS-00594: saved"
out=$(fetchpy SLUS-01003)
expect "the script says a game without codes" "$out" "^SLUS-01003: "
out=$(fetchpy --max 1 SLUS-00594 SLES-00123)
expect "at most --max serials a run" "$out" "the first 1 asked"
# A failed run leaves the database as it was.
cp with.zip keep.zip
python3 "$tools/make-libretro-cheats.py" db with.zip --gamehacking /nonexistent > fail.txt 2>&1 && rc=0 || rc=$?
[[ $rc != 0 ]] && cmp -s with.zip keep.zip && echo "ok    14 a failed database run leaves it whole" || { echo "FAIL  14 failed run ($rc)"; failures=$((failures + 1)); }

[[ $failures == 0 ]] && echo "gamehacking: every case passed" || { echo "gamehacking: $failures failed"; exit 1; }
