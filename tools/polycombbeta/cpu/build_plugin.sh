#!/bin/bash
# The scratch OceanodeAnalog builds of the evaluation (arm64 only, never installed):
#   build_plugin.sh  ->  $CPUEVAL_DIR/plugC/{orig,hoist}/OceanodeAnalog.scx
# orig: the repo's OceanodeAnalog.cpp as it is (renders identical to the installed plugin); hoist: with hoist.patch
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; R="$(cd "$HERE/../../.." && pwd)"
OUT="${CPUEVAL_DIR:-/private/tmp/claude-501/s/082639364471/scratchpad/cpueval}/plugC"; SC="${SC_SRC:-$HOME/Documents/SC/supercollider}"
mkdir -p "$OUT/orig" "$OUT/hoist"
cp "$R/ugens/OceanodeAnalog/OceanodeAnalog.cpp" "$OUT/orig.cpp"; cp "$OUT/orig.cpp" "$OUT/hoist.cpp"
patch "$OUT/hoist.cpp" < "$HERE/hoist.patch"
for v in orig hoist; do
  clang++ -std=c++17 -O3 -bundle -undefined dynamic_lookup -arch arm64 -mmacosx-version-min=10.15 \
    -I"$SC/include/plugin_interface" -I"$SC/include/common" -I"$SC/common" "$OUT/$v.cpp" -o "$OUT/$v/OceanodeAnalog.scx"
  codesign -f -s - "$OUT/$v/OceanodeAnalog.scx"
done
