#!/usr/bin/env bash
# PSSwanStation - memory cards kept with a cloud (server.py, a stand-in for
# Dropbox) are never lost, on the PC. netfiles.cpp keeps a share the same way.
#
#   ps5/tests/files-sync/run.sh
#
#   - another, empty folder for the cards: they are brought there, and none
#     is removed from the cloud; the same when the folder has gone
#   - a sync that ends before its first or its last list is written: another
#     console does not send its old card over the newer one
#   - a card removed on one console goes (into data/sync/removed) on the
#     other, on another drive too, and one removed here goes from the cloud
#   - the cloud's folder emptied, its list too: nothing is removed here, and
#     the cards are sent again
#   - changed on both: both are kept
#   - a game started from the web panel while another runs waits for the sync
#   - the panel does not give out a secret file by another spelling
#
# Needs the PC build and python3; about a minute.
#
# SPDX-FileCopyrightText: 2026 Press5elect
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
src=$(cd -- "$here/../../.." && pwd)
bin=${HOST:-$src/build-host}/swanstation
work=${KEEP:-$(mktemp -d)}
mkdir -p "$work"
trap 'kill $(jobs -p) 2>/dev/null || true; [[ -n ${KEEP:-} ]] || rm -rf -- "${work:?}"' EXIT
base=$((20000 + RANDOM % 20000))

# begin NAME: a cloud and a folder of its own
begin() {
    w="$work/$1"; rm -rf -- "${w:?}"; mkdir -p "$w/cloud"; port=$((base + $2)); fail=0; cards="$w/cloud/memory cards"
    python3 "$here/server.py" "$port" "$w/cloud" & server=$!
    for _ in $(seq 50); do (exec 3<>"/dev/tcp/127.0.0.1/$port") 2>/dev/null && break; sleep 0.1; done
}
console() {
    mkdir -p "$w/$1/data/saves"
    printf 'splash = 0\nseen_build = 1000000\nupdate_check = 0\ncovers = 0\n' > "$w/$1/frontend.cfg"
    printf 'service = 2\nrefresh = r\naccount = test\n' > "$w/$1/data/cloud.cfg"
    printf 'dropbox_app_key = k\n' > "$w/$1/cloud-keys.cfg"
}
start() {
    SWANSTATION_CLOUD_TEST="http://127.0.0.1:$port" SWANSTATION_FRAME_CLOCK=1 SWANSTATION_ROOT="$w/$1" \
        SWANSTATION_FRAMES="${2:-200}" timeout 100 "$bin" > "$w/$1/run.log" 2>&1 || true
}
card() { { printf '%-12s' "$1"; head -c 131060 /dev/urandom; } > "$2"; }
is() { [[ -f $2 ]] && { head -c 12 "$2" | tr -d ' \0'; echo; } || echo none; }
check() { if [[ $1 == "$2" ]]; then echo "  ok    $3"; else echo "  FAIL  $3 (got: $1)"; fail=1; fi; }
end() { kill "$server"; exit "$fail"; }

