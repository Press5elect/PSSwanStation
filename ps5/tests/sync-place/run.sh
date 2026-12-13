#!/usr/bin/env bash
# PSSwanStation - the memory cards kept on a share (src/netfiles.cpp) when the
# share's folder changes, against a real Samba server on this PC.
#
#   ps5/tests/sync-place/run.sh
#
# A card here is kept on the share's folder A (a start of the title). Then
# network.cfg names folder B, empty, and the title starts again. The card must
# stay on this console and be sent to B; nothing may go to data/sync/removed.
# Before build 30, what the console remembered of A was taken for B, and every
# card unchanged since looked removed from the share: each went to
# data/sync/removed. Needs root, Samba's smbd (apt-get install samba) and the
# PC build. Then the share's folder refused for a start (no permission): the
# sync stops, the card stays. Skipped without smbd. Starts its own smbd on port 445 and stops it.
#
# SPDX-FileCopyrightText: 2026 Press5elect
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
ps5=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
src=$(cd -- "$ps5/.." && pwd)
command -v smbd >/dev/null || { echo "sync-place: skipped (no smbd)"; exit 0; }
cmake --build "$src/build-host" --target swanstation >/dev/null
work=${KEEP:-$(mktemp -d)}
mkdir -p "$work/share/A" "$work/share/B" "$work/root" "$work/state" "$work/run/ncalrpc" /run/samba/ncalrpc
chmod 755 "$work"; chmod -R 777 "$work/share"
cleanup() { pkill -f "smbd -D -s $work/smb.conf" 2>/dev/null || true; sleep 0.5; [[ -n ${KEEP:-} ]] || rm -rf -- "${work:?}"; }
trap cleanup EXIT
fail=0
check() { if [[ $2 == 1 ]]; then echo "  ok    $1"; else echo "  FAIL  $1"; fail=1; fi; }
cat > "$work/smb.conf" <<CONF
[global]
  server role = standalone server
  map to guest = Bad User
  guest account = nobody
  smb ports = 445
  lock directory = $work/state
  state directory = $work/state
  cache directory = $work/state
  private dir = $work/state
  pid directory = $work/run
  ncalrpc dir = $work/run/ncalrpc
  log file = $work/state/log.%m
  disable netbios = yes
  server min protocol = SMB2
  store dos attributes = no
  ea support = no
  map archive = no
  create mask = 0777
  directory mask = 0777
[test]
  path = $work/share
  read only = no
  guest ok = yes
  force user = nobody
CONF
smbd -D -s "$work/smb.conf"
for _ in 1 2 3 4 5 6 7 8 9 10; do (exec 3<>/dev/tcp/127.0.0.1/445) 2>/dev/null && break; sleep 0.5; done

root="$work/root"
printf 'splash = 0\nseen_build = 1000000\nupdate_check = 0\ncovers = 0\ncards_on_share = 1\n' > "$root/frontend.cfg"
start() # FOLDER
{
    printf 'user = guest\npassword = \nfiles = 127.0.0.1/test/%s\n' "$1" > "$root/network.cfg"
    SWANSTATION_FRAME_CLOCK=1 SWANSTATION_ROOT="$root" SWANSTATION_FRAMES=600 timeout 120 \
        "$src/build-host/swanstation" > "$work/run-$1.log" 2>&1 || true
    cp -- "$root/psswanstation-boot.log" "$work/boot-$1.log"
}
# The cards' folder (Settings, Folders, as it is at first).
cards="$root/data/saves"
mkdir -p "$cards"
head -c 131072 /dev/urandom > "$cards/Card Test.mcd"
start A
grep -h "files: " "$work/boot-A.log" || true
check "the card is sent to folder A" "$([[ -f "$work/share/A/memory cards/Card Test.mcd" ]] && echo 1 || echo 0)"
start B
grep -h "files: " "$work/boot-B.log" || true
check "the card stays on this console" "$([[ -f "$cards/Card Test.mcd" ]] && echo 1 || echo 0)"
check "nothing goes to data/sync/removed" "$([[ -z $(find "$root" -path "*sync/removed*" -type f) ]] && echo 1 || echo 0)"
check "the card is sent to folder B" "$([[ -f "$work/share/B/memory cards/Card Test.mcd" ]] && echo 1 || echo 0)"
# What an older build remembered has no "#where" line: it is taken as it is
# (starting again there would make every changed card a conflict).
sed -i '1{/^#where/d}' "$root/data/sync/memory-cards.state"
start B
check "an older build's state file is kept, not started again" \
    "$( ! grep -q "started again" "$work/boot-B.log" && grep -q "nothing had changed" "$work/boot-B.log" && echo 1 || echo 0)"
