#!/usr/bin/env python3
"""Thumpsten - end-to-end check of the Linux plugin (run by build.sh): the CLAP plugin, loaded by
build/clap_host, plays the kick of build/render (to 1e-6: -ffast-math in the plugin), in both modes,
live from the start and from the cache; the same with a punch from a WAV file, given through the
state of the project; elements muted: heard when the interface asks, ignored in a project; PLAY: the kicks of the same notes
sent on the beats, at the tempo of the user or of the host.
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
        # the plugin starts on the first preset (Kick): the base values of the presets first (render -l)
        listing = subprocess.run([RENDER, "-l"], check=True, capture_output=True, text=True).stdout
        base = [f[0] + "=" + f[3] for f in (l.split() for l in listing.split("Shapes:")[0].splitlines()[1:])
                if f[0] not in ("mode", "sustain", "legato", "portamento", "bend")]   # the way of playing
        euphoric = base + ["shape1=1", "drive1=18", "pitch_time=18", "pitch_curve=85", "hold=160", "decay=300", "peak_freq1=110",
                    "peak_gain1=4", "shape2=1", "drive2=16", "peak_freq2=1200", "peak_gain2=-6",
                    "peak_q2=1.2", "high_cut2=12000", "glide=-1", "punch_level=-4", "punch_wave=4", "punch_route=1",
                    "punch_decay=150"]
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
        # punch from a WAV file: the kick rendered above, as the sample
        subprocess.run([RENDER, "-w", ref, "punch_level=-3", "punch_decay=200", os.path.join(d, "punch.wav")],
                       check=True, stdout=subprocess.DEVNULL)
        r = read(os.path.join(d, "punch.wav"))
        out = os.path.join(d, "host.wav")
        subprocess.run([HOST, PLUGIN, out, "-t", "1400", "-p", ref, "punch_source=1", "punch_level=-3", "punch_decay=200",
                        "-n", "29@20", "-w", "100", "-n", "29@700"], check=True, stdout=subprocess.DEVNULL)
        h = read(out)
        for name, at in (("live", 960), ("cache", 33600)):
            seg = h[at + LATENCY:at + LATENCY + len(r)]
            err = np.max(np.abs(seg - r[:len(seg)]))
            ok = err < 1e-6
            failures += 0 if ok else 1
            print("punch from a WAV file, %s: largest gap to render %.1e %s" % (name, err, "" if ok else "FAIL"))
        # elements muted: "!" (the interface) is followed, a project is not
        whole, body = os.path.join(d, "whole.wav"), os.path.join(d, "body.wav")
        subprocess.run([RENDER, whole], check=True, stdout=subprocess.DEVNULL)
        subprocess.run([RENDER, "-m", "20000000", body], check=True, stdout=subprocess.DEVNULL)
        for text, ref in (("!20000000", body), ("20000000", whole)):
            r = read(ref)
            subprocess.run([HOST, PLUGIN, out, "-t", "700", "-m", text, "-n", "29@20"], check=True, stdout=subprocess.DEVNULL)
            seg = read(out)[960 + LATENCY:960 + LATENCY + len(r)]
            err = np.max(np.abs(seg - r[:len(seg)]))
            ok = err < 1e-6
            failures += 0 if ok else 1
            print("mutes %s: largest gap to render %.1e %s" % (text, err, "" if ok else "FAIL"))
        # pitch wheel (Live, key held): as much as Bend, at a block start (640 ms: 120 blocks of 256)
        wheel = os.path.join(d, "wheel.wav")
        for value, st in (("16383", "12"), ("0", "-12"), ("8192", "0")):
            for path, a in ((out, ["-x", value + "@640"]), (wheel, ["bend=%s@640" % st])):
                subprocess.run([HOST, PLUGIN, path, "-t", "1500", "mode=1", "sustain=1", "-n", "29@20", *a], check=True, stdout=subprocess.DEVNULL)
            err = np.max(np.abs(read(out) - read(wheel)))
            ok = err < 1e-6
            failures += 0 if ok else 1
            print("pitch wheel at %s: largest gap to Bend %s st %.1e %s" % (value, st, err, "" if ok else "FAIL"))
        # PLAY: its own tempo, the host stopped, the host playing (from the middle of a beat), a project
        notes = os.path.join(d, "notes.wav")
        for name, args, first, beat in (("own tempo", ["tempo=120"], 0, 500), ("host stopped", ["-T", "150"], 0, 400),
                                        ("host playing", ["-T", "120@6.5"], 250, 500),
                                        ("from a project", None, None, 0)):
            loop = ["-l", "!29", *args] if args is not None else ["-l", "29"]
            on = [a for t in range(first, 1900, beat) for a in ("-n", "29@%d" % t)] if beat else []
            for path, a in ((out, loop), (notes, on)):
                subprocess.run([HOST, PLUGIN, path, "-t", "2000", *a], check=True, stdout=subprocess.DEVNULL)
            err = np.max(np.abs(read(out) - read(notes)))
            ok = err < 1e-6
            failures += 0 if ok else 1
            print("PLAY, %s: largest gap to the notes %.1e %s" % (name, err, "" if ok else "FAIL"))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
