#!/usr/bin/env bash
# PSSwanStation - frame generation's still guard (fg_blend.frag) on the PC, on lavapipe (Mesa's
# software Vulkan driver): the shader run on made pictures and movements, with the guard on and off.
#   ps5/tests/fg-still/run.sh <work folder>
# Needs g++, libvulkan-dev, glslangValidator and mesa-vulkan-drivers; without a driver it says so
# and checks nothing. The validation layer (vulkan-validationlayers) is used when installed.
#
# SPDX-FileCopyrightText: 2026 Press5elect
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
ps5=$(cd "$here/../.." && pwd)
work=${1:?usage: run.sh <work folder>}
mkdir -p "$work"
icd=/usr/share/vulkan/icd.d/lvp_icd.json
[[ -f $icd ]] || { echo "fg-still on the PC: NOT RUN (needs Mesa's lavapipe, $icd)"; exit 0; }
glslangValidator -V --quiet -o "$work/fsr_vertex.spv" "$ps5/shaders/fsr_vertex.vert"
glslangValidator -V --quiet -o "$work/fg_blend.spv" "$ps5/shaders/fg_blend.frag"
g++ -std=gnu++20 -O1 -g -Wall "$here/fg_still_test.cpp" -o "$work/fg_still_test" -lvulkan
VK_ICD_FILENAMES=$icd VK_DRIVER_FILES=$icd "$work/fg_still_test" "$work/"
