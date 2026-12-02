#!/bin/sh
# Thumpsten - build from Linux.
#   ./build.sh            engine tests (strict options, then those of DPF), tools
#   BENCH=1 ./build.sh    also the cost of each preset (tests/bench_cpu.cpp)
# Step 1: engine only; the plugin (DPF, VST3/CLAP/LV2, installer) comes at step 2.
# Copyright (C) 2026 Thumpsten authors - SPDX-License-Identifier: GPL-3.0-or-later
set -e
cd "$(dirname "$0")"
mkdir -p build
FAST="-O3 -ffast-math -mtune=generic -msse -msse2 -mfpmath=sse"   # options DPF gives the plugin
WARN="-Wall -Wextra"

echo "== Engine tests, strict floating point"
g++ -O2 -std=gnu++17 $WARN -Iplugin tests/test_engine.cpp -o build/test_engine
./build/test_engine
echo "== Engine tests, options of the plugin (-O3 -ffast-math)"
g++ $FAST -std=gnu++17 $WARN -Iplugin tests/test_engine.cpp -o build/test_engine_fast
./build/test_engine_fast

echo "== Tools"
g++ -O2 -std=gnu++17 $WARN -Iplugin tools/render.cpp -o build/render
echo "build/render (WAV), tools/analyse_kick.py (analysis)"

if [ -n "$BENCH" ]; then
    echo "== Cost of the presets"
    g++ $FAST -std=gnu++17 $WARN -Iplugin tests/bench_cpu.cpp -o build/bench_cpu
    ./build/bench_cpu
fi
