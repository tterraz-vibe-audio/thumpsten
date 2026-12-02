#!/usr/bin/env python3
# Thumpsten - analysis of kicks (WAV): pitch over time, level, spectrogram, harmonics of the tail.
#
#   analyse_kick.py a.wav [b.wav ...] [-o figure.png] [--tail T0 T1]
#
# Several files: curves overlaid (a reference kick and a render of the plugin, for instance).
# Each file is aligned on its onset (first sample above -40 dB of its peak).  Printed for each
# file: length to -60 dB, peak, RMS over the first 300 ms, pitch at 2, 5, 10, 20, 50, 100 ms,
# frequency of the tail (median between T0 and T1, default 100-300 ms) and the nearest note,
# levels of its first harmonics.
#
# Pitch: (1) zero crossings (rising), exact on a sine through a monotonic shaper (tanh, clip),
# good during the fast fall at the start; (2) YIN (de Cheveigne and Kawahara 2002), window 30 ms,
# for the tail.  Both are drawn.
#
# Copyright (C) 2026 Thumpsten authors - SPDX-License-Identifier: GPL-3.0-or-later
import argparse
import struct
import sys

import numpy as np

NOTES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]


def read_wav(path):
    with open(path, "rb") as f:
        data = f.read()
    if data[:4] != b"RIFF" or data[8:12] != b"WAVE":
        raise ValueError(f"{path}: not a RIFF WAVE file")
    pos, fmt, samples = 12, None, None
    while pos + 8 <= len(data):
        cid, size = data[pos:pos + 4], struct.unpack("<I", data[pos + 4:pos + 8])[0]
        body = data[pos + 8:pos + 8 + size]
        if cid == b"fmt ":
            tag, ch, rate, _, _, bits = struct.unpack("<HHIIHH", body[:16])
            if tag == 0xFFFE and len(body) >= 26:   # extensible: real tag in the sub-format
                tag = struct.unpack("<H", body[24:26])[0]
            fmt = (tag, ch, rate, bits)
        elif cid == b"data":
            samples = body
        pos += 8 + size + (size & 1)
    if fmt is None or samples is None:
        raise ValueError(f"{path}: no fmt or data chunk")
    tag, ch, rate, bits = fmt
    if tag == 3 and bits == 32:
        x = np.frombuffer(samples, "<f4").astype(np.float64)
    elif tag == 3 and bits == 64:
        x = np.frombuffer(samples, "<f8").copy()
    elif tag == 1 and bits == 16:
        x = np.frombuffer(samples, "<i2") / 32768.0
    elif tag == 1 and bits == 24:
        b = np.frombuffer(samples[:len(samples) // 3 * 3], np.uint8).reshape(-1, 3).astype(np.int32)
        v = b[:, 0] | (b[:, 1] << 8) | (b[:, 2] << 16)
        x = np.where(v >= 1 << 23, v - (1 << 24), v) / float(1 << 23)
    elif tag == 1 and bits == 32:
        x = np.frombuffer(samples, "<i4") / 2147483648.0
    else:
        raise ValueError(f"{path}: unsupported format (tag {tag}, {bits} bits)")
    x = x[:len(x) // ch * ch].reshape(-1, ch).mean(axis=1)
    return x, rate


def note_name(f):
    if not np.isfinite(f) or f <= 0:
        return "-"
    n = 69 + 12 * np.log2(f / 440.0)
    k = int(round(n))
    return f"{NOTES[k % 12]}{k // 12 - 1} ({100 * (n - k):+.0f} cents)"


def onset(x):
    peak = np.max(np.abs(x))
    return int(np.argmax(np.abs(x) > peak * 0.01))


def zero_crossing_pitch(x, rate):
    """Times (s) and frequencies (Hz) from the intervals between rising zero crossings."""
    s = np.signbit(x)
    idx = np.nonzero(s[:-1] & ~s[1:])[0]
    if len(idx) < 2:
        return np.array([]), np.array([])
    # sub-sample position of each crossing
    a, b = x[idx], x[idx + 1]
    pos = idx + a / (a - b)
    period = np.diff(pos) / rate
    t = 0.5 * (pos[1:] + pos[:-1]) / rate
    return t, 1.0 / period


def yin_pitch(x, rate, fmin=30.0, fmax=8000.0, win=0.03, hop=0.001, threshold=0.15):
    w = int(win * rate)
    tmax = int(rate / fmin)
    tmin = max(2, int(rate / fmax))
    times, freqs = [], []
    for start in range(0, len(x) - w - tmax, int(hop * rate)):
        frame = x[start:start + w + tmax]
        # d(tau) = sum_j (x_j - x_{j+tau})^2, j < w: energies by cumulative sums, the cross term by FFT
        nfft = 1 << int(np.ceil(np.log2(2 * (w + tmax))))
        r = np.fft.irfft(np.conj(np.fft.rfft(frame[:w], nfft)) * np.fft.rfft(frame, nfft), nfft)[:tmax + 1]
        sq = np.concatenate(([0.0], np.cumsum(frame ** 2)))
        taus = np.arange(tmax + 1)
        d = sq[w] + (sq[taus + w] - sq[taus]) - 2 * r
        d[0] = 0.0
        cum = np.cumsum(d[1:])
        dn = np.ones_like(d)
        dn[1:] = d[1:] * np.arange(1, tmax + 1) / np.maximum(cum, 1e-30)
        cand = np.nonzero(dn[tmin:] < threshold)[0]
        f = np.nan
        if len(cand):
            tau = cand[0] + tmin
            while tau + 1 <= tmax and dn[tau + 1] < dn[tau]:
                tau += 1
            if 1 <= tau < tmax:   # parabolic interpolation
                y0, y1, y2 = dn[tau - 1], dn[tau], dn[tau + 1]
                den = y0 - 2 * y1 + y2
                tau = tau + (0.5 * (y0 - y2) / den if den != 0 else 0.0)
            f = rate / tau
        times.append((start + w / 2) / rate)
        freqs.append(f)
    return np.array(times), np.array(freqs)


def rms_db(x, rate, win=0.005):
    n = max(1, int(win * rate))
    m = len(x) // n
    r = np.sqrt(np.mean(x[:m * n].reshape(m, n) ** 2, axis=1))
    return (np.arange(m) + 0.5) * n / rate, 20 * np.log10(np.maximum(r, 1e-9))


def harmonics(x, rate, f0, t0, t1, count=8):
    seg = x[int(t0 * rate):int(t1 * rate)]
    if len(seg) < 16 or not np.isfinite(f0):
        return [], None, None
    win = np.hanning(len(seg))
    spec = np.abs(np.fft.rfft(seg * win)) * 2 / np.sum(win)
    fr = np.fft.rfftfreq(len(seg), 1 / rate)
    levels = []
    for k in range(1, count + 1):
        band = (fr > (k - 0.5) * f0) & (fr < (k + 0.5) * f0)
        levels.append(20 * np.log10(max(np.max(spec[band]), 1e-9)) if np.any(band) else np.nan)
    return levels, fr, spec


def analyse(path, tail):
    x, rate = read_wav(path)
    x = x[onset(x):]
    peak = np.max(np.abs(x))
    t_rms, db = rms_db(x, rate)
    above = np.nonzero(db > 20 * np.log10(peak) - 60)[0]
    length = t_rms[above[-1]] if len(above) else 0.0
    zt, zf = zero_crossing_pitch(x, rate)
    yt, yf = yin_pitch(x[:int(min(len(x), 0.8 * rate))], rate)
    sel = (yt >= tail[0]) & (yt <= tail[1]) & np.isfinite(yf)
    f_tail = float(np.median(yf[sel])) if np.any(sel) else np.nan
    levels, fr, spec = harmonics(x, rate, f_tail, *tail)
    head = x[:int(0.3 * rate)]
    print(f"{path}")
    print(f"  rate {rate} Hz, length to -60 dB {1000 * length:.0f} ms, peak {20 * np.log10(peak):.2f} dBFS, "
          f"RMS 0-300 ms {20 * np.log10(np.sqrt(np.mean(head ** 2))):.2f} dBFS")
    pts = []
    for ms in (2, 5, 10, 20, 50, 100):
        t = ms / 1000
        f = np.interp(t, zt, zf) if len(zt) and zt[0] <= t <= zt[-1] else np.nan
        pts.append(f"{ms} ms {f:.0f}")
    print("  pitch (zero crossings, Hz): " + ", ".join(pts))
    print(f"  tail {1000 * tail[0]:.0f}-{1000 * tail[1]:.0f} ms: {f_tail:.2f} Hz = {note_name(f_tail)}")
    if levels:
        print("  harmonics (dB re fundamental): "
              + " ".join(f"H{k + 1} {v - levels[0]:+.1f}" for k, v in enumerate(levels)))
    return dict(path=path, x=x, rate=rate, zt=zt, zf=zf, yt=yt, yf=yf, t_rms=t_rms, db=db,
                f_tail=f_tail, fr=fr, spec=spec)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("files", nargs="+")
    ap.add_argument("-o", "--output", help="figure (PNG); none: no figure")
    ap.add_argument("--tail", nargs=2, type=float, default=[100, 300], metavar=("T0", "T1"),
                    help="window of the tail, ms (default 100 300)")
    args = ap.parse_args()
    tail = (args.tail[0] / 1000, args.tail[1] / 1000)
    res = [analyse(f, tail) for f in args.files]
    if not args.output:
        return
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    n = len(res)
    fig = plt.figure(figsize=(13, 9 + 2.2 * n), constrained_layout=True)
    gs = fig.add_gridspec(3 + n, 2)
    ax_w = fig.add_subplot(gs[0, :])
    ax_p = fig.add_subplot(gs[1, 0])
    ax_l = fig.add_subplot(gs[1, 1])
    ax_h = fig.add_subplot(gs[2, :])
    for r in res:
        name = r["path"].split("/")[-1]
        t = np.arange(len(r["x"])) / r["rate"]
        ax_w.plot(1000 * t, r["x"], lw=0.6, label=name)
        line, = ax_p.plot(1000 * r["zt"], r["zf"], lw=1.0, label=f"{name} (zero crossings)")
        ax_p.plot(1000 * r["yt"], r["yf"], ".", ms=1.5, color=line.get_color(), alpha=0.5)
        ax_l.plot(1000 * r["t_rms"], r["db"], lw=1.0, label=name)
        if r["spec"] is not None:
            ax_h.semilogx(r["fr"][1:], 20 * np.log10(np.maximum(r["spec"][1:], 1e-9)), lw=0.8,
                          label=f"{name}, tail {r['f_tail']:.1f} Hz")
    ax_w.set(xlabel="ms", ylabel="amplitude", title="Waveform")
    ax_p.set(xlabel="ms", ylabel="Hz", yscale="log", ylim=(20, 10000), xlim=(0, 400),
             title="Pitch (lines: zero crossings, dots: YIN)")
    ax_l.set(xlabel="ms", ylabel="dBFS", ylim=(-80, 3), title="RMS level (5 ms)")
    ax_h.set(xlabel="Hz", ylabel="dBFS", xlim=(20, 20000), ylim=(-100, 0),
             title=f"Spectrum of the tail ({args.tail[0]:.0f}-{args.tail[1]:.0f} ms)")
    for a in (ax_w, ax_p, ax_l, ax_h):
        a.grid(True, which="both", alpha=0.3)
        a.legend(fontsize=7)
    for i, r in enumerate(res):
        ax = fig.add_subplot(gs[3 + i, :])
        ax.specgram(r["x"], NFFT=1024, Fs=r["rate"], noverlap=960, cmap="magma", vmin=-120)
        ax.set(yscale="log", ylim=(20, r["rate"] / 2), ylabel="Hz", xlabel="s",
               title=f"Spectrogram: {r['path'].split('/')[-1]}")
    fig.savefig(args.output, dpi=90)
    print(f"figure: {args.output}")


if __name__ == "__main__":
    sys.exit(main())
