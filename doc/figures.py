#!/usr/bin/env python3
"""Thumpsten - figures of the user manuals (doc/manuel.tex, doc/manual.tex).

python3 doc/figures.py  ->  doc/fig_*.pdf (French) and doc/fig_*_en.pdf (English)

Kicks: the engine of the plugin itself, through build/render (built by ../build.sh tests);
pitch fall and envelope: the formulas of plugin/KickEngine.hpp, written again here in NumPy.
Copyright (C) 2026 Thumpsten authors - SPDX-License-Identifier: GPL-3.0-or-later
"""
import os
import subprocess
import tempfile

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
RENDER = os.path.join(ROOT, "build", "render")
ORANGE, DARK, BLUE, GREY, RUST = "#d66018", "#2a2a30", "#2f6fc0", "#8c8c96", "#8a3a10"
plt.rcParams.update({"font.size": 9, "axes.grid": True, "grid.alpha": 0.3, "axes.spines.top": False,
                     "axes.spines.right": False, "legend.frameon": False, "figure.dpi": 150})
FS = 48000.0
F1 = 440.0 * 2.0 ** ((29 - 69) / 12.0)
LANG = "fr"

TEXT = {
    "time_ms": ("temps (ms)", "time (ms)"),
    "amplitude": ("amplitude", "amplitude"),
    "pitch": ("hauteur (Hz)", "pitch (Hz)"),
    "wave": ("forme d'onde", "waveform"),
    "osc": ("hauteur de l'oscillateur", "pitch of the oscillator"),
    "head": ("tête (pré-rendue en Live)", "head (pre-rendered in Live)"),
    "tail": ("queue", "tail"),
    "kick_title": ("Euphoric à F1 (43,65 Hz), 48 kHz", "Euphoric at F1 (43.65 Hz), 48 kHz"),
    "pitch_title": ("Chute de hauteur : Start 2,5 kHz, Time 18 ms, note F1",
                    "Pitch fall: Start 2.5 kHz, Time 18 ms, note F1"),
    "curve": ("Curve %d %%", "Curve %d %%"),
    "env_title": ("Enveloppe d'amplitude (Attack 20 ms, Hold 150 ms, Decay 300 ms, Length 450 ms, Fade 10 ms)",
                  "Amplitude envelope (Attack 20 ms, Hold 150 ms, Decay 300 ms, Length 450 ms, Fade 10 ms)"),
    "level": ("niveau", "level"),
    "punch_alone": ("punch seul (OUT, sinus, 2 kHz → 150 Hz en 6 ms, Decay 40 ms, Level −6 dB)",
                    "punch alone (OUT, sine, 2 kHz → 150 Hz in 6 ms, Decay 40 ms, Level −6 dB)"),
    "kick_nopunch": ("Euphoric sans punch", "Euphoric without punch"),
    "kick_pre": ("Euphoric, punch dans S1 (Level −6 dB)", "Euphoric, punch into S1 (Level −6 dB)"),
    "kick_post": ("Euphoric, punch dans OUT (Level −6 dB)", "Euphoric, punch into OUT (Level −6 dB)"),
    "spec_title": ("Spectre de la queue (150 à 350 ms), note F1", "Spectrum of the tail (150 to 350 ms), note F1"),
    "frequency": ("fréquence (Hz)", "frequency (Hz)"),
    "db": ("dB (0 au maximum)", "dB (0 at the highest)"),
}


def T(key):
    return TEXT[key][0 if LANG == "fr" else 1]


def save(fig, name):
    path = os.path.join(HERE, name + ("" if LANG == "fr" else "_en") + ".pdf")
    fig.savefig(path, bbox_inches="tight")
    plt.close(fig)
    print(path)


