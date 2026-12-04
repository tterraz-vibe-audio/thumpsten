#!/bin/sh
# Thumpsten - mobile version: one HTML page (bin/web/thumpsten.html) holding the engine of the plugin, compiled
# to WebAssembly, and a touch interface.  Opened by the browser of a phone, a tablet or a computer.
# The compiler (wasi-sdk, 190 MB) is fetched in build/wasi the first time.
# Copyright (C) 2026 Thumpsten authors - SPDX-License-Identifier: GPL-3.0-or-later
set -e
cd "$(dirname "$0")/.."
SDK=wasi-sdk-34.0-x86_64-linux
SUM=b761e3a0721dbae9c09a0059e5fdb2bf917d1b4a8a7b430fb3b5aafb0984b2c4
mkdir -p build/wasi bin/web
if [ ! -d build/wasi/$SDK ]; then
    curl -sSfL -o build/wasi/sdk.tar.gz https://github.com/WebAssembly/wasi-sdk/releases/download/wasi-sdk-34/$SDK.tar.gz
    echo "$SUM  build/wasi/sdk.tar.gz" | sha256sum -c -
    tar xzf build/wasi/sdk.tar.gz -C build/wasi
    rm build/wasi/sdk.tar.gz
fi
build/wasi/$SDK/bin/wasm32-wasip1-clang++ -O3 -ffast-math -std=gnu++17 -fno-exceptions -Wall -Wextra -Wno-unused-variable \
    -Iplugin -mexec-model=reactor -ffunction-sections -Wl,--gc-sections -Wl,--strip-all -Wl,-z,stack-size=1048576 \
    web/engine.cpp -o build/wasi/engine.wasm
python3 - <<'PY'
import base64
read = lambda path: open(path, encoding="utf-8").read().strip()
page = read("web/page.html").replace("@STYLE@", read("web/style.css")).replace("@APP@", read("web/app.js"))
page = page.replace("@WASM@", base64.b64encode(open("build/wasi/engine.wasm", "rb").read()).decode())
open("bin/web/thumpsten.html", "w", encoding="utf-8").write(page + "\n")
PY
if command -v node >/dev/null 2>&1; then node web/check.mjs; fi
ls -l bin/web/thumpsten.html
