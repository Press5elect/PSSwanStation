#!/usr/bin/env bash
# PSSwanStation - the payload SDK the two helpers are built with (sandbox-elevator.elf,
# notify-relay.elf): PS5_PAYLOAD_SDK with its start-up code (crt1.o) made from the same
# revision's source and ps5/patches/PS5_PayloadSDK, which knows firmware up to 14.42. The one
# the SDK installs ready made ends a payload before main() on a firmware newer than 14.10.
# The title itself keeps the SDK as it is: it has its own start-up code (ps5/runtime).
#
#   PS5_PAYLOAD_SDK=... ps5/tools/helper-sdk.sh [FOLDER]    makes FOLDER (build-ps5/helper-sdk)
#                                                           once a revision; prints its path
#
# The source comes from ../PS5_PayloadSDK (PS5_PAYLOAD_SDK_FORK), the clone PS5_Vulkan installs
# the SDK from. After OGBox's ps5/tools/build-payload-sdk.sh.
#
# SPDX-FileCopyrightText: 2026 Press5elect
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
ps5=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
src=$(cd -- "$ps5/.." && pwd)
sdk=${PS5_PAYLOAD_SDK:-$src/../PS5_Vulkan/.deps/native/ps5-payload-sdk}
fork=${PS5_PAYLOAD_SDK_FORK:-$src/../PS5_PayloadSDK}
out=${1:-$src/build-ps5/helper-sdk}
patch="$ps5/patches/PS5_PayloadSDK/0001-crt-firmware-14.patch"
revision=$(cat "$ps5/patches/PS5_PayloadSDK/BASE")
installed=$(cat "$sdk/.ps5-sdk-revision" 2>/dev/null || echo none)
[[ $installed == "$revision" ]] || {
    echo "helper-sdk.sh: $sdk is the SDK at $installed, the patch is for $revision" >&2
    exit 2
}
stamp="$revision $(cat "$patch" "${BASH_SOURCE[0]}" | sha256sum | cut -d' ' -f1)"
if [[ ! -f $out/.helper-sdk || $(<"$out/.helper-sdk") != "$stamp" ]]; then
    git -C "$fork" cat-file -e "$revision^{commit}" 2>/dev/null || {
        echo "helper-sdk.sh: $fork (PS5_PAYLOAD_SDK_FORK) does not have $revision" >&2
        exit 2
    }
    [[ ! -e $out || -f $out/.helper-sdk ]] || { echo "helper-sdk.sh: $out is something else" >&2; exit 2; }
    work=$(mktemp -d)
    trap 'rm -rf -- "${work:?}"' EXIT
    git -C "$fork" archive "$revision" crt | tar -x -C "$work"
    patch -s -p1 -d "$work" < "$patch"
    : > "$work/Makefile.inc"    # (it only looks for LLVM, which is named here)
    make -s -C "$work/crt" crt1.o CC="$sdk/bin/clang" LD="$sdk/bin/ld.lld" >&2
    rm -rf -- "${out:?}"
    mkdir -p "$(dirname -- "$out")"
    cp -a -- "$sdk" "$out"
    install -m 0644 "$work/crt/crt1.o" "$out/target/lib/crt1.o"
    printf '%s\n' "$stamp" > "$out/.helper-sdk"
fi
echo "$out"
