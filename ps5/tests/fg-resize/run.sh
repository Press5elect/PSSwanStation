#!/usr/bin/env bash
# PSSwanStation - frame generation (optical flow, MihawkGen) through changes of the picture's size, on
# lavapipe (Mesa's software Vulkan driver): with their shaders from the kept pipeline cache they make
# the pictures they make without one, and a damaged cache file does no harm.
#   ps5/tests/fg-resize/run.sh <work folder>
# Needs g++, libvulkan-dev and mesa-vulkan-drivers; without a driver it says so and checks nothing.
# The validation layer (vulkan-validationlayers) is used when installed.
#
# SPDX-FileCopyrightText: 2026 Press5elect
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
ps5=$(cd "$here/../.." && pwd)
work=${1:?usage: run.sh <work folder>}
mkdir -p "$work"
icd=/usr/share/vulkan/icd.d/lvp_icd.json
[[ -f $icd ]] || { echo "fg-resize on the PC: NOT RUN (needs Mesa's lavapipe, $icd)"; exit 0; }
src=$ps5/third_party/ps5-framegen/src
mg=$ps5/third_party/mihawkgen
g++ -std=gnu++20 -O1 -g -w -include vulkan/vulkan.h -I "$src" -I "$mg/include" -I "$mg/src" "$here/fg_resize_test.cpp" \
	"$src/ps5_framegen.cpp" "$mg"/src/fg_*.cpp -o "$work/fg_resize_test" -lvulkan
VK_ICD_FILENAMES=$icd VK_DRIVER_FILES=$icd "$work/fg_resize_test" "$mg/model/network.fgw"
