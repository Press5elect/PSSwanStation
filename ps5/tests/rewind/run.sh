#!/bin/sh
# PSSwanStation - builds and runs the rewind test on a PC (src/rewind.cpp).
#
# SPDX-FileCopyrightText: 2026 Press5elect
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
here=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/psswan-rewind.XXXXXX")
trap 'rm -rf "$work"' EXIT
"${CXX:-c++}" -std=c++20 -Wall -Wextra -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all \
    "$here/test.cpp" "$here/../../src/rewind.cpp" -o "$work/rewind_test"
"$work/rewind_test"
