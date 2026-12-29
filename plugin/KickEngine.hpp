/*
 * Thumpsten - the kick engine: one voice, computed sample by sample.
 *
 * Copyright (C) 2026 Thumpsten authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The same voice serves both modes of the plugin (parameter Mode):
 *   rendered: renderKick() runs the voice to its end into a buffer, the plugin replays it;
 *   live:     renderKickAndTail() also keeps a copy of the voice where the tail starts
 *             (tailStartSamples: the pitch is within a semitone of the note, at the latest at the
 *             end of Hold); the plugin replays the head from the buffer, then runs the copy while
 *             it plays: note-off (release()) ends a sustain, setNote() moves the tail to another
 *             note (legato), setBend() bends it, setLiveParams() follows the automation of the
 *             drives, the filters of the stages, Out low cut and Output.
 * Without sustain, legato, bend nor automation both give the same samples, to the bit, and the
 * head + live tail the same samples as a voice live from the start (tests/test_engine.cpp).
 *
 * The voice runs at F times the host rate (F = 8 at 44.1 and 48 kHz, 4 at 88.2 and 96 kHz, 2 at
 * 176.4 and 192 kHz: internal rate fi >= 352.8 kHz), then comes back to the host rate through
 * half-band FIR filters (linear phase, causal): the distortion does not fold back (aliasing).
 * Latency (integer host samples, latency()): 57 at 44.1 and 48 kHz, 55 at 88.2 and 96 kHz,
 * 47 at 176.4 and 192 kHz (~1.2, 0.6, 0.25 ms).
 *
 * Chain, at the internal rate; t = real time, te = time of the envelope (t, except that te stops
 * while a sustain holds the tail: live mode, Sustain on, key down, past Attack + Hold):
 *   oscillator: sine, or Wave (waveSample: triangle, saw, square, band-limited by polyBLEP but the triangle;
 *     between two nodes, a crossfade), frequency falling from Pitch start to the note
 *       g = exp(-t / Pitch time),  fe = note * 2^((Tune + legato + glide) / 12)
 *       f = exp((1 - c) ln(fe + (start - fe) g) + c ln(fe (start / fe)^g)),  c = Pitch curve
 *     legato: semitones from the first note to the one of setNote(), reached linearly in
 *     Portamento; glide (live, Sustain on): Glide * min(1, s / Glide time), s = time the key
 *     has been held since the start of the tail (tailStartSamples), 0 without a sustain;
 *     times 2^(bend / 12), the bend following setBend() with a time constant of 5 ms;
 *     computed every 8 internal samples (21 us) and interpolated linearly in between;
 *     amplitude (te): raised cosine over Attack, 1 during Hold (and the sustain; Attack + Hold
 *     ends at the latest where the fade-out of Length starts, holdSamples), then
 *     exponential, -60 dB after Decay; times the curve of the body (the sub takes it too)
 *   punch (t), if Punch level is above its minimum: Punch source oscillator, Punch wave (waveSample; the
 *     triangle naive: its harmonics above fi / 2 fold back, < -60 dB in the band kept for a 10 kHz triangle), its frequency
 *     Punch end * (Punch start / Punch end)^exp(-t / Punch time) (capped at 0.45 fi; Punch track: times note / F1), times
 *     Punch level * exp(-60 dB at Punch decay), low-passed at Punch tone (Q 0.707, off at its
 *     maximum), ended at -120 dB (2 Punch decay); real time t: Sustain does not hold it.
 *     Punch wave Noise: white noise instead (no pitch), in the band of the host, at the RMS of the
 *     uniform noise in [-1, 1) whatever the oversampling, with the same level, decay and tone.
 *     Or a sample (setPunchSample, PunchSample.hpp) instead of the oscillator: the same level,
 *     decay (none at its maximum) and tone, moved in time by Punch shift: later, the decay starts
 *     with it; earlier, its start is cut (0.5 ms fade-in).
 *     Added, as Punch route says, to the input of stage 1 (with the body), 2 (after the sweep) or 3,
 *     after stage 3 with the click, or just before the clipper (times Output; no low cut, no envelope)
 *   stage 1: shaper(Drive * x), then low cut, peak, high cut, and the three other bells of its equalizer
 *     (those whose gain is not 0) (RBJ biquads); Off: bypassed.  EQ position Pre: all these filters first,
 *     then shaper(Drive * x)
 *   sweep (t): peak of Sweep gain at end * (start / end)^exp(-t / Sweep time)
 *   stage 2, stage 3: as stage 1
 *     modulation of the tail (t, from tailStartSamples): the frequency of the peak of one stage times
 *     2^(Mod depth * sin(2 pi Mod rate t)), every 8 internal samples (until 1.3.0; kept for the projects of then)
 *     the settings attached to MOD: as those of a free curve, at the position 1/2 + Mod amount / 2 * sin(2 pi Mod
 *     rate t) between their bottom and their top (in the middle before the tail), sustain or not
 *   stereo: two voices (setChannel) when stereo() says so, with another click noise on the right
 *     (Click stereo), their channel of a stereo punch, and Width, just before the clipper (widen)
 *   sub, unless Sub dry is off and Sub wet at 0 dB: the output of stage 3 above Sub split; below it, Sub wet *
 *     that output + Sub dry * the body (a sine and its envelope, whatever Wave, before stage 1): Linkwitz-Riley
 *     crossover, 24 dB/octave, both sides in phase (muted: without the body)
 *   + click (t), or at one of the other points of the punch (Click route): white noise * exp(-t / Click decay), band-passed at Click tone (Q 0.7), low-passed
 *     at min(18 kHz, 0.4 x host rate) (4th order), scaled so that its peak is Click level
 *   out low cut (2nd order high-pass), Output gain, Clipper: soft (linear to -3 dBFS, tanh
 *     shoulder to 0 dBFS) or hard (linear to 0 dBFS, then flat), fade-out (te) over the last Fade ms of Length (raised
 *     cosine; zero after Length; Length is at least Attack + Fade, lengthSamples)
 *   envelopes drawn by the user (KickEnvelopes, setEnvelopes), at te / Length (frozen with the
 *     sustain; after the note-off of a held tail, their rest is stretched like the rest of
 *     Length); flat: skipped (kicks identical to the bit): the volume of the output multiplies
 *     the signal before the clipper; a free curve
 *     attached to the dry/wet w of stage s mixes x + w (stage(x) - x); attached to the drive or to a filter
 *     of a stage, it replaces the setting (every 8 internal samples, the coefficients as for the
 *     automation below, without its smoothing; a stage off: ignored)
 *   Release (live, Sustain on, above its minimum): at the note-off of a held tail, the decay
 *     takes Release (time to -60 dB) instead of Decay, and the rest of Length and Fade are
 *     stretched by Release / Decay (the end of the kick stays where it was on the envelope); a
 *     note-off within Attack + Hold gives the usual kick
 * Elements left out to listen to the others (setMuted, Listening.hpp): a source is silent, a
 *   treatment bypassed, as with their own settings (level at its minimum, shape Off, gain 0).
 * then decimation to the host rate and, with Clipper, a hard ceiling at 0 dBFS (only the small
 * overshoot of the decimation filters).
 *
 * Automation (setLiveParams): drives, filters of the stages, Out low cut, Output follow their
 * values smoothed with a time constant of 5 ms (frequencies in octaves, gains in dB), the
 * coefficients refreshed every 8 internal samples while they move (at >= 44.1 kHz: the steps
 * fall above the band kept by the decimation; every 32, a 12 kHz zipper was heard).  A filter off at the
 * start (low cut at its minimum, peak gain 0, high cut at its maximum) is bypassed until it is
 * moved; switched on, it starts as if it had let its input through, and stays on (at the end of
 * its range when set back to off: bypassing it would jump in phase).
 *
 * Deterministic (fixed seed).  start() and process() do not allocate (start() runs the click
 * generator once when its settings change, <= 1 ms).
 */
#ifndef THUMPSTEN_KICK_ENGINE_HPP_INCLUDED
#define THUMPSTEN_KICK_ENGINE_HPP_INCLUDED

#include "Listening.hpp"
#include "PunchSample.hpp"
#include "UserEnvelope.hpp"
#include "ThumpstenParams.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
#if defined(__SSE__) || defined(_M_X64)
# include <xmmintrin.h>
# define THUMPSTEN_HAS_SSE 1
#endif

#ifndef M_PI
# define M_PI 3.14159265358979323846
#endif

// start() and process() are never inlined nor cloned: with -ffast-math (DPF's options) the
// compiler may round an inlined copy, or a clone specialised for a constant argument (GCC's
// .constprop, seen with a constant block length), differently at each call site; one compiled
// body keeps the rendered and the live modes identical to the bit.
#if defined(_MSC_VER)
# define THUMPSTEN_NOINLINE __declspec(noinline)
#elif defined(__clang__)
# define THUMPSTEN_NOINLINE __attribute__((noinline))
#else
# define THUMPSTEN_NOINLINE __attribute__((noinline, noclone))
#endif

namespace thumpsten {

static inline double midiToHz(const double note)
{
    return 440.0 * std::pow(2.0, (note - 69.0) / 12.0);
}

static inline double dbToGain(const double db)
{
    return std::pow(10.0, db / 20.0);
}

// flush denormals to zero for the lifetime of the object (x86 SSE), then restore the caller's mode
class DenormalGuard
{
public:
#ifdef THUMPSTEN_HAS_SSE
    DenormalGuard() : fCsr(_mm_getcsr()) { _mm_setcsr(fCsr | 0x8040); }
    ~DenormalGuard() { _mm_setcsr(fCsr); }
private:
    unsigned fCsr;
#endif
};

// ------------------------------------------------------------------------------------------------
// RBJ biquads (Audio EQ Cookbook), transposed direct form II, double precision

struct Biquad
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
    double z1 = 0.0, z2 = 0.0;
    bool active = false;

