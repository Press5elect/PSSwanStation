#!/usr/bin/env bash
# PSSwanStation: a LibCrypt game's .sbi made from its magic word (src/libcrypt_sbi.cpp),
# with the sanitizers. SBI_DIR=<folder of <magic word>.sbi files> also compares the
# sectors with real ones (kept outside the repository).
# SPDX-FileCopyrightText: 2026 Press5elect
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
out=$(mktemp -d)
trap 'rm -rf -- "${out:?}"' EXIT
src="$here/../../src"
cat > "$out/fe.h" <<'H'
#pragma once
namespace fe::diag { void mark(const char *, ...); }
H
${CXX:-g++} -std=c++17 -O1 -g -Wall -Wextra -fsanitize=address,undefined -I"$out" -I"$src" \
    "$here/test.cpp" "$src/libcrypt_sbi.cpp" -o "$out/test"
"$out/test"
