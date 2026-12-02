#!/usr/bin/env python3
"""Thumpsten - end-to-end check of the Linux plugin (run by build.sh): the CLAP plugin, loaded by
build/clap_host, plays the kick of build/render (to 1e-6: -ffast-math in the plugin), in both modes,
live from the start and from the cache.
Copyright (C) 2026 Thumpsten authors - SPDX-License-Identifier: GPL-3.0-or-later"""
import os
import subprocess
import sys
import tempfile

import numpy as np

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HOST = os.path.join(HERE, "build", "clap_host")
RENDER = os.path.join(HERE, "build", "render")
PLUGIN = os.path.join(HERE, "bin", "linux", "thumpsten.clap")
LATENCY = 57   # 48 kHz


def read(path):
    with open(path, "rb") as f:
        return np.frombuffer(f.read()[44:], dtype="<f4").astype(float)


def main():
    failures = 0
    with tempfile.TemporaryDirectory() as d:
        ref = os.path.join(d, "ref.wav")
        subprocess.run([RENDER, "-p", "Euphoric", ref], check=True, stdout=subprocess.DEVNULL)
        r = read(ref)
        euphoric = ["shape1=1", "drive1=18", "pitch_time=18", "pitch_curve=85", "hold=160", "decay=300", "peak_freq1=110",
                    "peak_gain1=4", "shape2=1", "drive2=9", "peak_freq2=1200", "peak_gain2=-6",
                    "peak_q2=1.2", "high_cut2=12000", "glide=-1"]
        for mode in ("0", "1"):
            out = os.path.join(d, "host.wav")
            # first note live (not rendered yet), the second from the cache (100 ms to render)
            subprocess.run([HOST, PLUGIN, out, "-t", "1400", "mode=" + mode, *euphoric, "-n", "29@20",
                            "-o", "29@300", "-w", "100", "-n", "29@700", "-o", "29@1000"],
                           check=True, stdout=subprocess.DEVNULL)
            h = read(out)
            for name, at in (("live", 960), ("cache", 33600)):
                seg = h[at + LATENCY:at + LATENCY + len(r)]
                err = np.max(np.abs(seg - r[:len(seg)]))
                ok = err < 1e-6
                failures += 0 if ok else 1
                print("mode %s, %s: largest gap to render %.1e %s" % (mode, name, err, "" if ok else "FAIL"))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