    double process(const double x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }

    void set(const double nb0, const double nb1, const double nb2,
             const double a0, const double na1, const double na2)
    {
        b0 = nb0 / a0; b1 = nb1 / a0; b2 = nb2 / a0; a1 = na1 / a0; a2 = na2 / a0;
        active = true;
    }

    void lowPass(const double f, const double q, const double fs)
    {
        const double w = 2.0 * M_PI * f / fs, c = std::cos(w), al = std::sin(w) / (2.0 * q);
        set((1.0 - c) / 2.0, 1.0 - c, (1.0 - c) / 2.0, 1.0 + al, -2.0 * c, 1.0 - al);
    }

    void highPass(const double f, const double q, const double fs)
    {
        const double w = 2.0 * M_PI * f / fs, c = std::cos(w), al = std::sin(w) / (2.0 * q);
        set((1.0 + c) / 2.0, -(1.0 + c), (1.0 + c) / 2.0, 1.0 + al, -2.0 * c, 1.0 - al);
    }

    // constant 0 dB peak gain
    void bandPass(const double f, const double q, const double fs)
    {
        const double w = 2.0 * M_PI * f / fs, c = std::cos(w), al = std::sin(w) / (2.0 * q);
        set(al, 0.0, -al, 1.0 + al, -2.0 * c, 1.0 - al);
    }

    void allPass(const double f, const double q, const double fs)
    {
        const double w = 2.0 * M_PI * f / fs, c = std::cos(w), al = std::sin(w) / (2.0 * q);
        set(1.0 - al, -2.0 * c, 1.0 + al, 1.0 + al, -2.0 * c, 1.0 - al);
    }

    // coefficients only: keeps the state (swept filter)
    void peak(const double f, const double gainDb, const double q, const double fs)
    {
        const double a = std::pow(10.0, gainDb / 40.0);
        const double w = 2.0 * M_PI * f / fs, c = std::cos(w), al = std::sin(w) / (2.0 * q);
        set(1.0 + al * a, -2.0 * c, 1.0 - al * a, 1.0 + al / a, -2.0 * c, 1.0 - al / a);
    }

    // power gain at the frequency f (1 if the filter is not set)
    double power(const double f, const double fs) const
    {
        const double w = 2.0 * M_PI * f / fs, c1 = std::cos(w), s1 = std::sin(w), c2 = std::cos(2.0 * w), s2 = std::sin(2.0 * w);
        const double nr = b0 + b1 * c1 + b2 * c2, ni = b1 * s1 + b2 * s2;
        const double dr = 1.0 + a1 * c1 + a2 * c2, di = a1 * s1 + a2 * s2;
        return (nr * nr + ni * ni) / (dr * dr + di * di);
    }
};

// ------------------------------------------------------------------------------------------------
// tanh through one exp: 2.7x faster than std::tanh (glibc), same value within ~2e-16 (rounding)

static inline double tanhFast(const double x)
{
    return 1.0 - 2.0 / (std::exp(2.0 * x) + 1.0);
}

// Shapers: output within [-1, 1]
static inline double shapeSample(const int shape, const double x)
{
    switch (shape)
    {
    case kShapeSoft:
        return tanhFast(x);
    case kShapeHard:
        return std::max(-1.0, std::min(1.0, x));
    case kShapeFold:
        return std::sin(0.5 * M_PI * x);   // smooth wave folder
    case kShapeAsym:
    {
        // biased tanh: even harmonics (and a DC, removed by the low cuts)
        const double bias = 0.3, tb = std::tanh(bias);
        return (tanhFast(x + bias) - tb) / (1.0 + tb);
    }
    default:
        return x;
    }
}

// ------------------------------------------------------------------------------------------------
// Half-band decimation by 2, causal FIR (linear phase): Kaiser windowed sinc, beta 10 (~100 dB);
// Taps = 4j + 3, so that the taps at even non-zero offsets from the centre are zero.  Delay:
// (Taps - 1) / 2 samples at its input rate.  Taps by input rate (the band kept is [0, 20 kHz] at
// the host rate): 2x: 191 (transition ~3 kHz around the host Nyquist frequency), 4x: 63, 8x and
// 16x: 31.

template <int Taps>
class HalfbandStage
{
public:
    static_assert(Taps % 4 == 3, "half-band: odd centre, only one non-zero odd tap");
    static const int kCenter = (Taps - 1) / 2;
    static const int kHalf = (kCenter + 1) / 2;   // non-zero taps on one side

    struct Coefficients
    {
        double mid;
        double side[kHalf];   // offsets 1, 3, ..., kCenter (the same on both sides)

        Coefficients()
        {
            const double beta = 10.0;
            double h[Taps], sum = 0.0;
            for (int n = 0; n < Taps; ++n)
            {
                const double t = (n - kCenter) * 0.5;
                const double sinc = t == 0.0 ? 1.0 : std::sin(M_PI * t) / (M_PI * t);
                const double r = (n - kCenter) / static_cast<double>(kCenter);
                h[n] = sinc * besselI0(beta * std::sqrt(std::max(0.0, 1.0 - r * r))) / besselI0(beta);
                sum += h[n];
            }
            mid = h[kCenter] / sum;
            for (int j = 0; j < kHalf; ++j)
                side[j] = h[kCenter + 2 * j + 1] / sum;
        }

        static double besselI0(const double x)
        {
            double s = 1.0, term = 1.0;
            for (int k = 1; k < 60; ++k)
            {
                term *= (x / (2.0 * k)) * (x / (2.0 * k));
                s += term;
            }
            return s;
        }
    };

    static const Coefficients& coefficients()
    {
        static const Coefficients c;
        return c;
    }

    void reset()
    {
        std::memset(fBuf, 0, sizeof(fBuf));
        fPos = 0;
    }

    // two input samples -> one output sample, delayed by kCenter input samples
    double process(const double a, const double b)
    {
        const Coefficients& c = coefficients();
        push(a);
        const double* const u = fBuf + fPos;   // u[j]: sample j ago
        double y = c.mid * u[kCenter];
        for (int j = 0; j < kHalf; ++j)
            y += c.side[j] * (u[kCenter - 2 * j - 1] + u[kCenter + 2 * j + 1]);
        push(b);
        return y;
    }

private:
    void push(const double x)
    {
        fPos = fPos == 0 ? Taps - 1 : fPos - 1;
        fBuf[fPos] = fBuf[fPos + Taps] = x;
    }

    double fBuf[2 * Taps];
    int fPos = 0;
};

class Decimator
{
public:
    static const unsigned kMaxFactor = 16;

    void setFactor(const unsigned f) { fFactor = f; reset(); }

    void reset()
    {
        fS16.reset(); fS8.reset(); fS4.reset(); fS2.reset();
    }

    // latency, host samples (fractional)
    static double latency(const unsigned f)
    {
        double d = 0.0;
        for (unsigned r = f; r >= 2; r /= 2)
        {
            const int c = r == 2 ? HalfbandStage<191>::kCenter : r == 4 ? HalfbandStage<63>::kCenter
                                                                        : HalfbandStage<31>::kCenter;
            d += static_cast<double>(c) / r;
        }
        return d;
    }

    // F internal samples -> one host sample; in is used as work space
    double process(double* const in)
    {
        unsigned n = fFactor;
        while (n >= 2)
        {
            for (unsigned i = 0; i < n / 2; ++i)
            {
                const double a = in[2 * i], b = in[2 * i + 1];
                in[i] = n == 2 ? fS2.process(a, b) : n == 4 ? fS4.process(a, b)
                      : n == 8 ? fS8.process(a, b) : fS16.process(a, b);
            }
            n /= 2;
        }
        return in[0];
    }

private:
    unsigned fFactor = 1;
    HalfbandStage<31> fS16, fS8;
    HalfbandStage<63> fS4;
    HalfbandStage<191> fS2;
};

// ------------------------------------------------------------------------------------------------

// parameters followed by a playing voice (KickVoice::setLiveParams); namespace scope: DPF builds
// in C++11, where a static constexpr array member would need a definition outside the class
// waves of the oscillators (ThumpstenWave) at phase u in [0, 1), all from 0 upwards with the fundamental of a sine
// (saw: up to +1 at u = 1/2, then from -1; square: +1, then -1); dt: frequency / rate, the step of u per sample
// polyBLEP: residual of a band-limited step of height 2 at u = 0 (subtracted from a falling edge, added to a rising one)
static inline double polyBlep(const double u, const double dt)
{
    if (u < dt)
    {
        const double x = u / dt;
        return x + x - x * x - 1.0;
    }
    if (u > 1.0 - dt)
    {
        const double x = (u - 1.0) / dt;
        return x * x + x + x + 1.0;
    }
    return 0.0;
}