def render(args, live=False):
    """Kick of the engine (latency removed), and the start of the live tail (s) if live."""
    with tempfile.TemporaryDirectory() as d:
        out = os.path.join(d, "k.wav")
        extra = ["-s", "1"] if live else []
        r = subprocess.run([RENDER, "-r", str(int(FS)), "-n", "29", *extra, *args, out],
                           check=True, capture_output=True, text=True)
        with open(out, "rb") as f:
            x = np.frombuffer(f.read()[44:], dtype="<f4").astype(float)
    tail = None
    for line in r.stdout.splitlines():
        if line.startswith("tail live from"):
            tail = float(line.split()[3]) * 1e-3
    return x, tail


def pitch(t, start, note, tau, curve):
    """plugin/KickEngine.hpp, oscillatorFrequency."""
    g = np.exp(-t / tau)
    lin = np.log(note + (start - note) * g)
    log = np.log(note) + g * np.log(start / note)
    return np.exp((1.0 - curve) * lin + curve * log)


def fig_kick():
    x, tail = render(["-p", "Euphoric"], live=True)
    x = x[:int(0.45 * FS)]
    t = np.arange(len(x)) / FS * 1e3
    fig, ax = plt.subplots(figsize=(7.2, 2.8))
    ax.plot(t, x, color=ORANGE, lw=0.6, label=T("wave"))
    ax.set_xlabel(T("time_ms"))
    ax.set_ylabel(T("amplitude"))
    ax.set_ylim(-1.15, 1.35)
    ax.set_xlim(0, 450)
    ax.axvline(tail * 1e3, color=DARK, ls="--", lw=0.8)
    ax.text(tail * 1e3 * 0.5, 1.2, T("head"), ha="center", fontsize=8, color=DARK)
    ax.text(tail * 1e3 + (450 - tail * 1e3) * 0.5, 1.2, T("tail"), ha="center", fontsize=8, color=DARK)
    ax2 = ax.twinx()
    tt = t * 1e-3
    ax2.plot(t, pitch(tt, 2500.0, F1, 0.018, 0.85), color=BLUE, lw=1.2, label=T("osc"))
    ax2.set_yscale("log")
    ax2.set_ylim(30, 4000)
    ax2.set_ylabel(T("pitch"), color=BLUE)
    ax2.grid(False)
    ax2.spines["right"].set_visible(True)
    ax.set_title(T("kick_title"), fontsize=9)
    h1, l1 = ax.get_legend_handles_labels()
    h2, l2 = ax2.get_legend_handles_labels()
    ax.legend(h1 + h2, l1 + l2, loc="upper center", bbox_to_anchor=(0.5, -0.2), ncol=2, fontsize=8)
    save(fig, "fig_kick")


def fig_pitch():
    t = np.linspace(0, 0.15, 2000)
    fig, ax = plt.subplots(figsize=(6.0, 2.6))
    for c, col in ((0, GREY), (60, ORANGE), (100, RUST)):
        ax.plot(t * 1e3, pitch(t, 2500.0, F1, 0.018, c / 100.0), color=col, lw=1.4, label=T("curve") % c)
    ax.set_yscale("log")
    ax.set_xlabel(T("time_ms"))
    ax.set_ylabel(T("pitch"))
    ax.set_title(T("pitch_title"), fontsize=9)
    ax.legend()
    save(fig, "fig_pitch")


