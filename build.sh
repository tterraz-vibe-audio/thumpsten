#!/bin/sh
# Thumpsten - build everything from Linux.
#   ./build.sh            engine and player tests (strict options, then those of DPF), tools,
#                         plugin and standalone program for Windows (VST3, CLAP, exe; installer
#                         bin/Thumpsten-<version>-setup.exe if makensis is there) and Linux (VST3,
#                         CLAP, LV2, standalone)
#   ./build.sh tests      tests and tools only
#   ./build.sh windows    tests, tools, Windows only
#   BENCH=1 ./build.sh    also the cost of each preset (tests/bench_cpu.cpp)
# Copyright (C) 2026 Thumpsten authors - SPDX-License-Identifier: GPL-3.0-or-later
set -e
cd "$(dirname "$0")"
JOBS=${JOBS:-7}
mkdir -p build
FAST="-O3 -ffast-math -mtune=generic -msse -msse2 -mfpmath=sse"   # options DPF gives the plugin
WARN="-Wall -Wextra"

echo "== Engine and player tests, strict floating point"
g++ -O2 -std=gnu++17 $WARN -Iplugin tests/test_engine.cpp -o build/test_engine
./build/test_engine
g++ -O2 -std=gnu++17 $WARN -Iplugin tests/test_player.cpp -o build/test_player -lpthread
./build/test_player
echo "== Engine and player tests, options of the plugin (-O3 -ffast-math, C++11 like DPF)"
g++ $FAST -std=gnu++11 $WARN -Iplugin tests/test_engine.cpp -o build/test_engine_fast
./build/test_engine_fast
g++ $FAST -std=gnu++11 $WARN -Iplugin tests/test_player.cpp -o build/test_player_fast -lpthread
./build/test_player_fast

echo "== Preferences and user presets tests (in an empty temporary home)"
g++ -O2 -std=gnu++17 $WARN -Iplugin tests/test_prefs.cpp -o build/test_prefs
g++ -O2 -std=gnu++17 $WARN -Iplugin tests/test_user_presets.cpp -o build/test_user_presets
PREFS_HOME=$(mktemp -d)
for t in test_prefs test_user_presets; do
    env -u XDG_CONFIG_HOME HOME="$PREFS_HOME" ./build/$t > build/$t.log || { cat build/$t.log; exit 1; }
    tail -1 build/$t.log
done
rm -r "${PREFS_HOME:?}"

echo "== Tools"
g++ -O2 -std=gnu++17 $WARN -Iplugin tools/render.cpp -o build/render
echo "build/render (WAV), tools/analyse_kick.py (analysis)"

if [ -n "$BENCH" ]; then
    echo "== Cost of the presets"
    g++ $FAST -std=gnu++17 $WARN -Iplugin tests/bench_cpu.cpp -o build/bench_cpu
    ./build/bench_cpu
fi
[ "$1" = tests ] && exit 0

[ -d dpf/dgl ] || git clone --recursive https://github.com/DISTRHO/DPF.git dpf
# DPF version used and tested (that of the other plugins); local fixes in patches/ (applied once)
git -C dpf checkout -q 4238e1c7f0351bbe488d79f0899c540543ac7583 2>/dev/null || true
for p in patches/*.patch; do
    git -C dpf apply --reverse --check "../$p" 2>/dev/null || git -C dpf apply "../$p"
done

echo "== Windows (MinGW-w64)"
make -j"$JOBS" -C plugin BUILD_DIR_SUFFIX=-win DPF_TARGET_DIR=../bin/windows \
     CC=x86_64-w64-mingw32-gcc-posix CXX=x86_64-w64-mingw32-g++-posix AR=x86_64-w64-mingw32-ar

if command -v makensis >/dev/null 2>&1; then
    echo "== Windows installer"
    makensis -V2 installer/thumpsten.nsi
else
    echo "== Windows installer skipped (makensis not found: apt install nsis)"
fi

if [ "$1" != windows ]; then
    echo "== Linux"
    make -j"$JOBS" -C plugin BUILD_DIR_SUFFIX=-linux DPF_TARGET_DIR=../bin/linux
    make -C dpf utils/lv2_ttl_generator >/dev/null
    bash dpf/utils/generate-ttl.sh bin/linux   # LV2 description files (.ttl)
    echo "== End-to-end check (CLAP plugin in a minimal host)"
    g++ -O2 -std=gnu++17 $WARN -Iplugin tools/clap_host.cpp -o build/clap_host -ldl
    python3 tools/check_plugin.py
fi
ls bin/*