static inline double waveSample(const int wave, const double u, const double dt)
{
    switch (wave)
    {
    case kWaveTriangle:   // naive: its harmonics fall 12 dB/octave (< -60 dB folded back, as the punch)
        return u < 0.25 ? 4.0 * u : u < 0.75 ? 2.0 - 4.0 * u : 4.0 * u - 4.0;
    case kWaveSaw:
    {
        double v = u + 0.5;
        if (v >= 1.0)
            v -= 1.0;
        return 2.0 * v - 1.0 - polyBlep(v, dt);
    }
    case kWaveSquare:
    {
        double v = u + 0.5;
        if (v >= 1.0)
            v -= 1.0;
        return (u < 0.5 ? 1.0 : -1.0) + polyBlep(u, dt) - polyBlep(v, dt);
    }
    default:
        return std::sin(2.0 * M_PI * u);
    }
}

static const int kLiveParams[] = {
    kParamDrive1, kParamLowCut1, kParamPeakFreq1, kParamPeakGain1, kParamPeakQ1, kParamHighCut1,
    kParamDrive2, kParamLowCut2, kParamPeakFreq2, kParamPeakGain2, kParamPeakQ2, kParamHighCut2,
    kParamDrive3, kParamLowCut3, kParamPeakFreq3, kParamPeakGain3, kParamPeakQ3, kParamHighCut3,
    kParamOutLowCut, kParamOutput, kParamModRate, kParamModDepth,
    kParamBells,      kParamBells + 1,  kParamBells + 2,  kParamBells + 3,  kParamBells + 4,  kParamBells + 5,
    kParamBells + 6,  kParamBells + 7,  kParamBells + 8,  kParamBells + 9,  kParamBells + 10, kParamBells + 11,
    kParamBells + 12, kParamBells + 13, kParamBells + 14, kParamBells + 15, kParamBells + 16, kParamBells + 17,
    kParamBells + 18, kParamBells + 19, kParamBells + 20, kParamBells + 21, kParamBells + 22, kParamBells + 23,
    kParamBells + 24, kParamBells + 25, kParamBellsLast, kParamModAmount };

class KickVoice
{
public:
    static constexpr double kMinInternalRate = 352800.0;

    // smallest power of two F with fs * F >= 352.8 kHz
    static unsigned oversamplingFor(const double fs)
    {
        unsigned f = 1;
        while (fs * f < kMinInternalRate * 0.999 && f < Decimator::kMaxFactor)
            f *= 2;
        return f;
    }

    // integer latency of the voice, host samples
    static int latencyFor(const double fs, unsigned factor = 0)
    {
        if (factor == 0)
            factor = oversamplingFor(fs);
        return static_cast<int>(Decimator::latency(factor));
    }

    // length of the kick without sustain, host samples (the output lasts latency() more)
    // Length, at least Attack + Fade (Hold, and a sustain, end before the fade-out starts)
    static long lengthSamples(const float* const p, const double fs, unsigned factor = 0)
    {
        if (factor == 0)
            factor = oversamplingFor(fs);
        const double fi = fs * factor;
        const long af = std::lround(p[kParamAttack] * 1e-3 * fi) + std::max(1L, std::lround(p[kParamFade] * 1e-3 * fi));
        return std::max(std::max(1L, std::lround(p[kParamLength] * 1e-3 * fs)), (af + static_cast<long>(factor) - 1) / static_cast<long>(factor));
    }

    // Hold actually played, internal samples: Attack + Hold ends at the latest where the fade-out of
    // Length starts (a sustain holds the tail at full level before the end of the kick)
    static long holdSamples(const float* const p, const double fs, unsigned factor = 0)
    {
        if (factor == 0)
            factor = oversamplingFor(fs);
        const double fi = fs * factor;
        const long length = lengthSamples(p, fs, factor) * static_cast<long>(factor);
        const long fade = std::min(length, std::max(1L, std::lround(p[kParamFade] * 1e-3 * fi)));
        const long attack = std::lround(p[kParamAttack] * 1e-3 * fi);
        return std::min(std::lround(p[kParamHold] * 1e-3 * fi), std::max(0L, length - fade - attack));
    }

    // where the live tail takes over, host samples: first multiple of 0.5 ms where the pitch is within
    // a semitone of the note, at the latest at the end of Attack + Hold (holdSamples)
    static long tailStartSamples(const float* const p, const double noteHz, const double fs, unsigned factor = 0)
    {
        if (factor == 0)
            factor = oversamplingFor(fs);
        const double fi = fs * factor;
        const long ah = (std::lround(p[kParamAttack] * 1e-3 * fi) + holdSamples(p, fs, factor)) / factor;
        const double semitone = std::pow(2.0, 1.0 / 12.0);
        for (long k = 0; k < ah; k += std::max(1L, std::lround(0.0005 * fs)))
        {
            const double fe = noteHz * std::pow(2.0, p[kParamTune] / 12.0);
            const double f = oscillatorFrequency(p, noteHz, k / fs);
            if (f <= fe * semitone && f >= fe / semitone)
                return k;
        }
        return ah;
    }

    // frequency of the oscillator at time t (s), without glide, legato nor bend (display, tests)
    static double oscillatorFrequency(const float* const p, const double noteHz, const double t)
    {
        const double fe = noteHz * std::pow(2.0, p[kParamTune] / 12.0);
        const double g = std::exp(-t / (p[kParamPitchTime] * 1e-3));
        return pitchBlend(p[kParamPitchStart], fe, g, p[kParamPitchCurve] * 0.01);
    }

    // response of the filters of a stage (0 to 2; cuts and bells, as played, without the shaper nor the
    // modulation), dB, at n frequencies (display, tests)
    static void stageResponse(const float* const p, const int stage, const double fs, const double* const hz,
                              double* const db, const int n)
    {
        static const int kFirst[3] = { kParamShape1, kParamShape2, kParamShape3 };
        const double fi = fs * oversamplingFor(fs);
        Stage s;
        s.setup(p + kFirst[stage], fi);
        s.setupBells(p + thumpstenBellParam(stage, 0), fi);
        for (int i = 0; i < n; ++i)
            db[i] = 10.0 * std::log10(std::max(1e-30, s.power(hz[i], fi)));
    }

    // starts a note; p: kParamCount values (copied); noteHz: the MIDI note (Tune is added);
    // factor 0: oversamplingFor(fs).  The gate is open: release() closes it.
    THUMPSTEN_NOINLINE void start(const float* const p, const double noteHz, const double fs, unsigned factor = 0)
    {
        std::memcpy(fP, p, sizeof(fP));
        leaveOut(kElementPunch, kParamPunchLevel, kThumpstenParams[kParamPunchLevel].min);
        leaveOut(kElementClick, kParamClickLevel, kThumpstenParams[kParamClickLevel].min);
        leaveOut(kElementStage1, kParamShape1, kShapeOff);
        leaveOut(kElementSweep, kParamSweepGain, 0.0f);
        leaveOut(kElementStage2, kParamShape2, kShapeOff);
        leaveOut(kElementStage3, kParamShape3, kShapeOff);
        fNoBody = (fMuted & (1u << kElementBody)) != 0;
        attachCurves();
        if (factor == 0)
            factor = oversamplingFor(fs);
        fFactor = factor;
        fFi = fs * factor;
        fDec.setFactor(factor);
        fLatency = latencyFor(fs, factor);

        static const int kFirst[3] = { kParamShape1, kParamShape2, kParamShape3 };
        for (int s = 0; s < 3; ++s)
        {
            fStage[s].setup(fP + kFirst[s], fFi);
            fStage[s].setupBells(fP + thumpstenBellParam(s, 0), fFi);
            fStage[s].pre = fP[kParamEqPre1 + s] > 0.5f;
        }

        fStartHz = fP[kParamPitchStart];
        fCurve = fP[kParamPitchCurve] * 0.01;
        fTauPitch = fP[kParamPitchTime] * 1e-3;
        fNoteHz = noteHz;
        fBase = noteHz * std::pow(2.0, fP[kParamTune] / 12.0);
        fMax = 0.45 * fFi;

        fAttack = std::lround(fP[kParamAttack] * 1e-3 * fFi);
        fHold = holdSamples(fP, fs, factor);
        fDDecay = std::exp(-std::log(1000.0) / (fP[kParamDecay] * 1e-3 * fFi));
        fLength = lengthSamples(fP, fs, factor) * static_cast<long>(factor);
        fFade = std::min(fLength, std::max(1L, std::lround(fP[kParamFade] * 1e-3 * fFi)));

        fSweep = highest(kParamSweepGain) > 1e-3f;
        fSwEnd = fP[kParamSweepEnd];
        fSwRatio = std::log(fP[kParamSweepStart] / fSwEnd);
        fDsw = std::exp(-1.0 / (fP[kParamSweepTime] * 1e-3 * fFi));
        fSw = Biquad();
        fGs = 1.0;

        setupClick();
        setupPunch();
        setupSub();
        setupWidth();
        fOutHp = Biquad();
        fOutHp.highPass(fP[kParamOutLowCut], M_SQRT1_2, fFi);
        fGain = dbToGain(fP[kParamOutput]);
        fClip = fP[kParamClipper] > 0.5f;
        fClipHard = std::lround(fP[kParamClipper]) == kClipperHard;
        fSustain = fP[kParamMode] > 0.5f && fP[kParamSustain] > 0.5f;
        fRelease = fSustain && fP[kParamRelease] > kThumpstenParams[kParamRelease].min + 1e-3f;
        fDRelease = fRelease ? std::exp(-std::log(1000.0) / (fP[kParamRelease] * 1e-3 * fFi)) : fDDecay;
        fRelRatio = fRelease ? static_cast<double>(fP[kParamRelease]) / fP[kParamDecay] : 1.0;
        fHeld = false;
        fGlideSt = fSustain ? fP[kParamGlide] : 0.0;
        fGlideLen = std::max(8L, std::lround(fP[kParamGlideTime] * 1e-3 * fFi));
        fGlideT = 0;
        fGlideStart = fGlideSt != 0.0 ? tailStartSamples(fP, noteHz, fs, factor) * static_cast<long>(factor) : 0;

        fI = 0; fTe = 0; fPhase = 0.0; fDecay = 1.0;
        fWaveOn = highest(kParamWave) > 1e-4;   // a sine: as before, kicks identical to the bit
        {
            const double w = std::min(3.0, std::max(0.0, static_cast<double>(fP[kParamWave])));
            fWaveA = std::min(2, static_cast<int>(w));
            fWaveMix = w - fWaveA;
        }
        fBendTarget = fBendCur = 0.0;
        fBendMul = 1.0;
        fBendK = 1.0 - std::exp(-8.0 / (0.005 * fFi));
        fNoteCur = fNoteTarget = fNoteStep = fShift = 0.0;
        fLiveChanged = false;
        fModOn = fP[kParamModDepth] > 0.0f;
        fLiveMoving = fModOn;
        fLiveK = 1.0 - std::exp(-8.0 / (0.005 * fFi));
        for (const int k : kLiveParams)
            fLive[k] = liveDomain(k, fP[k]);
        fModStage = static_cast<int>(std::lround(fP[kParamModTarget]));
        fModPhase = 0.0;
        fModStart = fModOn ? tailStartSamples(fP, noteHz, fs, factor) * static_cast<long>(factor) : 0;
        fF = 0.0; fDf = 0.0; fFNext = frequencyAt(0);
        fGate = true;
        fTailOut = 0;
        setupEnvelopes();
        setupOscillator(noteHz, fs, factor);
        fLiveMoving = fLiveMoving || fLinks > 0 || fOscOn;
        fActive = true;
    }

