#!/usr/bin/env bash
# PSSwanStation - files on an SMB share (src/smb.cpp) against a real Samba
# server on this PC: a file read every way a game is (smb::selfTest), then
# written: new, replaced (the old file moved aside, removed only once the new
# one is in place), a ".old" left by a run cut off put back, and a rename the
# server refuses leaving the file that was there (build 29 deleted it first).
#
#   ps5/tests/smb/run.sh
#
# Needs root, Samba's smbd (apt-get install samba) and the PC build. Skipped
# without smbd. Starts its own smbd on port 445 and stops it.
#
# SPDX-FileCopyrightText: 2026 Press5elect
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
ps5=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
src=$(cd -- "$ps5/.." && pwd)
command -v smbd >/dev/null || { echo "smb: skipped (no smbd)"; exit 0; }
cmake --build "$src/build-host" --target swanstation >/dev/null
work=$(mktemp -d)
mkdir -p "$work/share" "$work/root" "$work/state" "$work/run/ncalrpc" /run/samba/ncalrpc
chmod 777 "$work/share"
cleanup() { pkill -f "smbd -D -s $work/smb.conf" 2>/dev/null || true; sleep 0.5; rm -rf -- "${work:?}"; }
trap cleanup EXIT
head -c 3000000 /dev/urandom > "$work/share/blob.bin"
cp -- "$work/share/blob.bin" "$work/local.bin"
cat > "$work/smb.conf" <<CONF
[global]
  server role = standalone server
  map to guest = Bad User
  guest account = root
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
[test]
  path = $work/share
  read only = no
  guest ok = yes
  force user = root
CONF
smbd -D -s "$work/smb.conf"
for _ in 1 2 3 4 5 6 7 8 9 10; do (exec 3<>/dev/tcp/127.0.0.1/445) 2>/dev/null && break; sleep 0.5; done
printf 'path = 127.0.0.1/test\nuser = guest\npassword = \n' > "$work/root/network.cfg"
out=$(SWANSTATION_NET_TEST_WRITE=1 SWANSTATION_ROOT="$work/root" \
    SWANSTATION_NET_TEST="smb://127.0.0.1/test/blob.bin|$work/local.bin" timeout 120 "$src/build-host/swanstation" 2>&1) && status=0 || status=$?
grep "net-test" <<< "$out"
left=$(ls "$work/share" | grep -v '^blob.bin$' || true)
[[ -z $left ]] || { echo "smb: left on the share: $left"; status=1; }
[[ $status == 0 ]] && echo "smb: passed" || echo "smb: FAILED"
exit $status