folder() {
    begin folder 1; console a
    for i in 1 2 3; do card "c$i" "$w/a/data/saves/Game $i.mcd"; done
    start a
    mkdir "$w/new"; echo "memory_cards = $w/new" > "$w/a/folders.cfg"
    start a
    check "$(ls "$cards" | grep -c mcd) $(ls "$w/new" | wc -l)" "3 3" "another, empty card folder: nothing removed, the cards brought there"
    rm -rf -- "${w:?}/new"
    start a
    check "$(ls "$cards" | grep -c mcd) $(ls "$w/new" | wc -l)" "3 3" "a card folder that has gone: the same"
    # A drive taken out (its place an empty folder, made anew), used so, and put back.
    mv "$w/new" "$w/drive"; start a; card later "$w/new/Game 1.mcd"; start a
    check "$(is . "$cards/Game 1.mcd") $(ls "$cards" | grep -c mcd)" "later 3" "a drive taken out: a card changed meanwhile is sent"
    rm -rf -- "${w:?}/new"; mv "$w/drive" "$w/new"; sleep 1.1
    start a
    check "$(is . "$cards/Game 1.mcd") $(is . "$w/new/Game 1.mcd") $(is . "$(ls "$w/new"/*.conflict-* | head -1)")" "later later c1" \
        "the drive put back, with its older card: the newer stays, the older beside it"
    rm "$w/new/Game 2.mcd"
    start a
    check "$(ls "$cards" | grep mcd | tr '\n' ' ')" "Game 1.mcd Game 3.mcd " "a card removed here goes from the cloud"
    end
}
# list N: the console's Nth list is refused (1 the one before the card, 2 the one after it)
list() {
    begin "list$1" "$((1 + $1))"; console a; console b
    A="$w/a/data/saves/Game.mcd"; B="$w/b/data/saves/Game.mcd"
    card v0 "$A"; start a; start b
    check "$(is . "$B")" v0 "list $1 refused: both start with the same card"
    card newB "$B"; echo "$1" > "$w/fail-list"
    start b
    card laterA "$w/x"; start a
    start b; start a
    check "$(is . "$A") $(is . "$B") $(is . "$cards/Game.mcd")" "newB newB newB" "list $1 refused: the newer card is the one everywhere"
    # Now both change it.
    card oneA "$A"; sleep 1.1; card twoB "$B"
    start a; start b; start a
    kept=$(for f in "$w"/[ab]/data/saves/*; do is . "$f"; done | sort -u | tr '\n' ' ')
    check "$kept" "oneA twoB " "list $1 refused: changed on both, both kept"
    end
}
drives() {
    begin drives 5; console a; console b
    other=/dev/shm/psswan-sync-$$; mkdir -p "$other"
    echo "memory_cards = $other" > "$w/b/folders.cfg"
    card v0 "$w/a/data/saves/Game.mcd"; start a; start b
    check "$(is . "$other/Game.mcd")" v0 "cards on another drive are brought there"
    rm "$w/a/data/saves/Game.mcd"; start a; start b; start b
    check "$(is . "$other/Game.mcd") $(is . "$cards/Game.mcd") $(is . "$w/b/data/sync/removed/cloud-memory-cards/Game.mcd")" \
        "none none v0" "a card removed elsewhere goes from another drive too, and is kept in removed"
    card v1 "$w/a/data/saves/Game.mcd"; start a; start b
    rm -rf -- "${cards:?}"
    start a; start b
    check "$(is . "$w/a/data/saves/Game.mcd") $(is . "$other/Game.mcd") $(is . "$cards/Game.mcd")" "v1 v1 v1" \
        "the cloud's folder emptied: no card is removed here, and they are sent again"
    rm -rf -- "${other:?}"
    end
}
panel() {
    begin panel 6; console a
    printf 'web = 1\n' >> "$w/a/frontend.cfg"; echo 'key = abcdefgh' > "$w/a/data/web.cfg"; cp "$src/ps5/CHANGELOG.txt" "$w/a/"
    mkdir -p "$w/a/games"
    for g in One Two; do python3 "$src/ps5/tools/make-test-disc.py" "$w/a/games/$g.cue" > /dev/null; done
    card v0 "$w/a/data/saves/Two_1.mcd"; start a
    echo 2 > "$w/slow"
    SWANSTATION_GAME="$w/a/games/One.cue" start a 1500 & game=$!
    sleep 4
    card newer "$cards/Two_1.mcd"; sed -i 's/^[0-9a-f]*\(\t.*Two_1.mcd\)/2222222222222222\1/' "$cards/.psswanstation-sync"
    get() { curl -s --noproxy '*' -o /dev/null -w '%{http_code}' "http://127.0.0.1:3311/download?key=abcdefgh&path=$1"; }
    check "$(get CHANGELOG.txt) $(get data/cloud.cfg) $(get data//cloud.cfg) $(get data/./cloud.cfg) $(get data/sync/removed/all-data/web.cfg) $(get data/cloud.cfg.conflict-1)" \
        "200 403 403 403 403 403" \
        "the panel gives out a file, and no secret one by any spelling"
    curl -s --noproxy '*' -X POST --data-binary "$w/a/games/Two.cue" "http://127.0.0.1:3311/api/start?key=abcdefgh" > "$w/started.txt"
    wait "$game"
    check "$(is . "$w/a/data/saves/Two_1.mcd")" newer "a game started from the panel while another runs has the newest card"
    check "$(grep -o "1 brought here\|starting .*Two" "$w/a/psswanstation-boot.log" | cut -c1-8 | tr '\n' ' ')" "1 brough starting " "(it waited for it)"
    end
}
( folder ) > "$work/1.txt" 2>&1 & p1=$!
( list 1 ) > "$work/2.txt" 2>&1 & p2=$!
( list 2 ) > "$work/3.txt" 2>&1 & p3=$!
( drives ) > "$work/4.txt" 2>&1 & p4=$!
bad=0
for p in $p1 $p2 $p3 $p4; do wait "$p" || bad=1; done
( panel ) > "$work/5.txt" 2>&1 || bad=1
cat "$work"/[1-5].txt | grep -v Terminated
[[ $bad == 0 ]] && echo "files-sync: passed" || echo "files-sync: FAILED"
exit $bad