    void release() { fGate = false; }
    // envelopes of the user (output volume, free curves), for the next start() (flat by default)
    void setEnvelopes(const KickEnvelopes& e) { fEnvs = e; }
    const KickEnvelopes& envelopes() const { return fEnvs; }
    // sample of the punch, for the next start(); kept alive by the caller while the voice (or a
    // copy of it) runs; nullptr: none
    void setPunchSample(const PunchSample* const s) { fPunchSample = s; }
    // elements left out (Listening::mask), for the next start()
    void setMuted(const unsigned mask) { fMuted = mask; }
    // a stereo kick is two voices: -1 left, 1 right (0: mono), for the next start(), with setPunchSample()
    void setChannel(const int channel) { fChannel = channel; }

    // the two channels differ
    static bool stereo(const float* const p, const PunchSample* const punch, const unsigned muted,
                       const KickEnvelopes* const env = nullptr)
    {
        float width = p[kParamWidth], least = width;
        if (env != nullptr)
            env->range(kParamWidth, least, width);
        const auto heard = [=](const int element, const int level) {
            return !(muted & (1u << element)) && p[level] > kThumpstenParams[level].min + 1e-3f;
        };
        return width > 1e-3f || (p[kParamClickStereo] > 0.5f && heard(kElementClick, kParamClickLevel))
            || (punch != nullptr && punch->stereo() && std::lround(p[kParamPunchSource]) == kPunchSample
                && heard(kElementPunch, kParamPunchLevel));
    }
    void setBend(const double semitones) { fBendTarget = semitones; }

    // legato: the tail moves to noteHz (the MIDI note; Tune is added) in Portamento ms, linearly in
    // semitones, from where it is
    void setNote(const double noteHz)
    {
        fNoteTarget = 12.0 * std::log2(noteHz / fNoteHz);
        const double blocks = std::floor(fP[kParamPortamento] * 1e-3 * fFi / 8.0);
        if (blocks < 1.0)
            fNoteCur = fNoteTarget;
        fNoteStep = blocks < 1.0 ? 0.0 : std::fabs(fNoteTarget - fNoteCur) / blocks;
    }

    // automation of the parameters that a playing voice follows (kLiveParams; the others are
    // ignored): drives, filters of the stages, Out low cut, Output, Mod rate and depth; smoothed (5 ms)
    void setLiveParams(const float* const p)
    {
        for (const int k : kLiveParams)
            if (p[k] != fP[k] && !fAttached[k])   // attached: the curve wins
            {
                fP[k] = p[k];
                fLiveMoving = fLiveChanged = true;
            }
    }
    bool active() const { return fActive; }
    unsigned factor() const { return fFactor; }
    int latency() const { return fLatency; }

    // writes n host samples (zeros once the voice has ended)
    THUMPSTEN_NOINLINE void process(float* const out, const long n)
    {
        const DenormalGuard guard;
        double work[Decimator::kMaxFactor];
        for (long k = 0; k < n; ++k)
        {
            if (!fActive)
            {
                out[k] = 0.0f;
                continue;
            }
            for (unsigned j = 0; j < fFactor; ++j)
                work[j] = internalSample();
            double y = fDec.process(work);
            if (fClip)
                y = std::max(-1.0, std::min(1.0, y));
            out[k] = static_cast<float>(y);
            if (fTe >= fLength && ++fTailOut > fLatency + 1)
                fActive = false;   // the decimation filters are flushed
        }
    }

private:
    void leaveOut(const int element, const int param, const float value)
    {
        if (fMuted & (1u << element))
            fP[param] = value;
    }

    static double pitchBlend(const double fs0, const double fe, const double g, const double c)
    {
        const double lnLin = std::log(fe + (fs0 - fe) * g);
        const double lnLog = std::log(fe) + g * std::log(fs0 / fe);
        return std::exp((1.0 - c) * lnLin + c * lnLog);
    }

    struct Stage
    {
        int shape = kShapeOff;
        double gain = 1.0;
        Biquad low, peak, high;
        double h[3][2] = {};   // last two inputs of each filter (a filter switched on)
        Biquad bell[kExtraBells];
        bool bells = false;    // one of them is on
        bool pre = false;      // the filters before the drive and the shaper

        // s: shape, drive, low cut, peak freq, peak gain, peak Q, high cut
        void setup(const float* const s, const double fi)
        {
            shape = static_cast<int>(std::lround(s[0]));
            gain = dbToGain(s[1]);
            low = Biquad(); peak = Biquad(); high = Biquad();
            if (s[2] > kThumpstenParams[kParamLowCut1].min)
                low.highPass(s[2], M_SQRT1_2, fi);
            if (std::fabs(s[4]) > 1e-3)
                peak.peak(s[3], s[4], s[5], fi);
            if (s[6] < kThumpstenParams[kParamHighCut1].max)
                high.lowPass(s[6], M_SQRT1_2, fi);
        }

        // b: frequency, gain, Q of each bell
        void setupBells(const float* const b, const double fi)
        {
            bells = false;
            for (int j = 0; j < kExtraBells; ++j)
            {
                const float* const v = b + j * kBellParams;
                bell[j] = Biquad();
                if (std::fabs(v[1]) > 1e-3)
                    bell[j].peak(v[0], v[1], v[2], fi);
                bells = bells || bell[j].active;
            }
        }

        // while playing: as update(), with the values of setupBells().  A bell switched on starts from a gain
        // near 0 dB (smoothed): nearly the identity, no state to prepare; it stays on, at 0 dB when set back to off
        void updateBells(const double* const b, const double fi)
        {
            for (int j = 0; j < kExtraBells; ++j)
            {
                const double* const v = b + j * kBellParams;
                if (bell[j].active || std::fabs(v[1]) > 1e-3)
                    bell[j].peak(v[0], v[1], v[2], fi);
                bells = bells || bell[j].active;
            }
        }

        // the stage, then its bells; apart and not inlined: the kicks without these bells keep their rounding
        THUMPSTEN_NOINLINE double processWithBells(const double in)
        {
            double x = process(in);
            if (shape == kShapeOff)
                return x;
            for (Biquad& b : bell)
                if (b.active)
                    x = b.process(x);
            return x;
        }

        // the filters, then the drive and the shaper (apart, as processWithBells)
        THUMPSTEN_NOINLINE double processPre(double x)
        {
            if (shape == kShapeOff)
                return x;
            Biquad* const b[3] = { &low, &peak, &high };
            for (int j = 0; j < 3; ++j)
            {
                h[j][1] = h[j][0];
                h[j][0] = x;
                if (b[j]->active)
                    x = b[j]->process(x);
            }
            for (Biquad& f : bell)
                if (f.active)
                    x = f.process(x);
            return shapeSample(shape, gain * x);
        }

        // power gain of the filters at a frequency
        double power(const double hz, const double fi) const
        {
            double g = low.power(hz, fi) * peak.power(hz, fi) * high.power(hz, fi);
            for (const Biquad& b : bell)
                g *= b.power(hz, fi);
            return g;
        }

        // while playing (automation): v = drive, low cut, peak freq, peak gain, peak Q, high cut;
        // the coefficients change, the states are kept.  A filter switched on starts as if it had
        // let its input through (past outputs = past inputs) and stays on, at the end of its range
        // when set back to off (bypassing it would jump in phase: a click)
        void update(const double* const v, const double fi)
        {
            gain = dbToGain(v[0]);
            const bool on[3] = { v[1] > kThumpstenParams[kParamLowCut1].min + 1e-3, std::fabs(v[3]) > 1e-3,
                                 v[5] < kThumpstenParams[kParamHighCut1].max - 1e-3 };
            Biquad* const b[3] = { &low, &peak, &high };
            for (int j = 0; j < 3; ++j)
            {
                const bool was = b[j]->active;
                if (!on[j] && !was)
                    continue;
                if (j == 0)
                    low.highPass(v[1], M_SQRT1_2, fi);
                else if (j == 1)
                    peak.peak(v[2], v[3], v[4], fi);
                else
                    high.lowPass(v[5], M_SQRT1_2, fi);   // set(): active
                if (!was)
                {
                    b[j]->z1 = (b[j]->b1 - b[j]->a1) * h[j][0] + (b[j]->b2 - b[j]->a2) * h[j][1];
                    b[j]->z2 = (b[j]->b2 - b[j]->a2) * h[j][0];
                }
            }
        }