check "and has the place once written again" "$(head -1 "$root/data/sync/memory-cards.state" | grep -q '^#where' && echo 1 || echo 0)"
# A folder the share refuses to list (no permission) is not an empty one:
# the sync stops there. Before build 30 the card, unchanged since it was
# sent, looked removed from the share and went to data/sync/removed.
chmod 000 "$work/share/B/memory cards"
start B
chmod 777 "$work/share/B/memory cards"
grep -h "files: \|cannot list" "$work/boot-B.log" || true
check "a folder that cannot be listed stops the sync" "$(grep -q "could not be listed" "$work/boot-B.log" && echo 1 || echo 0)"
check "and the card stays on this console" "$([[ -f "$cards/Card Test.mcd" ]] && echo 1 || echo 0)"
check "and nothing goes to data/sync/removed" "$([[ -z $(find "$root" -path "*sync/removed*" -type f) ]] && echo 1 || echo 0)"
# Two consoles, each with its own change to the card: the one changed last is
# kept, the other beside it as .conflict-<date> on this console.
root2="$work/root2"
mkdir -p "$root2/data/saves"
cp -- "$root/frontend.cfg" "$root2/"
SWANSTATION_ROOT="$root2" SWANSTATION_FRAMES=30 timeout 60 "$src/build-host/swanstation" >/dev/null 2>&1 || true
printf 'user = guest\npassword = \nfiles = 127.0.0.1/test/B\n' > "$root2/network.cfg"
SWANSTATION_FRAME_CLOCK=1 SWANSTATION_ROOT="$root2" SWANSTATION_FRAMES=600 timeout 120 "$src/build-host/swanstation" >/dev/null 2>&1 || true
head -c 131072 /dev/urandom > "$root2/data/saves/Card Test.mcd"
touch -d '-1 hour' "$root2/data/saves/Card Test.mcd"
SWANSTATION_FRAME_CLOCK=1 SWANSTATION_ROOT="$root2" SWANSTATION_FRAMES=600 timeout 120 "$src/build-host/swanstation" >/dev/null 2>&1 || true
head -c 131072 /dev/urandom > "$cards/Card Test.mcd"
start B
grep -h "files: " "$work/boot-B.log" || true
check "a card changed on both: this console's, changed last, is on the share" \
    "$(cmp -s "$cards/Card Test.mcd" "$work/share/B/memory cards/Card Test.mcd" && echo 1 || echo 0)"
check "and the other console's is kept beside it here" \
    "$(ls "$cards" | grep -q '^Card Test.mcd.conflict-' && cmp -s "$root2/data/saves/Card Test.mcd" "$cards"/Card\ Test.mcd.conflict-* && echo 1 || echo 0)"
# Sync Now while a game runs waits for the game to close (its card is open),
# and then everything is brought up to date, not only what a game changes.
mkdir -p "$root/games"
python3 "$ps5/tools/make-test-disc.py" "$root/games/Choice Test (Europe).cue" --serial SLES-01208 --colour 205030 >/dev/null
SWANSTATION_SYNC_NOW_AT=120 SWANSTATION_FRAME_CLOCK=1 SWANSTATION_ROOT="$root" SWANSTATION_FRAMES=400 \
    SWANSTATION_GAME="$root/games/Choice Test (Europe).cue" timeout 120 "$src/build-host/swanstation" > "$work/run-game.log" 2>&1 || true
grep -h "files: " "$root/psswanstation-boot.log" || true
check "Sync Now in a game waits for it to close" "$(grep -q "asked for while a game runs: done when it closes" "$root/psswanstation-boot.log" && ! grep -q "(asked for)" "$root/psswanstation-boot.log" && echo 1 || echo 0)"
check "and everything is brought up to date when it closes" "$(grep -q "(asked for while the game ran)" "$root/psswanstation-boot.log" && echo 1 || echo 0)"
[[ $fail == 0 ]] && echo "sync-place: passed"
exit $fail
