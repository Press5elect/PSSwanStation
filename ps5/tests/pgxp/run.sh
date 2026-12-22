#!/bin/bash
# PGXP's arithmetic against the CPU's. Needs a C++ compiler only.
#
# SPDX-FileCopyrightText: 2026 Press5elect
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
out=${OUT:-$(mktemp -d)}
mkdir -p "$out"
"${CXX:-g++}" -std=c++17 -O1 $CXXFLAGS -I"$root/src" -I"$root/src/core" -I"$root/dep" -o "$out/pgxp" "$here/pgxp.cpp"
"$out/pgxp"