        double process(double x)
        {
            if (shape == kShapeOff)
                return x;
            x = shapeSample(shape, gain * x);
            h[0][1] = h[0][0]; h[0][0] = x;
            if (low.active)
                x = low.process(x);
            h[1][1] = h[1][0]; h[1][0] = x;
            if (peak.active)
                x = peak.process(x);
            h[2][1] = h[2][0]; h[2][0] = x;
            if (high.active)
                x = high.process(x);
            return x;
        }
    };

    // smoothing domain: octaves for the frequencies, the value itself otherwise
    static double liveDomain(const int k, const double v)
    {
        return std::strcmp(kThumpstenParams[k].unit, "Hz") == 0 ? std::log2(v) : v;
    }

    static double liveValue(const int k, const double d)
    {
        return std::strcmp(kThumpstenParams[k].unit, "Hz") == 0 ? std::exp2(d) : d;
    }

    // every 8 internal samples, while something moves: automated parameters, modulation (not inlined: the
    // other kicks keep their rounding)
    THUMPSTEN_NOINLINE void liveStep()
    {
        if (fOscOn)
            oscillate();
        if (fLinks > 0)
            curveStep();
        if (fLiveChanged)
            smoothStep();
        const bool mod = fLive[kParamModDepth] > 0.0;
        if (mod && fI >= fModStart)
            modulate();
        fLiveMoving = fLiveChanged || mod || fLinks > 0 || fOscOn;
    }

    // MOD: what is attached to it, the dry/wet of the stages included (their runner is a constant, set by oscillate())
    THUMPSTEN_NOINLINE void setupOscillator(const double noteHz, const double fs, const unsigned factor)
    {
        fOsc = 0.5;
        fOscPhase = 0.0;
        fOscOn = false;
        for (int i = 0; i < fLinks; ++i)
            fOscOn = fOscOn || fEnvs.link[fLinkSlot[i]].curve == kEnvMod;
        for (int s = 0; s < kStageCount; ++s)
        {
            fOscWet[s] = fEnvs.link[s * kStageTargets].curve == kEnvMod && !silent(s * kStageTargets);
            fOscOn = fOscOn || fOscWet[s];
        }
        fOscStart = fOscOn ? tailStartSamples(fP, noteHz, fs, factor) * static_cast<long>(factor) : 0;
    }

    // position of MOD for the next 8 internal samples
    THUMPSTEN_NOINLINE void oscillate()
    {
        if (fI >= fOscStart)
        {
            fOsc = 0.5 + 0.005 * fLive[kParamModAmount] * std::sin(2.0 * M_PI * fOscPhase);
            fOscPhase += std::exp2(fLive[kParamModRate]) * 8.0 / fFi;
            fOscPhase -= std::floor(fOscPhase);
        }
        for (int s = 0; s < kStageCount; ++s)
            if (fOscWet[s])
            {
                const CurveLink& l = fEnvs.link[s * kStageTargets];
                fRun[1 + s].hold(l.low + (static_cast<double>(l.high) - l.low) * fOsc);
            }
    }

    // the settings moved by the free curves, at their value at the start of the kick (before the stages are set
    // up); those of a stage off, or of an element muted, are left out
    void attachCurves()
    {
        std::fill(fAttached, fAttached + kParamCount, false);
        fLinks = 0;
        for (int i = 0; i < kTargetSlots; ++i)
        {
            const CurveLink& l = fEnvs.link[i];
            const int t = thumpstenTarget(i);
            if (l.curve < 0 || thumpstenTargetIsWet(t) || silent(i))
                continue;
            fAttached[t] = true;
            fP[t] = thumpstenCurveValue(t, fEnvs.startOf(l.curve), l.low, l.high);
            fLinkSlot[fLinks++] = i;
        }
    }

    bool silent(const int slot) const
    {
        static const int shapes[3] = { kParamShape1, kParamShape2, kParamShape3 };
        if (slot < kStageSlots)
            return std::lround(fP[shapes[slot / kStageTargets]]) == kShapeOff;
        const int t = thumpstenTarget(slot);
        const int element = t == kParamPunchLevel || t == kParamPunchTone ? kElementPunch
                          : t == kParamSweepGain || t == kParamSweepEnd || t == kParamSweepQ ? kElementSweep : -1;
        return element >= 0 && (fMuted & (1u << element)) != 0;
    }

    // extreme values of a parameter during the kick, its curve included
    float highest(const int k) const
    {
        float low = fP[k], high = low;
        if (fAttached[k])
            fEnvs.range(k, low, high);
        return high;
    }
    float lowest(const int k) const
    {
        float low = fP[k], high = low;
        if (fAttached[k])
            fEnvs.range(k, low, high);
        return low;
    }

    // the settings moved by the free curves, for the next 8 internal samples
    THUMPSTEN_NOINLINE void curveStep()
    {
        bool stage[3] = { false, false, false }, bells[3] = { false, false, false };
        double g[kEnvMod + 1];
        g[kEnvMod] = fOsc;
        const double x = envelopePosition();
        for (int k = kEnvCurve1; k < kEnvCurveEnd; ++k)
            if (fCurveUsed[k])
                g[k] = fCurveRun[k].gain(x, fTe);
        for (int i = 0; i < fLinks; ++i)
        {
            const CurveLink& l = fEnvs.link[fLinkSlot[i]];
            const int k = thumpstenTarget(fLinkSlot[i]);
            const float v = thumpstenCurveValue(k, g[l.curve], l.low, l.high);
            if (v == fP[k])
                continue;
            fP[k] = v;
            fLive[k] = liveDomain(k, v);
            if (fLinkSlot[i] < kStageSlots)
                markStage(k, stage, bells);
            else
                moveOther(k, v);
        }
        updateStages(stage, bells);
    }

    // a setting outside the stages, moved by a curve; the states of the filters are kept.  The same formulas as in
    // start() and the setups, written again here on purpose: shared, the coefficients of the kicks without curves
    // are rounded otherwise (-ffast-math)
    THUMPSTEN_NOINLINE void moveOther(const int k, const double v)
    {
        const float off = kThumpstenParams[kParamSubDry].min + 1e-3f;
        switch (k)   // not here, read where they are used: gain and Q of the sweep, modulation
        {
        case kParamWave:
            fWaveA = std::min(2, static_cast<int>(v));
            fWaveMix = v - fWaveA;
            break;
        case kParamTune: fBase = fNoteHz * std::pow(2.0, v / 12.0); break;
        case kParamPunchLevel: fPunchAmp = dbToGain(v); break;
        case kParamPunchTone: fPunchLp.lowPass(std::min(0.45 * fFi, v), M_SQRT1_2, fFi); break;
        case kParamSweepEnd:
            fSwEnd = v;
            fSwRatio = std::log(fP[kParamSweepStart] / fSwEnd);
            break;
        case kParamSubDry: fSubDry = v <= off || (fMuted & (1u << kElementSub)) ? 0.0 : dbToGain(v); break;
        case kParamSubWet: fSubWet = v <= off ? 0.0 : dbToGain(v); break;
        case kParamSubSplit:
            for (int j = 0; j < 2; ++j)
            {
                fSubLow[j].lowPass(v, M_SQRT1_2, fFi);
                fSubHigh[j].highPass(v, M_SQRT1_2, fFi);
            }
            break;
        case kParamOutLowCut: fOutHp.highPass(v, M_SQRT1_2, fFi); break;
        case kParamOutput: fGain = dbToGain(v); break;
        case kParamWidth: fSide = v > 1e-3 ? -fChannel * M_SQRT1_2 * 0.01 * v : 0.0; break;
        case kParamWidthAbove:
            for (Biquad& b : fSideHigh)
                b.highPass(v, M_SQRT1_2, fFi);
            break;
        default: break;
        }
    }

    // the stage, or the bells of the stage, that a parameter belongs to
    static void markStage(const int k, bool* const stage, bool* const bells)
    {
        if (k >= kParamBells && k <= kParamBellsLast)
            bells[(k - kParamBells) / (kExtraBells * kBellParams)] = true;
        else if (k < kParamOutLowCut)
            stage[k < kParamShape2 ? 0 : k < kParamShape3 ? 1 : 2] = true;
    }

    // the stages marked, at the values of fLive
    void updateStages(const bool* const stage, const bool* const bells)
    {
        static const int kFirst[3] = { kParamDrive1, kParamDrive2, kParamDrive3 };
        double v[kExtraBells * kBellParams];
        for (int s = 0; s < 3; ++s)
        {
            if (stage[s])
            {
                for (int j = 0; j < 6; ++j)
                    v[j] = liveValue(kFirst[s] + j, fLive[kFirst[s] + j]);
                fStage[s].update(v, fFi);
            }
            if (bells[s])
            {
                for (int j = 0; j < kExtraBells * kBellParams; ++j)
                    v[j] = liveValue(thumpstenBellParam(s, 0) + j, fLive[thumpstenBellParam(s, 0) + j]);
                fStage[s].updateBells(v, fFi);
            }
        }
    }

