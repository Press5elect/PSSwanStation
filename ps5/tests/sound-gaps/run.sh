#!/bin/sh
# What is heard where a game's sound breaks off (ps5/src/audio.cpp); see test.cpp.
# AUDIO= another audio.cpp to measure.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
src=$here/../../src
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
${CXX:-c++} -std=c++20 -O2 ${CXXFLAGS:-} -DSWANSTATION_HOST -I"$src" -o "$work/test" "$here/test.cpp" "${AUDIO:-$src/audio.cpp}"
"$work/test"
