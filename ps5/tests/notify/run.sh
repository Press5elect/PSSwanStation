#!/bin/sh
# PSSwanStation - the console's own notifications (src/notify.cpp) on the PC, with the address and
# undefined-behaviour sanitizers, then the thread sanitizer. From Crux2's ps5/tests/notify.
# Nothing is left in the source tree.
#
# SPDX-FileCopyrightText: 2026 Press5elect
# SPDX-License-Identifier: GPL-3.0-or-later
#
#	sh run.sh
set -eu
here=$(cd "$(dirname "$0")" && pwd)
src="$here/../../src"
work=$(mktemp -d "${TMPDIR:-/tmp}/psswan-notify.XXXXXX")
trap 'rm -rf "$work"' EXIT
"${CXX:-c++}" -std=c++20 -O1 -g -Wall -Wextra -DSWANSTATION_HOST -fsanitize=address,undefined \
    -fno-sanitize-recover=all -I "$src" "$here/notify_test.cpp" "$src/notify.cpp" -o "$work/notify_test" -pthread
"${CXX:-c++}" -std=c++20 -O1 -g -Wall -Wextra -DSWANSTATION_HOST -fsanitize=thread \
    -I "$src" "$here/notify_test.cpp" "$src/notify.cpp" -o "$work/notify_test_tsan" -pthread
mkdir "$work/a" "$work/b"
"$work/notify_test" "$work/a" 2> "$work/a.log" || { cat "$work/a.log"; exit 1; }
"$work/notify_test_tsan" "$work/b" 2> "$work/b.log" || { cat "$work/b.log"; exit 1; }
echo "notify: all passed"