    // one step of the smoothing of the automated parameters
    void smoothStep()
    {
        bool moving = false, stage[3] = { false, false, false }, bells[3] = { false, false, false }, out = false;
        for (const int k : kLiveParams)
        {
            const double target = liveDomain(k, fP[k]);
            double& cur = fLive[k];
            if (cur == target)
                continue;
            cur += (target - cur) * fLiveK;
            if (std::fabs(target - cur) < 1e-5)
                cur = target;
            else
                moving = true;
            if (k == kParamOutLowCut || k == kParamOutput)
                out = true;
            else
                markStage(k, stage, bells);
        }
        updateStages(stage, bells);
        if (out)
        {
            fOutHp.highPass(liveValue(kParamOutLowCut, fLive[kParamOutLowCut]), M_SQRT1_2, fFi);
            fGain = dbToGain(fLive[kParamOutput]);
        }
        fLiveChanged = moving;
    }

    // the peak of the stage at its modulated frequency, for the next 8 internal samples
    void modulate()
    {
        static const int kPeak[3] = { kParamPeakFreq1, kParamPeakFreq2, kParamPeakFreq3 };   // then gain, Q
        Biquad& b = fStage[fModStage].peak;
        const double* const v = fLive + kPeak[fModStage];
        if (b.active)
            b.peak(std::min(fMax, std::exp2(v[0] + fLive[kParamModDepth] * std::sin(2.0 * M_PI * fModPhase))), v[1], v[2], fFi);
        fModPhase += std::exp2(fLive[kParamModRate]) * 8.0 / fFi;
        fModPhase -= std::floor(fModPhase);
    }

    // i: real time (internal samples); legato and glide: fShift
    double frequencyAt(const long i) const
    {
        const double fe = fShift == 0.0 ? fBase : fBase * std::exp2(fShift / 12.0);
        const double g = std::exp(-i / fFi / fTauPitch);
        // fall over: the blend is fe itself (relative gap < 1e-9)
        const double f = g * std::fabs(std::log(fStartHz / fe)) < 1e-9 ? fe : pitchBlend(fStartHz, fe, g, fCurve);
        return std::min(fMax, f * fBendMul);
    }

    void setupClick()
    {
        fClickRoute = static_cast<int>(std::lround(fP[kParamClickRoute]));
        fClickOn = fP[kParamClickLevel] > kThumpstenParams[kParamClickLevel].min + 1e-3f;
        if (!fClickOn)
            return;
        const double tau = fP[kParamClickDecay] * 1e-3;
        fClickLen = static_cast<long>(std::ceil(tau * 14.0 * fFi)) + 1;   // -120 dB
        fClickD = std::exp(-1.0 / (tau * fFi));
        const double tone = std::min(0.45 * fFi, static_cast<double>(fP[kParamClickTone]));
        fClickLp = std::min(18000.0, 0.4 * fFi / fFactor);
        fClickSeed = 0x7468756d70737465ULL;   // fixed: the same click every time
        if (fChannel > 0 && fP[kParamClickStereo] > 0.5f)
            fClickSeed = ~fClickSeed;
        // peak of the burst: computed once per (decay, tone, rate, seed)
        if (tau != fClickKeyTau || tone != fClickKeyTone || fFi != fClickKeyFi || fClickLp != fClickKeyLp
            || fClickSeed != fClickKeySeed)
        {
            clickReset(tone);
            double peak = 0.0;
            for (long i = 0; i < fClickLen; ++i)
                peak = std::max(peak, std::fabs(clickSample()));
            fClickPeak = peak;
            fClickKeyTau = tau; fClickKeyTone = tone; fClickKeyFi = fFi; fClickKeyLp = fClickLp;
            fClickKeySeed = fClickSeed;
        }
        clickReset(tone);
        fClickGain = fClickPeak > 0.0 ? dbToGain(fP[kParamClickLevel]) / fClickPeak : 0.0;
    }

    void clickReset(const double tone)
    {
        fClickBp = Biquad();
        fClickBp.bandPass(tone, 0.7, fFi);
        // 4th-order Butterworth low-pass: the click stays in the host band (its peak is the one heard)
        fClickLp1 = Biquad();
        fClickLp1.lowPass(fClickLp, 0.54119610014619698, fFi);
        fClickLp2 = Biquad();
        fClickLp2.lowPass(fClickLp, 1.3065629648763766, fFi);
        fRng = fClickSeed;
        fClickE = 1.0;
    }

    void setupSub()
    {
        const float off = kThumpstenParams[kParamSubDry].min + 1e-3f;
        fSubOn = highest(kParamSubDry) > off || std::fabs(highest(kParamSubWet)) > 1e-3f
              || std::fabs(lowest(kParamSubWet)) > 1e-3f;
        if (!fSubOn)
            return;
        fSubDry = fP[kParamSubDry] <= off || (fMuted & (1u << kElementSub)) ? 0.0 : dbToGain(fP[kParamSubDry]);
        fSubWet = fP[kParamSubWet] <= off ? 0.0 : dbToGain(fP[kParamSubWet]);
        for (int k = 0; k < 2; ++k)   // two Butterworth filters of order 2 on each side
        {
            fSubLow[k] = Biquad();
            fSubLow[k].lowPass(fP[kParamSubSplit], M_SQRT1_2, fFi);
            fSubHigh[k] = Biquad();
            fSubHigh[k].highPass(fP[kParamSubSplit], M_SQRT1_2, fFi);
        }
    }

    // the stages above the split, the stages and the body mixed below (not inlined: the kicks without sub keep
    // their rounding)
    THUMPSTEN_NOINLINE double splitSub(const double stages, const double body)
    {
        return fSubHigh[1].process(fSubHigh[0].process(stages))
             + fSubLow[1].process(fSubLow[0].process(fSubWet * stages + fSubDry * body));
    }

    void setupWidth()
    {
        fWide = fChannel != 0 && highest(kParamWidth) > 1e-3f;
        if (!fWide)
            return;
        fSide = fP[kParamWidth] > 1e-3f ? -fChannel * M_SQRT1_2 * 0.01 * fP[kParamWidth] : 0.0;
        for (Biquad& b : fSideHigh)
        {
            b = Biquad();
            b.highPass(fP[kParamWidthAbove], M_SQRT1_2, fFi);
        }
        for (int k = 0; k < kSpread; ++k)   // two turns of phase per octave
        {
            fSideSpread[k] = Biquad();
            fSideSpread[k].allPass(200.0 * std::exp2(0.5 * (k + 0.5)), 2.0, fFi);
        }
    }

    // Width: the highs with their phase spread, added on the left, subtracted on the right (the sum of the
    // channels is the mono kick, before the clipper)
    THUMPSTEN_NOINLINE double widen(const double x)
    {
        double s = fSideHigh[1].process(fSideHigh[0].process(x));
        for (Biquad& b : fSideSpread)
            s = b.process(s);
        return x + fSide * s;
    }

    void setupPunch()
    {
        if (fPunchSample != nullptr)
            fPunchSample = fPunchSample->channel(fChannel);
        fPunchOn = highest(kParamPunchLevel) > kThumpstenParams[kParamPunchLevel].min + 1e-3f;
        fPunchWav = std::lround(fP[kParamPunchSource]) == kPunchSample;
        if (fPunchWav && fPunchSample == nullptr)
            fPunchOn = false;
        if (!fPunchOn)
            return;
        const double decay = fP[kParamPunchDecay] * 1e-3;
        fPunchLen = static_cast<long>(std::ceil(2.0 * decay * fFi)) + 1;   // -120 dB
        fPunchDe = std::exp(-std::log(1000.0) / (decay * fFi));
        fPunchDg = std::exp(-1.0 / (fP[kParamPunchTime] * 1e-3 * fFi));
        fPunchEnd = fP[kParamPunchEnd];
        fPunchRatio = std::log(fP[kParamPunchStart] / fPunchEnd);
        if (fP[kParamPunchTrack] > 0.5f)
            fPunchEnd *= fNoteHz / midiToHz(kPunchTrackNote);   // and its start with it
        fPunchWave = static_cast<int>(std::lround(fP[kParamPunchWave]));
        fPunchRoute = static_cast<int>(std::lround(fP[kParamPunchRoute]));
        fPunchAmp = dbToGain(fP[kParamPunchLevel]);
        fPunchE = 1.0; fPunchG = 1.0; fPunchPhase = 0.0;
        fPunchRng = 0x70756e63686e6f69ULL;   // noise: fixed, the same punch every time (its own: the click unchanged)
        if (fPunchWave == kPunchNoise && !fPunchWav)
        {
            // in the band of the host, as the click (4th-order Butterworth), at the RMS of the uniform
            // noise in that band whatever the oversampling
            const double band = std::min(18000.0, 0.4 * fFi / fFactor);
            fPunchNoiseLp1 = Biquad();
            fPunchNoiseLp1.lowPass(band, 0.54119610014619698, fFi);
            fPunchNoiseLp2 = Biquad();
            fPunchNoiseLp2.lowPass(band, 1.3065629648763766, fFi);
            fPunchNoiseGain = std::sqrt(0.5 * fFi / band);
        }
        if (fPunchWav)
        {
            fPunchStep = fPunchSample->tableRate() / fFi;
            const double shift = fP[kParamPunchShift] * 1e-3;
            fPunchDelay = std::lround(std::max(0.0, shift) * fFi);
            fPunchSkip = std::max(0.0, -shift) * fPunchSample->tableRate();
            fPunchFadeIn = shift < 0.0 ? std::lround(0.0005 * fFi) : 0;
            // past its end: 20 ms more, for the low-pass
            const double left = std::max(0.0, fPunchSample->seconds() - std::max(0.0, -shift));
            const long length = static_cast<long>(std::ceil((left + 0.02) * fFi));
            if (fP[kParamPunchDecay] >= kThumpstenParams[kParamPunchDecay].max)
            {
                fPunchDe = 1.0;
                fPunchLen = length;
            }
            else
                fPunchLen = std::min(fPunchLen, length);
            fPunchLen += fPunchDelay;
        }
        fPunchLp = Biquad();
        if (lowest(kParamPunchTone) < kThumpstenParams[kParamPunchTone].max)
            fPunchLp.lowPass(std::min(0.45 * fFi, static_cast<double>(fP[kParamPunchTone])), M_SQRT1_2, fFi);
    }

