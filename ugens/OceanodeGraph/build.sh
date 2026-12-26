#!/bin/bash
# Builds OceanodeGraph.scx (the OceanodeGraph UGen), universal (arm64 + x86_64).
#   ugens/OceanodeGraph/build.sh [path to the SuperCollider source]
# Install: copy OceanodeGraph.scx into a folder of the SuperCollider extensions
# (and of the app's data/Supercollider/Extensions/OceanodeGraph).
# Compiled like the official 3.13.0 UGens: no fused multiply-add (their MulAdd is an
# fmul then an fadd), so its copies of their control-rate code round the same.
set -e
cd "$(dirname "$0")"
SC="${1:-$HOME/Documents/SC/supercollider}"
clang++ -std=c++17 -O3 -ffp-contract=off -bundle -undefined dynamic_lookup \
    -arch arm64 -arch x86_64 -mmacosx-version-min=10.15 \
    -I"$SC/include/plugin_interface" -I"$SC/include/common" -I"$SC/common" \
    OceanodeGraph.cpp -o OceanodeGraph.scx
codesign -f -s - OceanodeGraph.scx
echo "built $(pwd)/OceanodeGraph.scx"
