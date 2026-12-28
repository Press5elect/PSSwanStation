#!/usr/bin/env bash
# PSSwanStation - which firmware versions the two helpers (sandbox-elevator.elf,
# notify-relay.elf) start on: their start-up code, run here for each version.
#
#   ps5/tests/helpers/run.sh [CRT1.O]     (default: ps5/tools/helper-sdk.sh's)
#
# SPDX-FileCopyrightText: 2026 Press5elect
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
crt=${1:-$(bash "$here/../../tools/helper-sdk.sh")/target/lib/crt1.o}
work=$(mktemp -d "${TMPDIR:-/tmp}/psswan-helpers.XXXXXX")
trap 'rm -rf -- "${work:?}"' EXIT
objcopy --weaken-symbol=__crt_syscall --redefine-sym _start=payload_start "$crt" "$work/crt1.o"
"${CC:-cc}" -std=gnu11 -O1 -g -Wall -Wextra -no-pie "$here/test.c" "$work/crt1.o" -o "$work/helpers_test"
"$work/helpers_test"