    // one sample of the punch, at fI (< fPunchLen)
    double punchSample()
    {
        if (fPunchWav)
        {
            const long i = fI - fPunchDelay;
            if (i < 0)
                return 0.0;
            double y = fPunchAmp * fPunchE * fPunchSample->at(static_cast<double>(i) * fPunchStep + fPunchSkip);
            if (i < fPunchFadeIn)
                y *= 0.5 - 0.5 * std::cos(M_PI * i / fPunchFadeIn);
            fPunchE *= fPunchDe;
            return fPunchLp.active ? fPunchLp.process(y) : y;
        }
        if (fPunchWave == kPunchNoise)
        {
            const double n = fPunchNoiseLp2.process(fPunchNoiseLp1.process(uniformNoise(fPunchRng)));
            double y = fPunchAmp * fPunchE * fPunchNoiseGain * n;
            fPunchE *= fPunchDe;
            return fPunchLp.active ? fPunchLp.process(y) : y;
        }
        const double f = std::min(fMax, fPunchEnd * std::exp(fPunchRatio * fPunchG));
        fPunchG *= fPunchDg;
        const double w = fPunchWave == kWaveSine ? std::sin(fPunchPhase)
                       : waveSample(fPunchWave, fPunchPhase * (0.5 / M_PI), f / fFi);
        fPunchPhase += 2.0 * M_PI * f / fFi;
        if (fPunchPhase >= 2.0 * M_PI)
            fPunchPhase -= 2.0 * M_PI;
        double y = fPunchAmp * fPunchE * w;
        fPunchE *= fPunchDe;
        if (fPunchLp.active)
            y = fPunchLp.process(y);
        return y;
    }

    // white noise: SplitMix64 -> uniform in [-1, 1)
    static double uniformNoise(uint64_t& state)
    {
        uint64_t z = (state += 0x9e3779b97f4a7c15ULL);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        z ^= z >> 31;
        return static_cast<double>(z >> 11) * (2.0 / 9007199254740992.0) - 1.0;
    }

    double clickSample()
    {
        const double u = uniformNoise(fRng);
        const double c = fClickLp2.process(fClickLp1.process(fClickBp.process(u * fClickE)));
        fClickE *= fClickD;
        return c;
    }

    // note-off of a held tail (once): the decay takes Release, the rest of the kick (Length and
    // Fade) is stretched by Release / Decay; the position in the fade-out is kept
    void endSustain()
    {
        fHeld = false;
        if (!fRelease)
            return;
        fDDecay = fDRelease;
        const long rest = fLength - fTe;
        if (rest <= 0)
            return;
        const double x = envelopePosition();
        fLength = fTe + std::max(1L, std::lround(rest * fRelRatio));
        fFade = std::max(1L, std::lround(fFade * fRelRatio));
        fEnvU0 = x;
        fEnvT0 = fTe;
        fEnvScale = (1.0 - x) / static_cast<double>(fLength - fTe);
        for (EnvelopeRunner& r : fRun)
            r.steps(fEnvScale);
        for (int k = kEnvCurve1; k < kEnvCurveEnd; ++k)
            if (fCurveUsed[k])
                fCurveRun[k].steps(fEnvScale);
        fBodyRun.steps(fEnvScale);
    }

    void setupEnvelopes()
    {
        fEnvU0 = 0.0;
        fEnvT0 = 0;
        fEnvScale = 1.0 / static_cast<double>(fLength);
        fEnvOn = false;
        const UserEnvelope none;
        for (int k = 0; k < 1 + kStageCount; ++k)
        {
            const CurveLink l = k == 0 ? CurveLink() : fEnvs.link[(k - 1) * kStageTargets];   // the wet of the stage
            fRun[k].setup(k == 0 ? fEnvs.e[kEnvOutput] : l.curve < 0 || l.curve == kEnvMod ? none : fEnvs.e[l.curve], fEnvScale, l.low, l.high);
            if (l.curve == kEnvMod)
                fRun[k].hold(l.low + (static_cast<double>(l.high) - l.low) * 0.5);
            fEnvOn = fEnvOn || fRun[k].on;
        }
        fBodyRun.setup(fEnvs.e[kEnvBody], fEnvScale);
        std::fill(fCurveUsed, fCurveUsed + kEnvCount, false);
        for (int i = 0; i < fLinks; ++i)
        {
            const int k = fEnvs.link[fLinkSlot[i]].curve;
            if (k == kEnvMod)
                continue;
            if (!fCurveUsed[k])
                fCurveRun[k].setup(fEnvs.e[k], fEnvScale);
            fCurveUsed[k] = true;
        }
    }

    // position in the envelopes (fraction of the length)
    double envelopePosition() const { return fEnvU0 + static_cast<double>(fTe - fEnvT0) * fEnvScale; }

    // stage s, mixed with its input by its wet envelope (x: position in the envelopes)
    double stage(const int s, const double in, const double x)
    {
        const double y = fStage[s].pre ? fStage[s].processPre(in) : fStage[s].bells ? fStage[s].processWithBells(in) : fStage[s].process(in);
        EnvelopeRunner& r = fRun[1 + s];
        return r.on ? in + r.gain(x, fTe) * (y - in) : y;
    }

    double internalSample()
    {
        if (fTe >= fLength)
        {
            ++fI;
            return 0.0;
        }
        const bool sustaining = fSustain && fGate && fTe >= fAttack + fHold;
        if (sustaining)
            fHeld = true;
        else if (fHeld)
            endSustain();

        if ((fI & 7) == 0)
        {
            fF = fFNext;
            if (fBendCur != fBendTarget)
            {
                fBendCur += (fBendTarget - fBendCur) * fBendK;
                if (std::fabs(fBendTarget - fBendCur) < 1e-6)
                    fBendCur = fBendTarget;
                fBendMul = std::exp2(fBendCur / 12.0);
            }
            if (fNoteCur != fNoteTarget)
                fNoteCur = fNoteCur < fNoteTarget ? std::min(fNoteTarget, fNoteCur + fNoteStep)
                                                  : std::max(fNoteTarget, fNoteCur - fNoteStep);
            if (fGlideSt != 0.0 && fGate && fI >= fGlideStart && fGlideT < fGlideLen)
                fGlideT = std::min(fGlideLen, fGlideT + 8);
            fShift = fNoteCur + (fGlideSt == 0.0 ? 0.0 : fGlideSt * fGlideT / fGlideLen);
            fFNext = frequencyAt(fI + 8);
            fDf = (fFNext - fF) / 8.0;
        }
        if (fLiveMoving && (fI & 7) == 0)
            liveStep();

        double a;
        if (fTe < fAttack)
            a = 0.5 - 0.5 * std::cos(M_PI * fTe / fAttack);
        else if (fTe < fAttack + fHold || sustaining)
            a = 1.0;
        else
        {
            a = fDecay;
            fDecay *= fDDecay;
        }

        if (fBodyRun.on)
            a *= fBodyRun.gain(envelopePosition(), fTe);

        double x = a * std::sin(fPhase);
        const double body = x;   // the sub takes the sine, whatever the wave
        if (fWaveOn)
        {
            const double u = fPhase * (0.5 / M_PI), dt = fF / fFi;
            double w = waveSample(fWaveA, u, dt);
            if (fWaveMix > 0.0)
                w += fWaveMix * (waveSample(fWaveA + 1, u, dt) - w);
            x = a * w;
        }
        fPhase += 2.0 * M_PI * fF / fFi;
        if (fPhase >= 2.0 * M_PI)
            fPhase -= 2.0 * M_PI;
        fF += fDf;
        if (fNoBody)
            x = 0.0;

        const bool punchNow = fPunchOn && fI < fPunchLen, clickNow = fClickOn && fI < fClickLen;
        const double punch = punchNow ? punchSample() : 0.0;
        const double click = clickNow ? fClickGain * clickSample() : 0.0;
        // written out at each of the five points: a common function changes the rounding of -ffast-math
        if (clickNow && fClickRoute == kIntoStage1)
            x += click;
        if (punchNow && fPunchRoute == kIntoStage1)
            x += punch;

        const double ex = fEnvOn ? envelopePosition() : 0.0;
        x = stage(0, x, ex);
        if (fSweep)
        {
            if ((fI & 7) == 0)
                fSw.peak(std::min(fMax, fSwEnd * std::exp(fSwRatio * fGs)), fP[kParamSweepGain],
                         fP[kParamSweepQ], fFi);
            x = fSw.process(x);
            fGs *= fDsw;
        }
        if (clickNow && fClickRoute == kIntoStage2)
            x += click;
        if (punchNow && fPunchRoute == kIntoStage2)
            x += punch;
        x = stage(1, x, ex);
        if (clickNow && fClickRoute == kIntoStage3)
            x += click;
        if (punchNow && fPunchRoute == kIntoStage3)
            x += punch;
        x = stage(2, x, ex);
        if (fSubOn)
            x = splitSub(x, body);

        if (clickNow && fClickRoute == kIntoOutput)
            x += click;
        if (punchNow && fPunchRoute == kIntoOutput)
            x += punch;

        x = fGain * fOutHp.process(x);
        if (fRun[kEnvOutput].on)
            x *= fRun[kEnvOutput].gain(ex, fTe);
        if (clickNow && fClickRoute == kIntoClipper)
            x += fGain * click;
        if (punchNow && fPunchRoute == kIntoClipper)
            x += fGain * punch;
        if (fWide)
            x = widen(x);
        if (fClipHard)
            x = std::max(-1.0, std::min(1.0, x));
        else if (fClip)
        {
            const double t = 0.70794578438413791, r = 1.0 - t;   // -3 dBFS
            const double m = std::fabs(x);
            if (m > t)
            {
                const double y = t + r * tanhFast((m - t) / r);
                x = x < 0.0 ? -y : y;
            }
        }
        const long fadeStart = fLength - fFade;
        if (fTe >= fadeStart)
            x *= 0.5 * (1.0 + std::cos(M_PI * (fTe - fadeStart + 1) / fFade));

        ++fI;
        if (!sustaining)
            ++fTe;
        return x;
    }