def fig_env():
    fs = 20000.0
    attack, hold, decay, length, fade = 0.020, 0.150, 0.300, 0.450, 0.010
    t = np.arange(int(0.5 * fs)) / fs
    a = np.where(t < attack, 0.5 - 0.5 * np.cos(np.pi * t / attack), 1.0)
    d = t - attack - hold
    a = np.where(d > 0, 10.0 ** (-3.0 * d / decay), a)
    fs0 = length - fade
    a = np.where(t >= fs0, a * 0.5 * (1.0 + np.cos(np.pi * np.clip((t - fs0) / fade, 0, 1))), a)
    a = np.where(t >= length, 0.0, a)
    fig, ax = plt.subplots(figsize=(6.4, 2.4))
    ax.plot(t * 1e3, a, color=ORANGE, lw=1.6)
    for x0, lab in ((attack, "ATTACK"), (attack + hold, "HOLD"), (length - fade, ""), (length, "LENGTH")):
        ax.axvline(x0 * 1e3, color=GREY, lw=0.7, ls=":")
    y = 1.08
    ax.text(attack * 500, y, "ATTACK", ha="center", fontsize=7)
    ax.text((attack + hold / 2) * 1e3, y, "HOLD", ha="center", fontsize=7)
    ax.text((attack + hold + 0.13) * 1e3, y, "DECAY (−60 dB)", ha="center", fontsize=7)
    ax.text((length - fade / 2) * 1e3, y, "FADE", ha="center", fontsize=7)
    ax.text(length * 1e3 + 3, 0.5, "LENGTH", fontsize=7, rotation=90, va="center")
    ax.set_ylim(0, 1.18)
    ax.set_xlim(0, 500)
    ax.set_xlabel(T("time_ms"))
    ax.set_ylabel(T("level"))
    ax.set_title(T("env_title"), fontsize=8)
    save(fig, "fig_enveloppe")


def fig_punch():
    # without the white noise of the preset: the punch of the figure is the sine
    sine = ["punch_wave=0", "punch_decay=40"]
    common = ["clipper=0", *sine, "punch_route=1", "punch_level=-6"]
    a, _ = render(["-p", "Euphoric", *common])
    b, _ = render(["-p", "Euphoric", "clipper=0", "punch_level=-60"])
    alone = a - b
    n = int(0.06 * FS)
    t = np.arange(n) / FS * 1e3
    off, _ = render(["-p", "Euphoric", "punch_level=-60"])
    pre, _ = render(["-p", "Euphoric", *sine, "punch_level=-6", "punch_route=0"])
    post, _ = render(["-p", "Euphoric", *sine, "punch_level=-6", "punch_route=1"])
    fig, axs = plt.subplots(4, 1, figsize=(6.6, 5.6), sharex=True)
    for ax, x, lab, col in ((axs[0], alone, T("punch_alone"), BLUE), (axs[1], off, T("kick_nopunch"), GREY),
                            (axs[2], pre, T("kick_pre"), ORANGE), (axs[3], post, T("kick_post"), RUST)):
        ax.plot(t, x[:n], color=col, lw=0.7)
        ax.set_ylim(-1.1, 1.1)
        ax.text(0.99, 0.9, lab, transform=ax.transAxes, ha="right", va="top", fontsize=8,
                bbox=dict(facecolor="white", edgecolor="none", alpha=0.8, pad=1))
    axs[-1].set_xlabel(T("time_ms"))
    axs[-1].set_xlim(0, 60)
    save(fig, "fig_punch")


def fig_spectra():
    fig, ax = plt.subplots(figsize=(6.4, 2.8))
    a0, a1 = int(0.15 * FS), int(0.35 * FS)
    for name, col in (("Clean sub", GREY), ("Euphoric", ORANGE), ("Raw", RUST)):
        x, _ = render(["-p", name])
        seg = x[a0:a1] * np.hanning(a1 - a0)
        s = np.abs(np.fft.rfft(seg, 1 << 16))
        f = np.fft.rfftfreq(1 << 16, 1.0 / FS)
        db = 20 * np.log10(s / s.max() + 1e-12)
        ax.plot(f[1:], db[1:], color=col, lw=0.8, label=name)
    ax.set_xscale("log")
    ax.set_xlim(20, 20000)
    ax.set_ylim(-90, 3)
    ax.set_xlabel(T("frequency"))
    ax.set_ylabel(T("db"))
    ax.set_title(T("spec_title"), fontsize=9)
    ax.legend(loc="lower left")
    save(fig, "fig_spectres")


def main():
    global LANG
    if not os.path.exists(RENDER):
        raise SystemExit("build/render missing: ./build.sh tests first")
    for LANG in ("fr", "en"):
        fig_kick()
        fig_pitch()
        fig_env()
        fig_punch()
        fig_spectra()


if __name__ == "__main__":
    main()