    float fP[kParamCount] = {};
    unsigned fFactor = 1;
    double fFi = 384000.0;
    int fLatency = 0;
    Decimator fDec;
    Stage fStage[3];

    double fStartHz = 0, fCurve = 0, fTauPitch = 1, fNoteHz = 1, fBase = 0, fMax = 0;
    double fGlideSt = 0, fNoteCur = 0, fNoteTarget = 0, fNoteStep = 0, fShift = 0;
    long fGlideLen = 8, fGlideT = 0, fGlideStart = 0;
    double fLive[kParamCount] = {};
    double fLiveK = 0;
    bool fLiveMoving = false, fLiveChanged = false;   // liveStep() to call; parameters still smoothed
    int fModStage = 0;
    bool fModOn = false;   // Mod depth above 0
    long fModStart = 0;
    double fModPhase = 0;   // cycles
    bool fOscOn = false, fOscWet[kStageCount] = {};   // settings attached to MOD
    long fOscStart = 0;
    double fOscPhase = 0.0, fOsc = 0.5;
    long fAttack = 0, fHold = 0, fLength = 0, fFade = 1;
    double fDDecay = 0;
    bool fSweep = false;
    double fSwEnd = 0, fSwRatio = 0, fDsw = 0, fGs = 0;
    Biquad fSw, fOutHp;
    double fGain = 1;
    bool fClip = false, fClipHard = false, fSustain = false;
    unsigned fMuted = 0;
    bool fNoBody = false;
    bool fRelease = false, fHeld = false;   // Release set; the tail is held (sustain)
    double fDRelease = 1, fRelRatio = 1;

    bool fClickOn = false;
    int fClickRoute = kIntoOutput;
    long fClickLen = 0;
    double fClickD = 0, fClickE = 0, fClickGain = 0, fClickPeak = 0;
    double fClickLp = 0;
    double fClickKeyTau = -1, fClickKeyTone = -1, fClickKeyFi = -1, fClickKeyLp = -1;
    Biquad fClickBp, fClickLp1, fClickLp2;
    uint64_t fRng = 0, fClickSeed = 0, fClickKeySeed = 0, fPunchRng = 0;
    Biquad fPunchNoiseLp1, fPunchNoiseLp2;
    double fPunchNoiseGain = 1.0;

    static const int kSpread = 12;
    int fChannel = 0;
    bool fWide = false;  // Width above 0 at some time, on one of two channels
    double fSide = 0;    // gain of the side signal, signed
    Biquad fSideHigh[2], fSideSpread[kSpread];

    bool fSubOn = false;
    double fSubDry = 0, fSubWet = 0;
    Biquad fSubLow[2], fSubHigh[2];

    bool fPunchOn = false;
    int fPunchWave = kWaveSine;
    int fPunchRoute = kIntoStage1;
    long fPunchLen = 0;
    double fPunchDe = 0, fPunchDg = 0, fPunchEnd = 0, fPunchRatio = 0, fPunchAmp = 0;
    double fPunchE = 0, fPunchG = 0, fPunchPhase = 0;
    Biquad fPunchLp;
    bool fPunchWav = false;                      // the sample instead of the oscillator
    const PunchSample* fPunchSample = nullptr;   // not owned
    double fPunchStep = 0;                       // positions of its table per internal sample
    double fPunchSkip = 0;                       // position it starts from
    long fPunchDelay = 0, fPunchFadeIn = 0;      // internal samples

    KickEnvelopes fEnvs;
    EnvelopeRunner fRun[1 + kStageCount];   // volume of the output, dry/wet of the stages
    bool fEnvOn = false;   // one of them is not flat
    EnvelopeRunner fBodyRun;   // volume of the body
    int fLinks = 0;        // parameters moved by the free curves: their slots (thumpstenTarget)
    int fLinkSlot[kTargetSlots] = {};
    EnvelopeRunner fCurveRun[kEnvCount];   // of the curves that move one
    bool fCurveUsed[kEnvCount] = {};
    bool fAttached[kParamCount] = {};
    double fEnvU0 = 0, fEnvScale = 0;
    long fEnvT0 = 0;

    long fI = 0, fTe = 0, fTailOut = 0;
    double fPhase = 0, fDecay = 1, fF = 0, fDf = 0, fFNext = 0;
    bool fWaveOn = false;   // Wave above 0: waveSample() instead of the sine
    int fWaveA = 0;         // Wave between the nodes fWaveA and fWaveA + 1,
    double fWaveMix = 0;    //   fWaveMix of the way
    double fBendTarget = 0, fBendCur = 0, fBendMul = 1, fBendK = 0;
    bool fGate = false, fActive = false;
};

// Rendered mode: the whole kick, note-off ignored, until the voice ends (Length + latency + 2
// samples).  compensate: drop the latency (display, WAV export: the kick starts at sample 0);
// otherwise the samples are those of a live voice from its start, latency included (what the
// plugin replays).  channel: see KickVoice::setChannel (0: the kick in mono).
static inline void renderKick(const float* const p, const double noteHz, const double fs,
                              std::vector<float>& out, const bool compensate, const unsigned factor = 0,
                              const KickEnvelopes* const env = nullptr,
                              const PunchSample* const punch = nullptr, const unsigned muted = 0,
                              const int channel = 0)
{
    KickVoice v;
    v.setChannel(channel);
    v.setPunchSample(punch);
    v.setMuted(muted);
    if (env != nullptr)
        v.setEnvelopes(*env);
    float q[kParamCount];
    std::memcpy(q, p, sizeof(q));
    q[kParamSustain] = 0.0f;
    v.start(q, noteHz, fs, factor);
    v.release();
    const long d = v.latency();
    out.assign(KickVoice::lengthSamples(p, fs, v.factor()) + d + 2, 0.0f);
    v.process(out.data(), static_cast<long>(out.size()));
    if (compensate)
        out.erase(out.begin(), out.begin() + d);
}

// Live mode: the same samples as renderKick (compensate false), the position where the live tail
// takes over and the voice at that position (gate open; Sustain as in p).  The plugin replays
// samples[0, tailStart), then copies `tail`, calls release() if the key is already up, and runs it.
// Stereo kick (KickVoice::stereo): the same for the right channel; otherwise `right` is empty.
struct RenderedKick
{
    std::vector<float> samples, right;
    long tailStart = 0;
    KickVoice tail, tailRight;

    bool stereo() const { return !right.empty(); }
};

static inline void renderKickAndTail(const float* const p, const double noteHz, const double fs,
                                     RenderedKick& r, const unsigned factor = 0,
                                     const KickEnvelopes* const env = nullptr,
                                     const PunchSample* const punch = nullptr, const unsigned muted = 0)
{
    float q[kParamCount];
    std::memcpy(q, p, sizeof(q));
    q[kParamMode] = kModeLive;
    const bool stereo = KickVoice::stereo(p, punch, muted, env);
    r.right.clear();
    for (int c = 0; c < (stereo ? 2 : 1); ++c)
    {
        std::vector<float>& x = c == 0 ? r.samples : r.right;
        KickVoice v;
        v.setChannel(stereo ? 2 * c - 1 : 0);
        v.setPunchSample(punch);
        v.setMuted(muted);
        if (env != nullptr)
            v.setEnvelopes(*env);
        v.start(q, noteHz, fs, factor);
        x.assign(KickVoice::lengthSamples(p, fs, v.factor()) + v.latency() + 2, 0.0f);
        // a Length shorter than the head: the whole kick is in the buffer (the tail never plays)
        r.tailStart = std::min(KickVoice::tailStartSamples(q, noteHz, fs, v.factor()), static_cast<long>(x.size()));
        v.process(x.data(), r.tailStart);
        (c == 0 ? r.tail : r.tailRight) = v;
        v.release();   // before the end of Hold: the kick without sustain
        v.process(x.data() + r.tailStart, static_cast<long>(x.size()) - r.tailStart);
    }
}

} // namespace thumpsten

#endif
