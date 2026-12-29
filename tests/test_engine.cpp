/*
 * Thumpsten - tests of the kick engine (native build, see ../build.sh; built twice: strict
 * options, and those DPF gives the plugin, -O3 -ffast-math).
 *
 * Copyright (C) 2026 Thumpsten authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 *  1. Latency: 57 samples at 44.1 and 48 kHz, 55 at 96 kHz, 47 at 192 kHz.
 *  2. Determinism: two renders are identical to the bit.
 *  3. Rendered == live: a live voice without sustain (note-off anywhere, odd blocks) gives the
 *     samples of the rendered kick, to the bit; with Sustain on and the note-off before the end
 *     of Hold (Glide 0), or before the start of the tail (Glide of the preset), too.
 *  4. Pitch of the tail = note * 2^(Tune / 12) within 0.05 % (clean) and 0.1 % (distorted), by
 *     zero crossings; start of the fall near Pitch start; Glide has no effect without a sustain
 *     (rendered: the same samples, to the bit).
 *  5. Aliasing: steady tail, hard clip +30 dB, note ~F1 at 48 kHz: the energy away from the
 *     harmonics of the note (exact measure, see inharmonicDb) is <= -90 dB of the total with
 *     the oversampling, and at least 30 dB more without it (F = 1).
 *  6. Sustain: the tail keeps its level and pitch while the key is down; after the note-off the
 *     kick lasts Length - Attack - Hold more, then the output is zero.
 *  7. Presets, at 44.1, 48, 96, 192 kHz: finite, peak <= 0 dBFS (clipper on), no DC, last sample
 *     of the fade ~ 0.
 *  8. Rate: the level envelope of a preset at 96 kHz matches that at 48 kHz (0.5 dB).
 *  9. Click: peak of the click alone == Click level (0.5 dB).
 * 10. FPU mode of the caller restored after process().
 * 11. Head pre-rendered + live tail (renderKickAndTail) == a voice live from the start, to the
 *     bit, with and without sustain, note-off before and after the start of the tail; its
 *     samples == renderKick.  Tail start: within Attack + Hold, pitch within a semitone there.
 *     11b-d. Length below the start of the tail: the tail start in the buffer; Length below
 *     Attack + Hold + Fade: Hold ends where the fade-out starts, the sustain holds; Length below
 *     Attack + Fade: the kick lasts Attack + Fade, held at full level.
 * 12. Bend of the live tail: +12 / -12 semitones double / halve the frequency (0.2 %), reached
 *     in ~5 ms; setBend(0) changes nothing (to the bit).
 * 13. Glide of a sustain: -12 semitones in Glide time from the start of the tail (halfway at
 *     half the time, 1 %), then held, after the note-off too; note-off before the end of the
 *     glide: the pitch stays where it is.
 * 14. Legato (setNote): +7 / -5 semitones reached in Portamento, halfway at half the time (1 %);
 *     Portamento 0: at once; setNote() to the same note changes nothing (to the bit); back to
 *     the first note.
 * 15. Automation (setLiveParams): the same values change nothing (to the bit); Output -12 dB:
 *     the level falls by 12 dB (0.2 dB), 90 % of it within 12 ms; high cut, low cut, peak and
 *     drives swept on and off while the tail plays: finite, no burst (peak <= 1.05 x that
 *     without automation); high cut 20 kHz -> 800 Hz: no zipper (energy above 8 kHz over the
 *     move below that without automation).
 * 16. Punch (kick with the punch minus kick without, clipper off): Post, peak == Punch level
 *     (0.5 dB), sine and triangle (saw and square into CLIP: -0.5 to +1 dB, overshoot of their edges), Start 500 Hz, Decay 500 ms (Level: the envelope at the start;
 *     the corners of the triangle within the band kept); the same for two notes and with a sustain held (independent of
 *     the note, not held); pitch near Punch start at the start (3 %) and at Punch end later (1 %);
 *     level -30 dB half a Punch decay later (0.5 dB); Tone 500 Hz: -20 dB at least on a 5 kHz
 *     start; level at its minimum: the other punch settings change nothing (to the bit).  Pre,
 *     every preset: finite, peak <= 0 dBFS, rendered == live and head + live tail == live (bit).
 * 17. Attack 200 ms (its maximum): -6 dB at 100 ms (raised cosine, 0.5 dB).
 * 18. Release: at its minimum, equal to Decay, without a sustain (rendered and live) or with the
 *     note-off within Hold, the same samples as without it (to the bit); Release 4 x Decay
 *     after a sustain: -30 dB half a Release after the note-off (0.5 dB), the kick ends
 *     4 x (Length - Attack - Hold) after it; Release Decay / 4: ends a quarter of that after it,
 *     the level falling all the way (no step at the note-off, last sample of the fade ~ 0).
 * 19. Volume envelope (UserEnvelope): points, insertion, tension bowing up or down, text read
 *     back to the bit, invalid text flat, sanitized; flat: kicks identical to the bit; at 0:
 *     silence; clipper off: the kick times the envelope (ramp and curved segments over 3 s, 1 %);
 *     head + live tail == live and == renderKick, held by the sustain (0.5 dB); stretched and
 *     continuous after the note-off of a held tail with Release; with stage envelopes too.
 * 20. Dry/wet of the stages (KickEnvelopes): text read back, unknown key ignored, invalid: flat;
 *     wet 0 on a stage == the stage OFF (to the bit); wet 0.5, the rest linear: the mean of the
 *     kicks with and without the stage (1e-5).
 * 21. Punch from a WAV file (PunchSample): PCM and float formats, silence before the onset dropped,
 *     0.3 s kept, 96 kHz brought to 48 without folding, invalid files and texts refused; played
 *     at Punch level at any rate (a 1 kHz cosine, 1.2 % of full scale), Punch route, Punch shift, Punch decay; no sample: no
 *     punch (bit); rendered == live == head + live tail, every preset, both routes (bit).
 * 22. Elements muted (Listening): masks, text; each one the same kick as its own setting off (bit), head
 *     + live tail too; sources all muted: silence.
 * 23. Hard clipper: nothing below 0 dBFS (bit); above, peak 0 dBFS, louder than the soft one;
 *     aliasing < -80 dB.
 * 27. Waves (waveSample): values off the edges, fundamental in phase with the sine (amplitudes 8/pi^2, 2/pi,
 *     4/pi, 1 %); clean steady tail at 703 Hz: aliasing (inharmonic energy) <= -90 dB (saw, square: polyBLEP;
 *     triangle naive); the sub takes the sine (square: the fundamental with the sub alone that of the
 *     sine, 0.1 dB; without the sub, 20 log10(4/pi) more); every preset at Wave 0.5 to 3: finite, peak
 *     <= 0 dBFS, rendered == head + live tail (bit).
 * 30. Equalizer of the stages (bells 2 to 4): gain 0, the frequencies and Qs change nothing (bit); each bell of
 *     each stage alone, then all the filters of a stage: the level of a steady clean tail changes as
 *     stageResponse() says (0.05 dB); every preset with the bells on: finite, peak <= 0 dBFS, rendered == head +
 *     live tail (bit); automation: a bell switched on while the tail plays has no burst and reaches its level
 *     (0.05 dB), then the level without it once back to 0 dB.
 * 31. Free curves: symbols and values of the targets; a constant curve ==
 *     the knob at its value (bit), whatever the knob and its automation; a curve on a stage off, or not attached:
 *     nothing (bit); one curve for four targets, each at its bottom or top (bit); a gain ramp on a bell: the level follows it (0.1 dB); every preset with six curves: finite,
 *     peak <= 0 dBFS, rendered == head + live tail (bit); held by a sustain; no burst.
 */
#include "KickEngine.hpp"

#include <complex>
#include <cstdio>
#include <cstring>
#include <string>

using namespace thumpsten;

static int gFailures = 0, gChecks = 0;

static void check(const bool ok, const std::string& what)
{
    ++gChecks;
    if (!ok)
    {
        ++gFailures;
        std::printf("FAIL %s\n", what.c_str());
    }
}

static std::string fmt(const char* f, double a, double b = 0.0, double c = 0.0)
{
    char s[256];
    std::snprintf(s, sizeof(s), f, a, b, c);
    return s;
}

static void defaults(float* p) { thumpstenDefaults(p); }

// envelopes with only the volume of the output set
static KickEnvelopes outputOnly(const UserEnvelope& e)
{
    KickEnvelopes k;
    k.e[kEnvOutput] = e;
    return k;
}

// a free curve (kEnvCurve1 + k) attached to a target
static UserEnvelope& attach(KickEnvelopes& k, const int curve, const int target)
{
    k.attach(thumpstenTargetSlot(target), kEnvCurve1 + curve);
    return k.e[kEnvCurve1 + curve];
}

// clean sine kick: no stage, no click, no clipper
static void clean(float* p)
{
    defaults(p);
    p[kParamShape1] = kShapeOff;
    p[kParamShape2] = kShapeOff;
    p[kParamClickLevel] = -60.0f;
    p[kParamClipper] = 0.0f;
}

// mean frequency between t0 and t1 (s), rising zero crossings with sub-sample positions
static double zcFrequency(const std::vector<float>& x, const double fs, const double t0, const double t1)
{
    double first = -1.0, last = -1.0;
    int count = 0;
    const long a = static_cast<long>(t0 * fs), b = std::min<long>(static_cast<long>(t1 * fs), x.size() - 1);
    for (long i = a; i < b; ++i)
        if (x[i] < 0.0f && x[i + 1] >= 0.0f)
        {
            const double pos = i + x[i] / (static_cast<double>(x[i]) - x[i + 1]);
            if (first < 0.0)
                first = pos;
            else
                ++count;
            last = pos;
        }
    return count > 0 ? count * fs / (last - first) : 0.0;
}

static double rms(const std::vector<float>& x, const long a, const long b)
{
    double s = 0.0;
    for (long i = a; i < b; ++i)
        s += static_cast<double>(x[i]) * x[i];
    return std::sqrt(s / std::max(1L, b - a));
}

static void fft(std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const std::complex<double> w = std::polar(1.0, -2.0 * M_PI / len);
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> wk = 1.0;
            for (size_t k = 0; k < len / 2; ++k)
            {
                const std::complex<double> u = a[i + k], v = a[i + k + len / 2] * wk;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                wk *= w;
            }
        }
    }
}

// energy away from the harmonics / total, dB.  The note is f0 = fs * kCycles / kN: exactly
// kCycles periods in kN samples, so that with a rectangular window the harmonics fall exactly on
// the bins multiple of kCycles, and aliases (at |k f0 - m fs|, bins |kCycles k - kN m|) on the
// others, except when m is a multiple of 15: an exact measure, no leakage.  Up to 20 kHz only:
// the transition band of the decimation (22.4-25.6 kHz at 48 kHz) lets a little through, folded
// above 22 kHz.
static const size_t kN = 65536, kCycles = 60;

static double inharmonicDb(const std::vector<float>& x, const long start)
{
    std::vector<std::complex<double>> a(kN);
    for (size_t i = 0; i < kN; ++i)
        a[i] = x[start + i];
    fft(a);
    double total = 0.0, off = 0.0;
    for (size_t k = 1; k < kN * 20000 / 48000; ++k)
    {
        const double e = std::norm(a[k]);
        total += e;
        if (k % kCycles != 0)
            off += e;
    }
    return 10.0 * std::log10(off / total);
}

// the same samples, the longer one only followed by zeros (outputs cut in blocks of different sizes)
static bool sameKick(const std::vector<float>& a, const std::vector<float>& b)
{
    const size_t n = std::min(a.size(), b.size());
    if (std::memcmp(a.data(), b.data(), n * sizeof(float)) != 0)
        return false;
    const std::vector<float>& l = a.size() > b.size() ? a : b;
    for (size_t i = n; i < l.size(); ++i)
        if (l[i] != 0.0f)
            return false;
    return true;
}

// live voice: key held for `held` host samples (counted from the start), blocks of `block`
static std::vector<float> live(const float* p, const double hz, const double fs, const long held,
                               const int block, const bool sustain)
{
    float q[kParamCount];
    std::memcpy(q, p, sizeof(q));
    q[kParamMode] = kModeLive;
    q[kParamSustain] = sustain ? 1.0f : 0.0f;
    KickVoice v;
    v.start(q, hz, fs);
    std::vector<float> out;
    std::vector<float> buf(block);
    long done = 0;
    while (v.active())
    {
        // note-off exactly at `held`: split the block there
        long n = block;
        if (done < held && done + n > held)
            n = held - done;
        if (done >= held)
            v.release();
        v.process(buf.data(), n);
        out.insert(out.end(), buf.begin(), buf.begin() + n);
        done += n;
    }
    return out;
}

int main()
{
    const double f1 = midiToHz(29.0);   // F1, 43.65 Hz
    float p[kParamCount];

    // 1. latency
    check(KickVoice::latencyFor(44100) == 57 && KickVoice::latencyFor(48000) == 57,
          fmt("latency 44.1/48 kHz: %g %g", KickVoice::latencyFor(44100), KickVoice::latencyFor(48000)));
    check(KickVoice::latencyFor(96000) == 55, fmt("latency 96 kHz: %g", KickVoice::latencyFor(96000)));
    check(KickVoice::latencyFor(192000) == 47, fmt("latency 192 kHz: %g", KickVoice::latencyFor(192000)));

    // 2. determinism
    for (int pr = 0; pr < kThumpstenPresetCount; ++pr)
    {
        thumpstenApplyPreset(pr, p);
        std::vector<float> a, b;
        renderKick(p, f1, 48000, a, false);
        renderKick(p, f1, 48000, b, false);
        check(a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * 4) == 0,
              std::string("determinism, preset ") + kThumpstenPresets[pr].name);
    }

    // 3. rendered == live
    for (int pr = 0; pr < kThumpstenPresetCount; ++pr)
    {
        thumpstenApplyPreset(pr, p);
        std::vector<float> r;
        renderKick(p, f1, 48000, r, false);
        const long len = static_cast<long>(r.size());
        for (const long held : { 1L, 4800L, len / 2, len + 1000 })
        {
            const std::vector<float> l = live(p, f1, 48000, held, 37, false);
            const bool same = l.size() >= r.size() && std::memcmp(l.data(), r.data(), r.size() * 4) == 0;
            bool zeros = true;
            for (size_t i = r.size(); i < l.size(); ++i)
                zeros = zeros && l[i] == 0.0f;
            check(same && zeros, fmt("rendered == live without sustain, preset %g, note-off %g", pr, held));
        }
        // sustain, note-off before the start of the tail: the same kick
        const long early = KickVoice::tailStartSamples(p, f1, 48000) / 2;
        const std::vector<float> s = live(p, f1, 48000, early, 64, true);
        check(s.size() >= r.size() && std::memcmp(s.data(), r.data(), r.size() * 4) == 0,
              fmt("sustain released before the tail == rendered, preset %g", pr));
        // Glide 0, note-off before the end of Hold: the same kick
        p[kParamGlide] = 0.0f;
        renderKick(p, f1, 48000, r, false);
        const long inHold = std::lround((p[kParamAttack] + p[kParamHold]) * 1e-3 * 48000) / 2;
        const std::vector<float> s0 = live(p, f1, 48000, inHold, 64, true);
        check(s0.size() >= r.size() && std::memcmp(s0.data(), r.data(), r.size() * 4) == 0,
              fmt("sustain released within Hold == rendered, Glide 0, preset %g", pr));
    }

    // 4. pitch
    for (const double tune : { 0.0, 7.0, -5.0 })
    {
        clean(p);
        p[kParamTune] = static_cast<float>(tune);
        p[kParamPitchTime] = 5.0f;
        p[kParamHold] = 600.0f;
        p[kParamLength] = 800.0f;
        std::vector<float> x;
        renderKick(p, f1, 48000, x, true);
        const double want = f1 * std::pow(2.0, tune / 12.0);
        const double got = zcFrequency(x, 48000, 0.15, 0.55);
        check(std::fabs(got / want - 1.0) < 5e-4, fmt("clean tail, tune %g: %g Hz, want %g", tune, got, want));
        // distorted: soft then hard (monotonic shapers keep the zero crossings)
        p[kParamShape1] = kShapeSoft;
        p[kParamDrive1] = 24.0f;
        p[kParamShape2] = kShapeHard;
        p[kParamDrive2] = 12.0f;
        p[kParamClipper] = 1.0f;
        renderKick(p, f1, 48000, x, true);
        const double gd = zcFrequency(x, 48000, 0.15, 0.55);
        check(std::fabs(gd / want - 1.0) < 1e-3, fmt("distorted tail, tune %g: %g Hz, want %g", tune, gd, want));
    }
    {
        clean(p);
        p[kParamPitchStart] = 3000.0f;
        p[kParamPitchTime] = 30.0f;
        std::vector<float> x;
        renderKick(p, f1, 48000, x, true);
        const double got = zcFrequency(x, 48000, 0.0, 0.002);
        const double want = KickVoice::oscillatorFrequency(p, f1, 0.001);
        check(std::fabs(got / want - 1.0) < 0.05, fmt("start of the fall: %g Hz, want %g", got, want));
        // Glide: no effect without a sustain
        for (int pr = 0; pr < kThumpstenPresetCount; ++pr)
        {
            thumpstenApplyPreset(pr, p);
            std::vector<float> a, b;
            p[kParamGlide] = 0.0f;
            renderKick(p, f1, 48000, a, false);
            p[kParamGlide] = -7.0f;
            renderKick(p, f1, 48000, b, false);
            check(a == b, fmt("Glide without sustain changes nothing, preset %g", pr));
        }
    }

    // 5. aliasing
    {
        const double f0 = 48000.0 * kCycles / kN;   // 43.95 Hz
        clean(p);
        p[kParamPitchTime] = 1.0f;
        p[kParamHold] = 1700.0f;
        p[kParamLength] = 1900.0f;
        p[kParamShape1] = kShapeHard;
        p[kParamDrive1] = 30.0f;
        std::vector<float> x8, x1;
        renderKick(p, f0, 48000, x8, true);
        renderKick(p, f0, 48000, x1, true, 1);
        const long start = 9600;   // 200 ms: pitch fall and filters settled
        const double a8 = inharmonicDb(x8, start), a1 = inharmonicDb(x1, start);
        std::printf("aliasing (inharmonic energy): x8 %.1f dB, x1 %.1f dB\n", a8, a1);
        check(a8 <= -90.0, fmt("aliasing with oversampling: %g dB", a8));
        check(a1 - a8 >= 30.0, fmt("aliasing x1 %g dB vs x8 %g dB", a1, a8));
    }

    // 6. sustain
    {
        thumpstenApplyPreset(1, p);   // Euphoric
        p[kParamGlide] = 0.0f;
        const double fs = 48000;
        const long held = std::lround(1.0 * fs);   // key down 1 s
        const std::vector<float> s = live(p, f1, fs, held, 64, true);
        const int d = KickVoice::latencyFor(fs);
        const long ah = std::lround((p[kParamAttack] + p[kParamHold]) * 1e-3 * fs);
        const long len = KickVoice::lengthSamples(p, fs);
        // level and pitch held between the end of Hold and the note-off
        const double r1 = rms(s, d + ah + 2400, d + ah + 7200), r2 = rms(s, d + held - 7200, d + held);
        check(std::fabs(20.0 * std::log10(r2 / r1)) < 0.5, fmt("sustain level: %g then %g", r1, r2));
        const double fA = zcFrequency(s, fs, (d + ah + 2400) / fs, (d + ah + 12000) / fs);
        const double fB = zcFrequency(s, fs, (d + held - 9600.0) / fs, (d + held) / fs);
        check(std::fabs(fB / fA - 1.0) < 2e-3, fmt("sustain pitch: %g then %g Hz", fA, fB));
        // end: the kick lasts length - (attack + hold) after the note-off
        const long end = held + (len - ah);
        long lastNonZero = -1;
        for (long i = 0; i < static_cast<long>(s.size()); ++i)
            if (s[i] != 0.0f)
                lastNonZero = i;
        check(std::labs(lastNonZero - (end + d)) <= d + 2,
              fmt("sustain end: last sample %g, want ~%g", lastNonZero, end + d));
        double tailPeak = 0.0;
        for (long i = end - 2400; i < end - 480; ++i)
            tailPeak = std::max(tailPeak, std::fabs(static_cast<double>(s[i + d])));
        check(tailPeak > 1e-3, fmt("sustain: the release is heard (%g)", tailPeak));
    }

    // 7. presets at four rates
    for (const double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (int pr = 0; pr < kThumpstenPresetCount; ++pr)
        {
            thumpstenApplyPreset(pr, p);
            std::vector<float> x;
            renderKick(p, f1, fs, x, true);
            bool finite = true;
            double peak = 0.0, mean = 0.0;
            for (const float v : x)
            {
                finite = finite && std::isfinite(v);
                peak = std::max(peak, std::fabs(static_cast<double>(v)));
                mean += v;
            }
            mean /= x.size();
            const std::string what = std::string(kThumpstenPresets[pr].name) + fmt(" at %g Hz", fs);
            check(finite, "finite: " + what);
            check(peak <= 1.0 && peak > 0.1, fmt("peak %g: ", peak) + what);
            check(std::fabs(mean) < 0.01, fmt("DC %g: ", mean) + what);
            check(std::fabs(x.back()) < 1e-4, fmt("last sample %g: ", x.back()) + what);
        }

    // 8. rate independence of the level envelope (10 ms windows above -40 dBFS)
    for (int pr = 1; pr < kThumpstenPresetCount; ++pr)
    {
        thumpstenApplyPreset(pr, p);
        std::vector<float> a, b;
        renderKick(p, f1, 48000, a, true);
        renderKick(p, f1, 96000, b, true);
        double worst = 0.0;
        for (long w = 0; (w + 1) * 480 <= static_cast<long>(a.size()) - 480; ++w)
        {
            const double ra = rms(a, w * 480, (w + 1) * 480), rb = rms(b, w * 960, (w + 1) * 960);
            if (ra > 0.01)
                worst = std::max(worst, std::fabs(20.0 * std::log10(rb / ra)));
        }
        check(worst < 0.5, fmt("48 vs 96 kHz, preset %g: %g dB", pr, worst));
    }

    // 9. click level: kick with the click minus kick without
    for (const float level : { -6.0f, -20.0f })
    {
        defaults(p);
        p[kParamClipper] = 0.0f;
        p[kParamClickLevel] = level;
        std::vector<float> with, without;
        renderKick(p, f1, 48000, with, true);
        p[kParamClickLevel] = -60.0f;
        renderKick(p, f1, 48000, without, true);
        double peak = 0.0;
        for (size_t i = 0; i < with.size(); ++i)
            peak = std::max(peak, std::fabs(static_cast<double>(with[i]) - without[i]));
        const double db = 20.0 * std::log10(peak);
        check(std::fabs(db - level) < 0.5, fmt("click level %g dB: %g dB", level, db));
    }

    // 11. head + live tail
    for (int pr = 0; pr < kThumpstenPresetCount; ++pr)
        for (const bool sustain : { false, true })
        {
            thumpstenApplyPreset(pr, p);
            p[kParamSustain] = sustain ? 1.0f : 0.0f;
            RenderedKick rk;
            renderKickAndTail(p, f1, 48000, rk);
            std::vector<float> r;
            renderKick(p, f1, 48000, r, false);
            check(rk.samples == r, fmt("renderKickAndTail samples == renderKick, preset %g, sustain %g", pr, sustain));
            const long ah = std::lround((p[kParamAttack] + p[kParamHold]) * 1e-3 * 48000);
            check(rk.tailStart <= ah, fmt("tail start %g <= attack + hold %g", rk.tailStart, ah));
            const double t = rk.tailStart / 48000.0;
            const double ratio = KickVoice::oscillatorFrequency(p, f1, t) / f1;
            check(rk.tailStart == ah || std::fabs(12.0 * std::log2(ratio)) <= 1.0 + 1e-9,
                  fmt("pitch at the tail start: %g semitones", 12.0 * std::log2(ratio)));
            for (const long held : { rk.tailStart / 2, rk.tailStart + 3000, 40000L })
            {
                const std::vector<float> full = live(p, f1, 48000, held, 37, sustain);
                std::vector<float> hyb(rk.samples.begin(), rk.samples.begin() + rk.tailStart);
                KickVoice v = rk.tail;
                long done = rk.tailStart;
                std::vector<float> buf(37);
                while (v.active())
                {
                    long n = 37;
                    if (done < held && done + n > held)
                        n = held - done;
                    if (done >= held)
                        v.release();
                    v.process(buf.data(), n);
                    hyb.insert(hyb.end(), buf.begin(), buf.begin() + n);
                    done += n;
                }
                check(sameKick(hyb, full), fmt("head + live tail == live, preset %g, sustain %g, note-off %g", pr, sustain, held));
            }
        }

    // 11b. Length shorter than the head: the tail start stays in the buffer (it was past its end)
    for (int pr = 0; pr < kThumpstenPresetCount; ++pr)
    {
        thumpstenApplyPreset(pr, p);
        p[kParamLength] = kThumpstenParams[kParamLength].min;
        RenderedKick rk;
        renderKickAndTail(p, f1, 48000, rk);
        std::vector<float> r;
        renderKick(p, f1, 48000, r, false);
        check(rk.tailStart <= static_cast<long>(rk.samples.size()) && rk.samples == r,
              fmt("short length: tail start %g in the buffer, preset %g", rk.tailStart, pr));
    }

    // 11c. Length shorter than Attack + Hold + Fade: Hold ends where the fade-out starts, so the
    // sustain holds the tail; the kick released at once is the rendered one
    for (int pr = 0; pr < kThumpstenPresetCount; ++pr)
    {
        if (std::strcmp(kThumpstenPresets[pr].name, "Hihat") == 0 || std::strcmp(kThumpstenPresets[pr].name, "Clap") == 0)
            continue;   // their body cut by the filters of stage 1: no tail to hold
        thumpstenApplyPreset(pr, p);
        p[kParamLength] = 100.0f;
        p[kParamFade] = 10.0f;
        const long fadeStart = std::lround((100.0 - 10.0) * 1e-3 * 48000);
        const long ah = std::lround(p[kParamAttack] * 1e-3 * 48000) + KickVoice::holdSamples(p, 48000) / KickVoice::oversamplingFor(48000);
        check(std::labs(ah - fadeStart) <= 1 || ah < fadeStart, fmt("end of hold %g <= start of the fade %g, preset %g", ah, fadeStart, pr));
        std::vector<float> r;
        renderKick(p, f1, 48000, r, false);
        check(sameKick(live(p, f1, 48000, 0, 37, true), r), fmt("short length, released at once == rendered, preset %g", pr));
        const std::vector<float> held = live(p, f1, 48000, 24000, 37, true);   // 500 ms
        double peak = 0.0, late = 0.0;
        for (const float x : held)
            peak = std::max(peak, static_cast<double>(std::fabs(x)));
        for (long i = 19200; i < 21600; ++i)   // 400-450 ms, the key down
            late = std::max(late, static_cast<double>(std::fabs(held[i])));
        check(held.size() > 24000 && late > 0.1 * peak,
              fmt("short length, sustain holds: %g dB at 400 ms, preset %g", 20.0 * std::log10(late / peak + 1e-30), pr));
    }

    // 11d. Length shorter than Attack + Fade: the kick lasts Attack + Fade, the sustain holds it at
    // full level (the attack ends before the fade-out starts)
    for (const float fade : { 10.0f, 100.0f })
    {
        thumpstenDefaults(p);
        p[kParamAttack] = 100.0f;
        p[kParamLength] = 50.0f;
        p[kParamFade] = fade;
        const double fs = 48000;
        const unsigned factor = KickVoice::oversamplingFor(fs);
        const long af = std::lround(100e-3 * fs * factor) + std::lround(fade * 1e-3 * fs * factor);
        check(KickVoice::lengthSamples(p, fs) == (af + factor - 1) / factor && KickVoice::holdSamples(p, fs) == 0,
              fmt("length %g = attack + fade, fade %g", KickVoice::lengthSamples(p, fs), fade));
        std::vector<float> r;
        renderKick(p, f1, fs, r, false);
        check(static_cast<long>(r.size()) == KickVoice::lengthSamples(p, fs) + KickVoice::latencyFor(fs) + 2,
              fmt("rendered kick of attack + fade, fade %g", fade));
        const std::vector<float> held = live(p, f1, fs, 24000, 37, true);
        const int d = KickVoice::latencyFor(fs);
        const double r1 = rms(held, d + 6000, d + 9600), r2 = rms(held, d + 19200, d + 22800);
        check(std::fabs(20.0 * std::log10(r2 / r1)) < 1.0,
              fmt("sustain at full level after the attack: %g then %g, fade %g", r1, r2, fade));
    }

    // 12. bend
    {
        thumpstenApplyPreset(1, p);   // Euphoric
        p[kParamGlide] = 0.0f;
        p[kParamSustain] = 1.0f;
        p[kParamMode] = kModeLive;
        const double fs = 48000;
        for (const double bend : { 12.0, -12.0, 0.0 })
        {
            KickVoice v, ref;
            v.start(p, f1, fs);
            ref.start(p, f1, fs);
            std::vector<float> a(96000), b(96000);
            v.process(a.data(), 24000);       // 0.5 s held, then the bend
            ref.process(b.data(), 24000);
            v.setBend(bend);
            v.process(a.data() + 24000, 72000);
            ref.process(b.data() + 24000, 72000);
            if (bend == 0.0)
            {
                check(a == b, "setBend(0) changes nothing");
                continue;
            }
            const double f0 = zcFrequency(a, fs, 0.3, 0.5), fb = zcFrequency(a, fs, 0.55, 1.5);
            const double want = std::pow(2.0, bend / 12.0);
            check(std::fabs(fb / f0 / want - 1.0) < 2e-3, fmt("bend %g: ratio %g, want %g", bend, fb / f0, want));
            // halfway after ~3.5 ms (time constant 5 ms: 50 % at 3.47 ms): measured over 2 periods
            // later than that, the frequency is past 90 % of the change by 12 ms
            const double f12 = zcFrequency(a, fs, 0.5 + 0.012, 0.5 + 0.012 + 2.0 / (f0 * std::max(1.0, want)));
            const double done = std::log2(f12 / f0) / std::log2(want);
            check(done > 0.9, fmt("bend %g: %g of the change after 12 ms", bend, done));
        }
    }

    // a clean sustained tail (live, Sustain on): the pitch is easy to follow
    const auto sustained = [&](float* q) {
        clean(q);
        q[kParamMode] = kModeLive;
        q[kParamSustain] = 1.0f;
        q[kParamPitchTime] = 2.0f;
        q[kParamHold] = 50.0f;
        q[kParamAttack] = 0.5f;
    };
    // runs v for n host samples, appended to out
    const auto run = [](KickVoice& v, std::vector<float>& out, const long n) {
        const size_t a = out.size();
        out.resize(a + n);
        v.process(out.data() + a, n);
    };

    // 13. glide of a sustain
    {
        const double fs = 48000, f0 = 200.0;
        sustained(p);
        p[kParamGlide] = -12.0f;
        p[kParamGlideTime] = 400.0f;
        const double ah = KickVoice::tailStartSamples(p, f0, fs) / fs;   // start of the tail
        check(ah > 0.0 && ah < 0.03, fmt("start of the tail %g s", ah));
        const double d = KickVoice::latencyFor(fs) / fs;
        KickVoice v;
        v.start(p, f0, fs);
        std::vector<float> x;
        run(v, x, std::lround((ah + 0.6) * fs));   // held 0.6 s past the start of the tail
        v.release();
        run(v, x, std::lround(0.2 * fs));
        for (const double t : { 0.1, 0.2, 0.3 })
        {
            const double g = zcFrequency(x, fs, d + ah + t - 0.01, d + ah + t + 0.01);
            const double w = f0 * std::pow(2.0, -t / 0.4);
            check(std::fabs(g / w - 1.0) < 0.01, fmt("glide at %g s: %g Hz, want %g", t, g, w));
        }
        const double gEnd = zcFrequency(x, fs, d + ah + 0.45, d + ah + 0.6);
        check(std::fabs(gEnd / (f0 / 2.0) - 1.0) < 2e-3, fmt("glide reached: %g Hz", gEnd));
        const double gRel = zcFrequency(x, fs, d + ah + 0.62, d + ah + 0.75);
        check(std::fabs(gRel / (f0 / 2.0) - 1.0) < 2e-3, fmt("glide kept after the note-off: %g Hz", gRel));
        // note-off halfway: the pitch stays there
        KickVoice w;
        w.start(p, f0, fs);
        std::vector<float> y;
        run(w, y, std::lround((ah + 0.2) * fs));
        w.release();
        run(w, y, std::lround(0.2 * fs));
        const double gHalf = zcFrequency(y, fs, d + ah + 0.22, d + ah + 0.35);
        const double want = f0 * std::pow(2.0, -0.5);
        check(std::fabs(gHalf / want - 1.0) < 0.01, fmt("glide stopped by the note-off: %g Hz, want %g", gHalf, want));
    }

    // 14. legato
    {
        const double fs = 48000, f0 = 100.0;
        sustained(p);
        p[kParamPortamento] = 100.0f;
        const double d = KickVoice::latencyFor(fs) / fs;
        for (const double st : { 7.0, -5.0 })
        {
            KickVoice v;
            v.start(p, f0, fs);
            std::vector<float> x;
            run(v, x, std::lround(0.3 * fs));
            v.setNote(f0 * std::pow(2.0, st / 12.0));
            run(v, x, std::lround(0.4 * fs));
            v.setNote(f0);   // the new key released: back to the first one
            run(v, x, std::lround(0.4 * fs));
            const double half = zcFrequency(x, fs, d + 0.3 + 0.04, d + 0.3 + 0.06);
            const double wantHalf = f0 * std::pow(2.0, st / 24.0);
            check(std::fabs(half / wantHalf - 1.0) < 0.01, fmt("legato %g: %g Hz halfway, want %g", st, half, wantHalf));
            const double end = zcFrequency(x, fs, d + 0.45, d + 0.7);
            const double wantEnd = f0 * std::pow(2.0, st / 12.0);
            check(std::fabs(end / wantEnd - 1.0) < 2e-3, fmt("legato %g: %g Hz, want %g", st, end, wantEnd));
            const double back = zcFrequency(x, fs, d + 0.85, d + 1.1);
            check(std::fabs(back / f0 - 1.0) < 2e-3, fmt("legato %g, back: %g Hz", st, back));
        }
        // portamento 0: at once
        p[kParamPortamento] = 0.0f;
        KickVoice v, ref;
        v.start(p, f0, fs);
        ref.start(p, f0, fs);
        std::vector<float> x, r;
        run(v, x, std::lround(0.3 * fs));
        run(ref, r, std::lround(0.3 * fs));
        v.setNote(2.0 * f0);
        run(v, x, std::lround(0.1 * fs));
        const double jump = zcFrequency(x, fs, d + 0.302, d + 0.4);
        check(std::fabs(jump / (2.0 * f0) - 1.0) < 2e-3, fmt("portamento 0: %g Hz", jump));
        // same note: nothing changes
        ref.setNote(f0);
        run(ref, r, std::lround(0.3 * fs));
        KickVoice plain;
        plain.start(p, f0, fs);
        std::vector<float> q;
        run(plain, q, std::lround(0.6 * fs));
        check(q == r, "setNote to the same note changes nothing");
    }

    // 15. automation
    {
        const double fs = 48000;
        thumpstenApplyPreset(1, p);   // Euphoric, live, sustained
        p[kParamMode] = kModeLive;
        p[kParamSustain] = 1.0f;
        // the same values: nothing changes
        {
            KickVoice v, ref;
            v.start(p, f1, fs);
            ref.start(p, f1, fs);
            std::vector<float> x, r;
            run(v, x, 12000);
            v.setLiveParams(p);
            run(v, x, 24000);
            run(ref, r, 36000);
            check(x == r, "setLiveParams with the same values changes nothing");
        }
        // Output -12 dB, clipper off (the level is linear)
        {
            float q[kParamCount];
            std::memcpy(q, p, sizeof(q));
            q[kParamClipper] = 0.0f;
            q[kParamOutput] = -6.0f;
            KickVoice v;
            v.start(q, f1, fs);
            std::vector<float> x;
            run(v, x, 24000);
            q[kParamOutput] = -18.0f;
            v.setLiveParams(q);
            run(v, x, 24000);
            const long per = std::lround(fs / f1);
            const double before = rms(x, 24000 - 8 * per, 24000), after = rms(x, 36000, 36000 + 8 * per);
            const double db = 20.0 * std::log10(after / before);
            check(std::fabs(db + 12.0) < 0.2, fmt("Output automated: %g dB, want -12", db));
            const double at12 = rms(x, 24000 + 576, 24000 + 576 + per);
            const double done = 20.0 * std::log10(at12 / before) / -12.0;
            check(done > 0.85, fmt("Output automated: %g of the change after 12 ms", done));
        }
        // filters and drives swept on and off
        {
            KickVoice v, ref;
            v.start(p, f1, fs);
            ref.start(p, f1, fs);
            std::vector<float> x, r;
            run(v, x, 12000);
            run(ref, r, 12000);
            float q[kParamCount];
            std::memcpy(q, p, sizeof(q));
            const int sweeps[][2] = { { kParamHighCut1, 0 }, { kParamLowCut2, 1 }, { kParamPeakGain3, 2 },
                                      { kParamDrive2, 3 }, { kParamHighCut1, 4 }, { kParamLowCut2, 5 } };
            for (const auto& sw : sweeps)
            {
                const int k = sw[0];
                switch (sw[1])
                {
                case 0: q[k] = 300.0f; break;     // high cut on, low
                case 1: q[k] = 400.0f; break;     // low cut on, high
                case 2: q[k] = 12.0f; break;      // peak on
                case 3: q[k] = 30.0f; break;      // drive up
                case 4: q[k] = kThumpstenParams[k].max; break;   // high cut off
                default: q[k] = kThumpstenParams[k].min; break;  // low cut off
                }
                v.setLiveParams(q);
                run(v, x, 4800);
                run(ref, r, 4800);
            }
            bool finite = true;
            double peak = 0.0, peakRef = 0.0;
            for (size_t i = 0; i < x.size(); ++i)
            {
                finite = finite && std::isfinite(x[i]);
                peak = std::max(peak, std::fabs(static_cast<double>(x[i])));
                peakRef = std::max(peakRef, std::fabs(static_cast<double>(r[i])));
            }
            check(finite, "automation of filters and drives: finite");
            // the high cut going down (from x[12000 + latency]): its first 10 ms
            const auto highs = [](const std::vector<float>& y, const long a) {
                std::vector<std::complex<double>> w(512);
                for (int i = 0; i < 512; ++i)
                    w[i] = y[a + i] * (0.5 - 0.5 * std::cos(2.0 * M_PI * i / 512));
                fft(w);
                double e = 0.0;
                for (int k = 512 * 8000 / 48000; k < 256; ++k)
                    e += std::norm(w[k]);
                return e;
            };
            const long a = 12000 + KickVoice::latencyFor(fs);
            const double eAuto = highs(x, a), eRef = highs(r, a);
            check(eAuto < eRef, fmt("high cut moving: energy above 8 kHz %g dB re without automation",
                                    10.0 * std::log10(eAuto / eRef)));
            check(peak <= 1.05 * peakRef, fmt("automation of filters and drives: peak %g, without %g", peak, peakRef));
        }
    }

    // 16. punch
    {
        // the punch alone (Post: added after the stages, linear without the clipper)
        auto punchAlone = [&](float* q, const double hz, const long held) {
            q[kParamClipper] = 0.0f;
            if (q[kParamPunchRoute] != kIntoClipper)   // CLIP kept: saw and square
                q[kParamPunchRoute] = kIntoOutput;
            std::vector<float> with, without;
            if (held < 0)
                renderKick(q, hz, 48000, with, true);
            else
                with = live(q, hz, 48000, held, 64, true);
            const float level = q[kParamPunchLevel];
            q[kParamPunchLevel] = kThumpstenParams[kParamPunchLevel].min;
            if (held < 0)
                renderKick(q, hz, 48000, without, true);
            else
                without = live(q, hz, 48000, held, 64, true);
            q[kParamPunchLevel] = level;
            std::vector<float> d(std::min(with.size(), without.size()));
            for (size_t i = 0; i < d.size(); ++i)
                d[i] = static_cast<float>(static_cast<double>(with[i]) - without[i]);
            if (held >= 0)   // live: latency not removed
                d.erase(d.begin(), d.begin() + KickVoice::latencyFor(48000));
            return d;
        };
        auto peakOf = [](const std::vector<float>& x) {
            double m = 0.0;
            for (const float v : x)
                m = std::max(m, std::fabs(static_cast<double>(v)));
            return m;
        };

        for (const int wave : { kWaveSine, kWaveTriangle, kWaveSaw, kWaveSquare })
            for (const float level : { -6.0f, -20.0f })
            {
                defaults(p);
                p[kParamPunchLevel] = level;
                p[kParamPunchWave] = static_cast<float>(wave);
                p[kParamPunchStart] = 500.0f;   // the corners of the triangle within the band kept
                p[kParamPunchDecay] = 500.0f;   // the level is that of the envelope at the start
                // saw and square: into CLIP (the output high-pass makes their edges overshoot, +2 to +3 dB),
                // up to 1 dB over the level (the overshoot of a band-limited edge, ~9 %)
                const bool edges = wave == kWaveSaw || wave == kWaveSquare;
                if (edges)
                    p[kParamPunchRoute] = kIntoClipper;
                const double db = 20.0 * std::log10(peakOf(punchAlone(p, f1, -1)));
                check(edges ? db > level - 0.5 && db < level + 1.0 : std::fabs(db - level) < 0.5,
                      fmt("punch level %g dB, wave %g: %g dB", level, wave, db));
            }

        defaults(p);
        p[kParamPunchLevel] = -6.0f;
        const std::vector<float> a = punchAlone(p, f1, -1);
        const std::vector<float> b = punchAlone(p, midiToHz(41), -1);
        const std::vector<float> h = punchAlone(p, f1, 30000);
        double dn = 0.0, ds = 0.0;
        for (size_t i = 0; i < 4800; ++i)
        {
            dn = std::max(dn, std::fabs(static_cast<double>(a[i]) - b[i]));
            ds = std::max(ds, std::fabs(static_cast<double>(a[i]) - h[i]));
        }
        check(dn < 1e-5, fmt("punch independent of the note: %g", dn));
        check(ds < 1e-5, fmt("punch not held by a sustain: %g", ds));

        // Punch follows note: as set at F1 (bit), Start and End doubled an octave above; noise has no pitch
        float q[kParamCount];
        std::copy(p, p + kParamCount, q);
        p[kParamPunchTrack] = 1.0f;
        check(punchAlone(p, midiToHz(kPunchTrackNote), -1) == punchAlone(q, midiToHz(kPunchTrackNote), -1), "punch follows the note: as set at F1");
        const std::vector<float> up = punchAlone(p, midiToHz(kPunchTrackNote + 12), -1);
        q[kParamPunchStart] *= 2.0f;
        q[kParamPunchEnd] *= 2.0f;
        const std::vector<float> twice = punchAlone(q, midiToHz(kPunchTrackNote + 12), -1);
        double dt = 0.0;
        for (size_t i = 0; i < 4800; ++i)
            dt = std::max(dt, std::fabs(static_cast<double>(up[i]) - twice[i]));
        check(dt < 1e-5 && rms(up, 0, 4800) > 1e-3, fmt("punch follows the note: an octave above: %g", dt));
        p[kParamPunchWave] = q[kParamPunchWave] = kPunchNoise;
        check(punchAlone(p, midiToHz(41), -1) == punchAlone(q, midiToHz(41), -1), "punch follows the note: noise unchanged");

        // pitch: slow fall to measure the start, then the end
        defaults(p);
        p[kParamPunchLevel] = -6.0f;
        p[kParamPunchTime] = 100.0f;
        p[kParamPunchDecay] = 500.0f;
        const std::vector<float> slow = punchAlone(p, f1, -1);
        const double want0 = 150.0 * std::pow(2000.0 / 150.0, std::exp(-0.0015 / 0.1));
        const double got0 = zcFrequency(slow, 48000, 0.0005, 0.0025);
        check(std::fabs(got0 / want0 - 1.0) < 0.03, fmt("punch start: %g Hz, want %g", got0, want0));
        p[kParamPunchTime] = 3.0f;
        const double gotEnd = zcFrequency(punchAlone(p, f1, -1), 48000, 0.05, 0.15);
        check(std::fabs(gotEnd / 150.0 - 1.0) < 0.01, fmt("punch end: %g Hz, want 150", gotEnd));

        // decay: -60 dB at Punch decay, so -30 dB between windows 100 ms apart (decay 200 ms)
        p[kParamPunchDecay] = 200.0f;
        const std::vector<float> dec = punchAlone(p, f1, -1);
        const double fall = 20.0 * std::log10(rms(dec, 2400, 4800) / rms(dec, 7200, 9600));
        check(std::fabs(fall - 30.0) < 0.5, fmt("punch decay: %g dB in 100 ms, want 30", fall));

        // tone
        defaults(p);
        p[kParamPunchLevel] = -6.0f;
        p[kParamPunchStart] = 5000.0f;
        p[kParamPunchTime] = 100.0f;
        const double open = rms(punchAlone(p, f1, -1), 24, 144);
        p[kParamPunchTone] = 500.0f;
        const double shut = rms(punchAlone(p, f1, -1), 24, 144);
        check(20.0 * std::log10(shut / open) < -20.0, fmt("punch tone 500 Hz: %g dB", 20.0 * std::log10(shut / open)));

        // off: the other punch settings change nothing
        {
            defaults(p);
            std::vector<float> x, y;
            renderKick(p, f1, 48000, x, false);
            p[kParamPunchWave] = kWaveTriangle; p[kParamPunchRoute] = kIntoOutput;
            p[kParamPunchStart] = 900.0f; p[kParamPunchEnd] = 60.0f; p[kParamPunchTime] = 20.0f;
            p[kParamPunchDecay] = 100.0f; p[kParamPunchTone] = 1000.0f;
            renderKick(p, f1, 48000, y, false);
            check(x == y, "punch off: its settings change nothing");
        }

        // Pre, every preset: sound, rendered == live, head + live tail == live
        for (int pr = 0; pr < kThumpstenPresetCount; ++pr)
        {
            thumpstenApplyPreset(pr, p);
            p[kParamPunchLevel] = 0.0f;
            p[kParamPunchDecay] = 300.0f;   // still there where the live tail starts
            p[kParamSustain] = 1.0f;        // renderKick ignores it
            std::vector<float> r;
            renderKick(p, f1, 48000, r, false);
            bool finite = true;
            for (const float v : r)
                finite = finite && std::isfinite(v);
            check(finite && peakOf(r) <= 1.0, fmt("punch pre, preset %g: finite, peak %g", pr, peakOf(r)));
            check(sameKick(live(p, f1, 48000, 1000, 37, false), r), fmt("punch pre, preset %g: rendered == live", pr));
            RenderedKick rk;
            renderKickAndTail(p, f1, 48000, rk);
            check(rk.samples == r, fmt("punch pre, preset %g: renderKickAndTail == renderKick", pr));
            const std::vector<float> full = live(p, f1, 48000, 20000, 37, true);
            std::vector<float> hyb(rk.samples.begin(), rk.samples.begin() + rk.tailStart);
            KickVoice v = rk.tail;
            long done = rk.tailStart;
            std::vector<float> buf(37);
            while (v.active())
            {
                long n = 37;
                if (done < 20000 && done + n > 20000)
                    n = 20000 - done;
                if (done >= 20000)
                    v.release();
                v.process(buf.data(), n);
                hyb.insert(hyb.end(), buf.begin(), buf.begin() + n);
                done += n;
            }
            check(sameKick(hyb, full), fmt("punch pre, preset %g: head + live tail == live", pr));
        }
    }

    // 17. long attack: halfway (raised cosine) at half of it, full level at its end
    {
        clean(p);
        p[kParamAttack] = 200.0f;
        p[kParamHold] = 300.0f;
        p[kParamLength] = 600.0f;
        p[kParamPitchStart] = 100.0f;   // near the note: a steady sine to measure
        std::vector<float> x;
        renderKick(p, f1, 48000, x, true);
        const long per = std::lround(48000 / f1);
        const double half = rms(x, 4800 - per / 2, 4800 + per / 2), full = rms(x, 14400, 14400 + 3 * per);
        check(std::fabs(20.0 * std::log10(half / full) + 6.02) < 0.5,
              fmt("attack 200 ms: %g dB at 100 ms, want -6", 20.0 * std::log10(half / full)));
    }

    // 18. release after a sustain
    {
        const double fs = 48000;
        sustained(p);
        p[kParamPitchStart] = 100.0f;   // near the note: a steady sine to measure
        p[kParamDecay] = 200.0f;
        p[kParamLength] = 400.0f;
        const long held = std::lround(0.3 * fs);
        const int d = KickVoice::latencyFor(fs);
        const long ah = std::lround((p[kParamAttack] + p[kParamHold]) * 1e-3 * fs);
        const long rest = KickVoice::lengthSamples(p, fs) - ah;
        const std::vector<float> off = live(p, f1, fs, held, 64, true);
        float q[kParamCount];
        std::memcpy(q, p, sizeof(q));
        q[kParamRelease] = q[kParamDecay];
        check(sameKick(live(q, f1, fs, held, 64, true), off), "Release = Decay: the same kick");
        q[kParamRelease] = 800.0f;
        check(sameKick(live(q, f1, fs, std::lround(0.02 * fs), 64, true),
                       live(p, f1, fs, std::lround(0.02 * fs), 64, true)), "Release, note-off within Hold: the same kick");
        check(sameKick(live(q, f1, fs, held, 64, false), live(p, f1, fs, held, 64, false)),
              "Release without sustain: the same kick");
        std::vector<float> a, b;
        renderKick(q, f1, fs, a, false);
        renderKick(p, f1, fs, b, false);
        check(sameKick(a, b), "Release, rendered: the same kick");

        const auto lastNonZero = [](const std::vector<float>& x) {
            long last = -1;
            for (long i = 0; i < static_cast<long>(x.size()); ++i)
                if (x[i] != 0.0f)
                    last = i;
            return last;
        };
        const long per = std::lround(fs / f1);
        const double full = rms(off, d + held - 3 * per, d + held);
        // 4 x Decay: -30 dB half a Release (400 ms) later, the end 4 x further
        const std::vector<float> slow = live(q, f1, fs, held, 64, true);
        const long m = d + held + std::lround(0.4 * fs);
        const double db = 20.0 * std::log10(rms(slow, m - per, m + per) / full);
        check(std::fabs(db + 30.0) < 0.5, fmt("Release 800 ms: %g dB 400 ms after the note-off, want -30", db));
        check(std::labs(lastNonZero(slow) - (held + 4 * rest + d)) <= d + 2,
              fmt("Release 800 ms: last sample %g, want ~%g", lastNonZero(slow), held + 4 * rest + d));
        // Decay / 4: a quarter of the rest, the level down to the fade
        q[kParamRelease] = 50.0f;
        const std::vector<float> fast = live(q, f1, fs, held, 64, true);
        check(std::labs(lastNonZero(fast) - (held + rest / 4 + d)) <= d + 2,
              fmt("Release 50 ms: last sample %g, want ~%g", lastNonZero(fast), held + rest / 4 + d));
        double jump = 0.0, step = 0.0;
        for (long i = d + held - per; i < d + held + per; ++i)
            jump = std::max(jump, std::fabs(static_cast<double>(fast[i + 1]) - fast[i]));
        for (long i = d + held - 3 * per; i < d + held - per; ++i)
            step = std::max(step, std::fabs(static_cast<double>(fast[i + 1]) - fast[i]));
        check(jump <= 1.5 * step, fmt("Release 50 ms: no step at the note-off (%g, held %g)", jump, step));
        const long e = lastNonZero(fast) - d - 1;
        check(std::fabs(fast[e]) < 1e-3, fmt("Release 50 ms: end of the fade %g", fast[e]));
    }

    // 19. volume envelope of the output
    {
        // the envelope itself
        UserEnvelope e;
        check(e.flat() && e.at(0.3) == 1.0, "default envelope: flat at 1");
        check(e.insert(0.25f, 0.5f) == 1 && e.insert(0.6f, 0.0f) == 2 && e.count == 4, "points inserted in order");
        check(e.insert(0.2504f, 1.0f) < 0 && e.insert(1.0f, 1.0f) < 0, "point too close or at an end refused");
        check(std::fabs(e.at(0.25) - 0.5) < 1e-6 && std::fabs(e.at(0.125) - 0.75) < 1e-6 && std::fabs(e.at(0.8) - 0.5) < 1e-6,
              "linear between the points");
        e.t[0] = 0.8f;    // 1 -> 0.5, falling: bows up
        e.t[1] = 0.8f;    // 0.5 -> 0
        e.g[3] = 1.0f;
        e.t[2] = 0.8f;    // 0 -> 1, rising: bows up too
        check(e.at(0.125) > 0.75 && e.at(0.425) > 0.25 && e.at(0.8) > 0.5, "positive tension bows up either way");
        e.t[2] = -0.8f;
        check(e.at(0.8) < 0.5, "negative tension bows down");
        UserEnvelope back;
        check(back.fromString(e.toString().c_str()) && back == e, "text read back to the bit: " + e.toString());
        check(!back.fromString("0:1:0 0.5:x:0 1:1:0") && back.flat(), "invalid text: flat");
        check(back.fromString("") && back.flat(), "empty text: flat");
        check(back.fromString("0.3:0.5:2 0.6:-1:0 0.4:7:0 0.9:1:0") && back.count == 3 && back.u[0] == 0.0f
              && back.u[1] == 0.6f && back.g[1] == 0.0f && back.u[2] == 1.0f && back.t[0] == 1.0f,
              "sanitized: ends at 0 and 1, increasing, ranges: " + back.toString());
        UserEnvelope d = e;
        d.erase(1);
        check(d.count == 3 && d.u[1] == 0.6f, "inner point removed");
        d.erase(0);
        check(d.count == 3, "end not removed");

        // flat: kicks identical to the bit; given or not
        for (int pr = 0; pr < kThumpstenPresetCount; ++pr)
        {
            thumpstenApplyPreset(pr, p);
            std::vector<float> a, b;
            const KickEnvelopes flat;
            renderKick(p, f1, 48000, a, false);
            renderKick(p, f1, 48000, b, false, 0, &flat);
            check(a == b, fmt("flat envelope: identical, preset %g", pr));
        }

        // zero: silence
        {
            defaults(p);
            UserEnvelope z;
            z.g[0] = z.g[1] = 0.0f;
            std::vector<float> a;
            const KickEnvelopes zs = outputOnly(z);
            renderKick(p, f1, 48000, a, false, 0, &zs);
            double m = 0.0;
            for (const float v : a)
                m = std::max(m, static_cast<double>(std::fabs(v)));
            check(m == 0.0, fmt("envelope at 0: silence (%g)", m));
        }

        // linear in the signal without the clipper: the kick times the envelope at te / Length
        {
            clean(p);
            p[kParamShape3] = kShapeOff;
            p[kParamDecay] = 3000.0f;
            p[kParamLength] = 400.0f;
            UserEnvelope ramp;
            ramp.g[1] = 0.0f;   // 1 -> 0 across the kick
            const double fs = 48000;
            std::vector<float> a, b;
            renderKick(p, f1, fs, a, true);
            const KickEnvelopes rs = outputOnly(ramp);
            renderKick(p, f1, fs, b, true, 0, &rs);
            const double len = KickVoice::lengthSamples(p, fs);
            for (const double u : { 0.25, 0.5, 0.75 })
            {
                const long c = std::lround(u * len), w = 1200;
                const double ratio = rms(b, c - w, c + w) / rms(a, c - w, c + w);
                check(std::fabs(ratio - (1.0 - u)) < 0.01, fmt("ramp: gain %g at %g of the length", ratio, u));
            }
            // curved segments over 3 s (the exponential followed by products): the exact curve
            p[kParamLength] = 3000.0f;
            UserEnvelope curved;
            curved.insert(0.5f, 0.2f);
            curved.g[2] = 0.9f;
            curved.t[0] = 0.9f;
            curved.t[1] = -0.7f;
            renderKick(p, f1, fs, a, true);
            const KickEnvelopes cs = outputOnly(curved);
            renderKick(p, f1, fs, b, true, 0, &cs);
            const double len3 = KickVoice::lengthSamples(p, fs);
            for (const double u : { 0.1, 0.3, 0.45, 0.6, 0.8, 0.95 })
            {
                const long c = std::lround(u * len3), w = 240;
                const double ratio = rms(b, c - w, c + w) / rms(a, c - w, c + w);
                check(std::fabs(ratio / curved.at(u) - 1.0) < 0.01,
                      fmt("curved: gain %g, curve %g at %g of the length", ratio, curved.at(u), u));
            }
        }

        // Live: head + tail == rendered, and == the live voice; sustain: the envelope is held
        KickEnvelopes env;
        env.e[kEnvOutput].insert(0.3f, 0.4f);
        env.e[kEnvOutput].g[2] = 0.1f;
        env.e[kEnvOutput].t[0] = 0.6f;
        UserEnvelope& wet = attach(env, 0, kTargetWet);
        wet.g[0] = 0.0f;   // stage 1: dry, then wet from 40 %
        wet.insert(0.4f, 1.0f);
        attach(env, 1, kTargetWet + 1).insert(0.5f, 0.2f);
        env.e[env.curveOf(kTargetWet + 1)].t[0] = -0.5f;
        for (int pr = 0; pr < kThumpstenPresetCount; ++pr)
            for (const bool sustain : { false, true })
            {
                thumpstenApplyPreset(pr, p);
                p[kParamSustain] = sustain ? 1.0f : 0.0f;
                RenderedKick rk;
                renderKickAndTail(p, f1, 48000, rk, 0, &env);
                std::vector<float> r;
                renderKick(p, f1, 48000, r, false, 0, &env);
                check(rk.samples == r, fmt("envelope: renderKickAndTail == renderKick, preset %g, sustain %g", pr, sustain));
                float q[kParamCount];
                std::memcpy(q, p, sizeof(q));
                q[kParamMode] = kModeLive;
                const long held = 30000;
                KickVoice v;
                v.setEnvelopes(env);
                v.start(q, f1, 48000);
                std::vector<float> full, buf(37);
                long done = 0;
                while (v.active())
                {
                    long n = 37;
                    if (done < held && done + n > held)
                        n = held - done;
                    if (done >= held)
                        v.release();
                    v.process(buf.data(), n);
                    full.insert(full.end(), buf.begin(), buf.begin() + n);
                    done += n;
                }
                std::vector<float> hyb(rk.samples.begin(), rk.samples.begin() + rk.tailStart);
                KickVoice t = rk.tail;
                done = rk.tailStart;
                while (t.active())
                {
                    long n = 37;
                    if (done < held && done + n > held)
                        n = held - done;
                    if (done >= held)
                        t.release();
                    t.process(buf.data(), n);
                    hyb.insert(hyb.end(), buf.begin(), buf.begin() + n);
                    done += n;
                }
                check(sameKick(hyb, full), fmt("envelope: head + live tail == live, preset %g, sustain %g", pr, sustain));
                // Raw: with these envelopes (stages half wet), its held tail wavers by itself (fold,
                // resonant sweep, about 0.6 dB): no steady level to compare
                if (sustain && std::strcmp(kThumpstenPresets[pr].name, "Raw") != 0)
                {
                    const int d = KickVoice::latencyFor(48000);
                    const long ah = std::lround((p[kParamAttack] + p[kParamHold]) * 1e-3 * 48000);
                    const double r1 = rms(full, d + ah + 4800, d + ah + 9600), r2 = rms(full, d + held - 4800, d + held);
                    check(std::fabs(20.0 * std::log10(r2 / r1)) < 0.5,
                          fmt("envelope held with the sustain: %g then %g, preset %g", r1, r2, pr));
                }
            }

        // after the note-off of a held tail with Release: the rest of the envelope, stretched;
        // continuous at the note-off
        {
            sustained(p);
            p[kParamRelease] = 600.0f;
            UserEnvelope fall;
            fall.g[1] = 0.0f;
            float q[kParamCount];
            std::memcpy(q, p, sizeof(q));
            q[kParamMode] = kModeLive;
            KickVoice v;
            v.setEnvelopes(outputOnly(fall));
            v.start(q, f1, 48000);
            const long held = 24000;
            std::vector<float> out, buf(64);
            long done = 0;
            while (v.active() && done < 48000 * 20)
            {
                long n = 64;
                if (done < held && done + n > held)
                    n = held - done;
                if (done >= held)
                    v.release();
                v.process(buf.data(), n);
                out.insert(out.end(), buf.begin(), buf.begin() + n);
                done += n;
            }
            const int d = KickVoice::latencyFor(48000);
            const double before = rms(out, d + held - 2400, d + held), after = rms(out, d + held, d + held + 2400);
            check(!v.active() && before > 0.0 && after / before > 0.5 && after / before < 1.2,
                  fmt("envelope after the release: %g then %g, ended %g", before, after, !v.active()));
        }
    }

    // 20. dry/wet of the stages
    {
        KickEnvelopes k;
        check(k.flat() && k.toString().empty(), "envelopes: flat, empty text");
        attach(k, 4, kTargetWet + 1).insert(0.5f, 0.25f);
        attach(k, 1, kParamPeakFreq2).g[0] = 0.3f;
        k.e[kEnvCurve1 + 2].g[0] = 0.4f;   // not attached: kept
        k.e[kEnvOutput].g[1] = 0.5f;
        KickEnvelopes back;
        check(back.fromString(k.toString().c_str()) && back == k, "envelopes read back: " + k.toString());
        check(back.fromString("other=0:1:0 1:0:0|stage3=0:0.5:0 1:0.5:0") && back.e[kEnvCurve1].g[0] == 0.5f
              && back.curveOf(kTargetWet + 2) == kEnvCurve1 && back.e[kEnvOutput].flat(),
              "unknown key ignored; the former dry/wet of a stage: a free curve attached to it");
        check(back.fromString("curve1=wet1@0:0:0 1:1:0|curve2=wet1:0.1:0.2,nothing:1:2,drive2:9:3@0:0:0 1:0:0|stage2=0:0:0 1:1:0")
              && back.curveOf(kTargetWet) == 1 && back.link[thumpstenTargetSlot(kTargetWet)].high == 1.0f
              && back.curveOf(kParamDrive2) == 2 && back.link[thumpstenTargetSlot(kParamDrive2)].low == 9.0f
              && back.link[thumpstenTargetSlot(kParamDrive2)].high == 3.0f && back.curveOf(kTargetWet + 1) == 3,
              "one curve per target, unknown target ignored, two targets for a curve, no values: whole range");
        KickEnvelopes twice;
        check(twice.fromString(back.toString().c_str()) && twice == back, "links read back: " + back.toString());
        check(back.fromString("curve1=drive1:-5:900@0:0:0 1:1:0") && back.link[1].low == 0.0f && back.link[1].high == 48.0f,
              "bottom and top within the range of the target");
        check(!back.fromString("curve1=wet1 0:0:0 1:1:0") && back.flat(), "invalid curve: all flat");
        check(!back.fromString("stage1=0:x:0 1:1:0") && back.flat(), "invalid envelope: all flat");

        // wet at 0 all along: the stage is not heard (== its shape OFF, to the bit)
        for (int s = 0; s < 3; ++s)
        {
            thumpstenApplyPreset(1, p);   // Euphoric: stages 1 and 2 on
            p[kParamShape3] = kShapeHard;
            KickEnvelopes dry;
            UserEnvelope& w = attach(dry, s, kTargetWet + s);
            w.g[0] = w.g[1] = 0.0f;
            std::vector<float> a, b;
            renderKick(p, f1, 48000, a, false, 0, &dry);
            static const int shapes[3] = { kParamShape1, kParamShape2, kParamShape3 };
            p[shapes[s]] = kShapeOff;
            renderKick(p, f1, 48000, b, false);
            check(a == b, fmt("wet 0 on stage %g == stage off", s + 1));
        }

        // wet 0.5 all along on stage 3 (HARD, 12 dB), the rest linear (clean, clipper off): the
        // kick is the mean of the kick with the stage and of the kick without it, within the rounding
        {
            clean(p);
            p[kParamShape3] = kShapeHard;
            p[kParamDrive3] = 12.0f;
            KickEnvelopes half;
            UserEnvelope& w = attach(half, 0, kTargetWet + 2);
            w.g[0] = w.g[1] = 0.5f;
            std::vector<float> a, b, m;
            renderKick(p, f1, 48000, m, false, 0, &half);
            renderKick(p, f1, 48000, a, false);
            p[kParamShape3] = kShapeOff;
            renderKick(p, f1, 48000, b, false);
            double err = 0.0;
            for (size_t i = 0; i < m.size(); ++i)
                err = std::max(err, std::fabs(m[i] - 0.5 * (static_cast<double>(a[i]) + b[i])));
            check(err < 1e-5, fmt("wet 0.5: the mean of the stage and of its input (%g)", err));
        }
    }

    // 21. punch from a WAV file
    {
        // WAV in memory: format 1 (PCM) or 3 (float)
        auto wav = [](const std::vector<double>& x, const unsigned rate, const unsigned bits, const unsigned format,
                      const unsigned channels) {
            std::vector<uint8_t> d;
            auto put = [&d](const uint64_t v, const int n) {
                for (int i = 0; i < n; ++i)
                    d.push_back(static_cast<uint8_t>(v >> (8 * i)));
            };
            auto tag = [&d](const char* const t) { d.insert(d.end(), t, t + 4); };
            const unsigned width = bits / 8;
            tag("RIFF"); put(0, 4); tag("WAVE");
            tag("LIST"); put(3, 4); put(0, 4);   // a chunk to skip, odd size
            tag("fmt "); put(16, 4); put(format, 2); put(channels, 2); put(rate, 4);
            put(static_cast<uint64_t>(rate) * channels * width, 4); put(channels * width, 2); put(bits, 2);
            tag("data"); put(x.size() * channels * width, 4);
            for (const double v : x)
                for (unsigned c = 0; c < channels; ++c)
                {
                    if (format == 3 && bits == 32)
                    {
                        const float f = static_cast<float>(v);
                        uint32_t u;
                        std::memcpy(&u, &f, 4);
                        put(u, 4);
                    }
                    else if (format == 3)
                    {
                        uint64_t u;
                        std::memcpy(&u, &v, 8);
                        put(u, 8);
                    }
                    else if (bits == 8)
                        put(static_cast<uint64_t>(std::lround(v * 127.0) + 128), 1);
                    else
                        put(static_cast<uint64_t>(std::llround(v * (std::pow(2.0, bits - 1.0) - 1.0))), static_cast<int>(width));
                }
            return d;
        };
        auto load = [&](const std::vector<uint8_t>& d, std::string& error) {
            return PunchSample::decode(PunchSample::encodeWav(d.data(), d.size(), "/some folder/tok 1.wav", error).c_str());
        };
        // 10 ms of silence, then 100 ms of a cosine (it starts at its peak), amplitude 0.25
        auto tone = [](const double rate, const double hz, const double seconds) {
            std::vector<double> x(static_cast<size_t>(0.01 * rate), 0.0);
            for (long i = 0; i < std::lround(seconds * rate); ++i)
                x.push_back(0.25 * std::cos(2.0 * M_PI * hz * i / rate));
            return x;
        };
        std::string error;
        const PunchSamplePtr s = load(wav(tone(44100, 1000, 0.1), 44100, 16, 1, 2), error);
        check(s && s->name == "tok 1.wav" && std::fabs(s->seconds() - 0.1) < 1e-3 && std::fabs(s->wave[0] - 1.0f) < 1e-3f,
              "punch sample: name, silence dropped, peak 1 " + error);
        if (s == nullptr)
        {
            std::printf("%d checks, %d failures\n", gChecks, gFailures);
            return 1;
        }
        check(PunchSample::decode(s->text.c_str())->wave == s->wave, "punch sample: text read back");
        for (const unsigned f : { 108u, 124u, 132u, 332u, 364u })   // format, bits
        {
            const PunchSamplePtr o = load(wav(tone(44100, 1000, 0.1), 44100, f % 100, f / 100, 1), error);
            double gap = o && o->wave.size() == s->wave.size() ? 0.0 : 1.0;
            for (size_t i = 0; gap < 1.0 && i < s->wave.size(); ++i)
                gap = std::max(gap, std::fabs(static_cast<double>(o->wave[i]) - s->wave[i]));
            check(gap < (f == 108 ? 0.03 : 2e-4), fmt("punch sample, format %g: gap %g", f, gap));
        }
        const PunchSamplePtr longOne = load(wav(tone(96000, 1000, 2.0), 96000, 24, 1, 1), error);
        check(longOne && longOne->rate == 48000 && std::fabs(longOne->seconds() - 0.3) < 1e-9
              && longOne->text.size() < 40000 && std::fabs(longOne->wave.back()) < 1e-3f,
              "punch sample: 96 kHz, 2 s: 48 kHz, 0.3 s, faded out");
        // above the band kept of a 96 kHz file: removed, not folded back
        {
            std::vector<double> x = tone(96000, 1000, 0.1), y = tone(96000, 35000, 0.1);
            for (size_t i = 0; i < x.size(); ++i)
                x[i] += y[i];
            const PunchSamplePtr o = load(wav(x, 96000, 32, 3, 1), error);
            double num = 0.0, den = 0.0, left = 0.0;   // against the 1 kHz cosine, away from the ends
            for (size_t i = 480; o && i < 4320; ++i)
            {
                const double c = std::cos(2.0 * M_PI * 1000.0 * i / 48000.0);
                num += c * o->wave[i];
                den += c * c;
            }
            for (size_t i = 480; o && i < 4320; ++i)
                left = std::max(left, std::fabs(o->wave[i] - num / den * std::cos(2.0 * M_PI * 1000.0 * i / 48000.0)));
            check(o && left < 1e-3, fmt("punch sample: 35 kHz removed, %g left", left));
        }
        const std::vector<uint8_t> good = wav(tone(44100, 1000, 0.1), 44100, 16, 1, 1);
        check(!load({}, error) && !error.empty() && !load({ 'R', 'I', 'F', 'F' }, error)
              && !load(std::vector<uint8_t>(good.begin(), good.begin() + 40), error)
              && !load(wav(std::vector<double>(1000, 0.0), 44100, 16, 1, 1), error) && error == "silent file"
              && !load(wav(tone(44100, 1000, 0.1), 44100, 12, 1, 1), error), "punch sample: invalid files refused");
        for (size_t n = 0; n < good.size(); n += 7)   // cut anywhere: no crash
            load(std::vector<uint8_t>(good.begin(), good.begin() + static_cast<long>(n)), error);
        check(!PunchSample::decode("") && !PunchSample::decode("PWAV1 48000 ") && !PunchSample::decode("PWAV1 0 AAAA")
              && !PunchSample::decode("PWAV1 48000 AA*A") && !PunchSample::decode(nullptr), "punch sample: invalid text");

        // played after stage 3, clipper off, no decay: the cosine itself at Punch level, at any rate
        defaults(p);
        p[kParamClipper] = 0.0f;
        p[kParamOutLowCut] = 10.0f;
        p[kParamPunchLevel] = -6.0f;
        p[kParamPunchSource] = kPunchSample;
        p[kParamPunchRoute] = kIntoOutput;
        p[kParamPunchDecay] = 500.0f;
        for (const double fs : { 44100.0, 48000.0, 96000.0 })
        {
            std::vector<float> with, without;
            renderKick(p, f1, fs, with, true, 0, nullptr, s.get());
            renderKick(p, f1, fs, without, true);   // no sample: no punch
            double worst = 0.0;
            for (long i = std::lround(0.02 * fs); i < std::lround(0.09 * fs); ++i)
            {
                const double y = static_cast<double>(with[i]) - without[i];
                // the 10 Hz low cut turns 1 kHz by 0.8 degree: 1.5 % of the amplitude
                worst = std::max(worst, std::fabs(y - dbToGain(-6.0) * std::cos(2.0 * M_PI * 1000.0 * i / fs)));
            }
            check(worst < 0.012, fmt("punch sample played at %g Hz: largest gap %g", fs, worst));
            float q[kParamCount];
            std::memcpy(q, p, sizeof(q));
            q[kParamPunchLevel] = kThumpstenParams[kParamPunchLevel].min;
            std::vector<float> off;
            renderKick(q, f1, fs, off, true);
            check(off == without, "wave Sample without a sample: no punch (bit)");
        }
        // Punch route.  Stages off: the same kick into any stage or after them; into stage s alone = into
        // the stage before it when that one is off, but not when it distorts; volume envelope at 0:
        // silent except into the clipper, where the cosine comes out at Punch level x Output
        {
            float q[kParamCount];
            std::vector<float> ref, out;
            auto run = [&](const int route, std::vector<float>& o, const KickEnvelopes* const env = nullptr) {
                q[kParamPunchRoute] = static_cast<float>(route);
                renderKick(q, f1, 48000, o, true, 0, env, s.get());
            };
            std::memcpy(q, p, sizeof(q));
            q[kParamShape1] = q[kParamShape2] = q[kParamShape3] = kShapeOff;
            q[kParamSweepGain] = 0.0f;
            run(kIntoStage1, ref);
            for (const int route : { kIntoStage2, kIntoStage3 })
            {
                run(route, out);
                check(out == ref, fmt("punch route %g, stages off: as into stage 1 (bit)", route));
            }
            const int shape[3] = { kParamShape1, kParamShape2, kParamShape3 };
            const int into[4] = { kIntoStage1, kIntoStage2, kIntoStage3, kIntoOutput };
            for (int st = 0; st < 3; ++st)
            {
                std::memcpy(q, p, sizeof(q));
                q[kParamSweepGain] = 0.0f;
                for (int k = 0; k < 3; ++k)
                    q[shape[k]] = k == st ? kShapeHard : kShapeOff;
                q[kParamDrive1] = q[kParamDrive2] = q[kParamDrive3] = 12.0f;
                run(into[0], ref);
                for (int k = 1; k < 4; ++k)
                {
                    run(into[k], out);
                    check((out == ref) == (k <= st), fmt("stage %g alone, punch into %g: distorted only if before it", st + 1, k + 1));
                }
            }
            std::memcpy(q, p, sizeof(q));
            q[kParamOutput] = -6.0f;
            UserEnvelope zero;
            zero.g[0] = zero.g[1] = 0.0f;
            const KickEnvelopes env = outputOnly(zero);
            run(kIntoOutput, out, &env);
            double peak = 0.0, worst = 0.0;
            for (const float y : out)
                peak = std::max(peak, std::fabs(static_cast<double>(y)));
            run(kIntoClipper, out, &env);
            const double late = Decimator::latency(8) - KickVoice::latencyFor(48000.0);   // fraction of a sample left
            for (long i = 960; i < 4300; ++i)
                worst = std::max(worst, std::fabs(out[i] - dbToGain(-12.0) * std::cos(2.0 * M_PI * (i - late) / 48.0)));
            check(peak == 0.0 && worst < 0.001, fmt("volume envelope at 0: punch into OUT %g, into CLIP: gap %g", peak, worst));
        }
        // Punch shift: the same cosine 5 ms later, or cut by 5.25 ms (a quarter of a period: a sine), and
        // nothing before
        for (const float shift : { 5.0f, -5.25f })
        {
            p[kParamPunchShift] = shift;
            std::vector<float> with, without;
            renderKick(p, f1, 48000, with, true, 0, nullptr, s.get());
            renderKick(p, f1, 48000, without, true);
            double worst = 0.0, before = 0.0;
            for (long i = 1200; i < 4200; ++i)
                worst = std::max(worst, std::fabs(static_cast<double>(with[i]) - without[i]
                                                  - dbToGain(-6.0) * std::cos(2.0 * M_PI * (i / 48.0 - shift))));
            for (long i = 0; i < std::lround(48.0 * shift) - 30; ++i)
                before = std::max(before, std::fabs(static_cast<double>(with[i]) - without[i]));
            check(worst < 0.012 && before < 1e-3, fmt("punch sample, shift %g ms: gap %g, before it %g", shift, worst, before));
        }
        p[kParamPunchShift] = 0.0f;
        // Punch decay: -30 dB half of it later
        {
            p[kParamPunchDecay] = 100.0f;
            std::vector<float> with, without;
            renderKick(p, f1, 48000, with, true, 0, nullptr, s.get());
            renderKick(p, f1, 48000, without, true);
            double num = 0.0;   // 1 ms at 50 ms
            for (long i = 2376; i < 2424; ++i)
                num += std::pow(static_cast<double>(with[i]) - without[i], 2.0);
            const double db = 20.0 * std::log10(std::sqrt(num / 24.0)) + 36.0;
            check(std::fabs(db) < 0.5, fmt("punch sample, decay: %g dB off -36 at half", db));
        }
        // rendered == live from the start == head + live tail, to the bit
        for (int pr = 0; pr < kThumpstenPresetCount; ++pr)
            for (const float route : { 0.0f, 1.0f, 2.0f, 3.0f, 4.0f })
            {
                thumpstenApplyPreset(pr, p);
                p[kParamPunchLevel] = 0.0f;
                p[kParamPunchSource] = kPunchSample;
                p[kParamPunchRoute] = route;
                p[kParamPunchDecay] = 400.0f;
                p[kParamPunchShift] = route > 0.5f ? 30.0f : -12.0f;
                std::vector<float> a;
                renderKick(p, f1, 48000, a, false, 0, nullptr, longOne.get());
                RenderedKick k;
                renderKickAndTail(p, f1, 48000, k, 0, nullptr, longOne.get());
                std::vector<float> b(k.samples.begin(), k.samples.begin() + k.tailStart);
                b.resize(k.samples.size());
                KickVoice v = k.tail;
                v.release();
                v.process(b.data() + k.tailStart, static_cast<long>(b.size()) - k.tailStart);
                float peak = 0.0f;
                for (const float y : a)
                    peak = std::max(peak, std::fabs(y));
                check(a == k.samples && a == b && peak <= 1.0f, fmt("punch sample: rendered == live, preset %g, route %g", pr, route));
            }
    }

    // 22. elements muted
    {
        Listening l;
        check(l.mask() == 0 && !l.any() && l.toString().empty(), "listening: the whole kick");
        l.toggle(kElementPunch, Listening::kSolo);
        check(l.mask() == ((1u << kElementBody) | (1u << kElementClick) | (1u << kElementSub)), "solo: the others silent");
        l.toggle(kElementClick, Listening::kSolo);
        l.toggle(kElementStage2, Listening::kMuted);
        check(l.mask() == ((1u << kElementBody) | (1u << kElementSub) | (1u << kElementStage2)), "two solos and a bypass");
        Listening back;
        back.fromString(l.toString());
        check(back.mask() == l.mask() && back.any(), "listening read back");
        back.fromString("0930020");
        check(back.mask() == 0, "listening: invalid states ignored");
        l.toggle(kElementPunch, Listening::kSolo);
        l.toggle(kElementClick, Listening::kMuted);
        check(l.mask() == ((1u << kElementClick) | (1u << kElementStage2)), "solo off, mute");

        struct Same { int element, param; float value; };
        const Same same[6] = { { kElementPunch, kParamPunchLevel, -60.0f }, { kElementClick, kParamClickLevel, -60.0f },
                               { kElementStage1, kParamShape1, kShapeOff }, { kElementSweep, kParamSweepGain, 0.0f },
                               { kElementStage2, kParamShape2, kShapeOff }, { kElementStage3, kParamShape3, kShapeOff } };
        for (const Same& m : same)
        {
            thumpstenApplyPreset(2, p);   // Raw: every stage and the sweep on
            p[kParamPunchLevel] = -6.0f;
            std::vector<float> whole, muted, off;
            RenderedKick k;
            renderKick(p, f1, 48000, whole, false);
            renderKick(p, f1, 48000, muted, false, 0, nullptr, nullptr, 1u << m.element);
            renderKickAndTail(p, f1, 48000, k, 0, nullptr, nullptr, 1u << m.element);
            p[m.param] = m.value;
            renderKick(p, f1, 48000, off, false);
            check(muted == off && muted != whole && k.samples == off, fmt("element %g muted == its own setting off", m.element));
        }
        // the body muted: what is left is the punch and the click; all muted: silence
        for (int pr = 0; pr < kThumpstenPresetCount; ++pr)
        {
            thumpstenApplyPreset(pr, p);
            p[kParamPunchLevel] = -6.0f;
            p[kParamSubDry] = kThumpstenParams[kParamSubDry].min;   // Snare: the dry sub, another source
            std::vector<float> a, b;
            renderKick(p, f1, 48000, a, false, 0, nullptr, nullptr, 7u);
            renderKick(p, f1, 48000, b, false, 0, nullptr, nullptr, 1u);
            double pa = 0.0, pb = 0.0;
            for (size_t i = 0; i < a.size(); ++i)
            {
                pa = std::max(pa, std::fabs(static_cast<double>(a[i])));
                pb = std::max(pb, std::fabs(static_cast<double>(b[i])));
            }
            check(pa < 1e-6 && pb > 0.05, fmt("sources muted: peak %g, body muted: %g, preset %g", pa, pb, pr));
        }
    }

    // 23. hard clipper
    {
        std::vector<float> off, hard, soft;
        clean(p);
        p[kParamOutput] = -6.0f;
        renderKick(p, f1, 48000, off, false);
        p[kParamClipper] = kClipperHard;
        renderKick(p, f1, 48000, hard, false);
        check(off == hard, "hard clipper: nothing below 0 dBFS");
        p[kParamOutput] = 12.0f;
        renderKick(p, f1, 48000, hard, false);
        p[kParamClipper] = kClipperSoft;
        renderKick(p, f1, 48000, soft, false);
        double peak = 0.0;
        for (const float y : hard)
            peak = std::max(peak, std::fabs(static_cast<double>(y)));
        const double rh = rms(hard, 4800, 9600), rs = rms(soft, 4800, 9600);
        check(peak <= 1.0 && peak > 0.999 && rh > rs, fmt("hard clipper: peak %g, rms %g, soft %g", peak, rh, rs));

        // aliasing, as in 5
        const double note = 48000.0 * kCycles / kN;
        clean(p);
        p[kParamOutput] = 12.0f;
        p[kParamHold] = 1000.0f;
        p[kParamLength] = 3000.0f;
        p[kParamDecay] = 3000.0f;
        for (const int c : { kClipperSoft, kClipperHard })
        {
            p[kParamClipper] = static_cast<float>(c);
            p[kParamMode] = kModeLive;
            p[kParamSustain] = 1.0f;
            const double db = inharmonicDb(live(p, note, 48000, 200000, 64, true), 60000);
            std::printf("clipper %d, inharmonic energy %.1f dB\n", c, db);
            check(db < -80.0, fmt("clipper %g, aliasing %g dB", c, db));
        }
    }

    // 10. FPU mode restored
#ifdef THUMPSTEN_HAS_SSE
    {
        const unsigned before = _mm_getcsr();
        defaults(p);
        std::vector<float> x;
        renderKick(p, f1, 48000, x, true);
        check(_mm_getcsr() == before, "FPU mode restored");
    }
#endif

    // 24. sub
    {
        defaults(p);
        p[kParamClipper] = 0.0f;
        p[kParamHold] = 500.0f; p[kParamLength] = 600.0f; p[kParamClickLevel] = kThumpstenParams[kParamClickLevel].min;
        auto tone = [&](const std::vector<float>& x, const double hz) {   // dB, 200-500 ms, Hann
            std::complex<double> s = 0.0;
            for (long i = 9600; i < 24000; ++i)
                s += static_cast<double>(x[i]) * (0.5 - 0.5 * std::cos(2.0 * M_PI * (i - 9600) / 14400.0))
                   * std::polar(1.0, -2.0 * M_PI * hz * i / 48000.0);
            return 20.0 * std::log10(std::abs(s) / 3600.0 + 1e-12);
        };
        std::vector<float> off, on, muted;
        // stages off: the wet, the dry alone give the body, both 6 dB more, at every note
        const float none = kThumpstenParams[kParamSubDry].min;
        p[kParamShape1] = p[kParamShape2] = p[kParamShape3] = kShapeOff;
        p[kParamOutLowCut] = 10.0f;
        for (const double note : { 24.0, 29.0, 36.0, 43.0, 48.0 })
        {
            p[kParamSubDry] = none; p[kParamSubWet] = 0.0f;
            renderKick(p, midiToHz(note), 48000, off, true);
            p[kParamSubDry] = 0.0f; p[kParamSubWet] = none;
            renderKick(p, midiToHz(note), 48000, on, true);
            const double dry = tone(on, midiToHz(note)) - tone(off, midiToHz(note));
            check(std::fabs(dry) < 0.1, fmt("sub, stages off, note %g, dry: %g dB off", note, dry));
        }
        p[kParamSubWet] = 0.0f;
        renderKick(p, f1, 48000, on, true);
        p[kParamSubDry] = none;
        renderKick(p, f1, 48000, off, true);
        const double both = tone(on, f1) - tone(off, f1);
        check(std::fabs(both - 6.02) < 0.2, fmt("sub, stages off, dry + wet: %g dB", both));
        // distorted: the dry alone, below the split, is the clean sine (muted: > 20 dB down), at its gain,
        // whatever the preset; the split itself changes nothing to the low end
        for (int pr = 0; pr < kThumpstenPresetCount; ++pr)
        {
            thumpstenApplyPreset(pr, p);
            p[kParamClipper] = 0.0f;
            p[kParamHold] = 500.0f; p[kParamLength] = 600.0f; p[kParamOutput] = 0.0f;
            // the sub of the defaults and an output low cut under the note (Snare, Hihat: wet off, Hihat:
            // 200 Hz); the note tuned (Kick +2, Snare +24 semitones)
            p[kParamSubWet] = 0.0f; p[kParamSubDry] = none;
            p[kParamOutLowCut] = std::min(p[kParamOutLowCut], 25.0f);
            const double fn = f1 * std::pow(2.0, p[kParamTune] / 12.0);
            renderKick(p, f1, 48000, off, true);
            p[kParamSubWet] = -0.1f;
            renderKick(p, f1, 48000, on, true);
            const double jump = tone(on, fn) - tone(off, fn);
            check(std::fabs(jump) < 0.5, fmt("sub, preset %g, wet -0.1 dB: %g dB off", pr, jump));
            p[kParamSubWet] = none; p[kParamSubDry] = 6.0f;
            renderKick(p, f1, 48000, on, true);
            const double gain = tone(on, fn);
            p[kParamSubDry] = 0.0f;
            renderKick(p, f1, 48000, on, true);
            renderKick(p, f1, 48000, muted, true, 0, nullptr, nullptr, 1u << kElementSub);
            const double level = tone(on, fn), rest = tone(muted, fn);
            check(std::fabs(gain - level - 6.0) < 1.0, fmt("sub, preset %g, dry 6 dB: %g dB", pr, gain - level));
            check(std::fabs(level) < 1.5 && rest < -20.0, fmt("sub, preset %g: %g dB, the rest %g dB", pr, level, rest));
            // head + live tail == rendered, to the bit
            std::vector<float> a;
            renderKick(p, f1, 48000, a, false);
            RenderedKick k;
            renderKickAndTail(p, f1, 48000, k);
            std::vector<float> b(k.samples.begin(), k.samples.begin() + k.tailStart);
            b.resize(k.samples.size());
            KickVoice v = k.tail;
            v.release();
            v.process(b.data() + k.tailStart, static_cast<long>(b.size()) - k.tailStart);
            check(a == b, fmt("sub, preset %g: rendered == head + tail (bit)", pr));
        }
    }

    // 25. click route: the click alone, as it is into OUT and CLIP (clipper off), except that a volume
    // envelope at 0 silences it into OUT only; into a stage that distorts, changed
    {
        thumpstenApplyPreset(1, p);
        p[kParamClipper] = 0.0f;
        p[kParamClickLevel] = -6.0f;
        const unsigned alone = (1u << kElementBody) | (1u << kElementPunch);
        UserEnvelope zero;
        zero.g[0] = zero.g[1] = 0.0f;
        const KickEnvelopes env = outputOnly(zero);
        auto peakOf = [&](const int route, const KickEnvelopes* const e, std::vector<float>& x) {
            p[kParamClickRoute] = static_cast<float>(route);
            renderKick(p, f1, 48000, x, true, 0, e, nullptr, alone);
            double m = 0.0;
            for (const float y : x)
                m = std::max(m, std::fabs(static_cast<double>(y)));
            return m;
        };
        std::vector<float> a, b;
        check(peakOf(kIntoOutput, &env, a) == 0.0 && peakOf(kIntoClipper, &env, b) > 0.3, "click: volume envelope at 0, silent into OUT, not into CLIP");
        peakOf(kIntoOutput, nullptr, a);
        for (const int route : { kIntoStage1, kIntoStage2 })
        {
            peakOf(route, nullptr, b);
            check(a != b, fmt("click into route %g: distorted", route));
        }
    }

    // 26. modulation: no peak gain, nothing (bit); the head is untouched (bit); held tail at 50 Hz, 5 Hz:
    // the same after one period (10 of the note), another wave half a period later; depth turned up while
    // held: heard; rendered == head + tail (bit)
    {
        thumpstenApplyPreset(1, p);
        std::vector<float> a, b;
        p[kParamPeakGain1] = 0.0f;
        renderKick(p, f1, 48000, a, false);
        p[kParamModDepth] = 1.5f;
        renderKick(p, f1, 48000, b, false);
        check(a == b, "modulation, no peak gain: nothing (bit)");
        p[kParamPeakGain1] = 12.0f; p[kParamPeakFreq1] = 600.0f; p[kParamPeakQ1] = 2.0f;
        renderKick(p, f1, 48000, b, false);
        p[kParamModDepth] = 0.0f;
        renderKick(p, f1, 48000, a, false);
        const long tail = KickVoice::tailStartSamples(p, f1, 48000);
        check(std::equal(a.begin(), a.begin() + tail, b.begin()) && a != b, "modulation: from the start of the tail");

        p[kParamModDepth] = 1.5f; p[kParamModRate] = 5.0f;
        for (int pr = 0; pr < 2; ++pr)
        {
            p[kParamModTarget] = static_cast<float>(pr);
            renderKick(p, f1, 48000, a, false);
            RenderedKick k;
            renderKickAndTail(p, f1, 48000, k);
            b.assign(k.samples.begin(), k.samples.begin() + k.tailStart);
            b.resize(k.samples.size());
            KickVoice v = k.tail;
            v.release();
            v.process(b.data() + k.tailStart, static_cast<long>(b.size()) - k.tailStart);
            check(a == b, fmt("modulation of stage %g: rendered == head + tail (bit)", pr + 1));
        }
        p[kParamModTarget] = 0.0f;
        p[kParamGlide] = 0.0f;
        p[kParamMode] = 1.0f; p[kParamSustain] = 1.0f;
        auto rmsGap = [](const std::vector<float>& x, const long i0, const long shift) {
            double s = 0.0;
            for (long i = i0; i < i0 + 4800; ++i)
                s += std::pow(static_cast<double>(x[i]) - x[i + shift], 2.0);
            return std::sqrt(s / 4800.0);
        };
        std::vector<float> x(96000);
        KickVoice v;
        v.start(p, 50.0, 48000);
        v.process(x.data(), 96000);
        const double same = rmsGap(x, 48000, 9600), other = rmsGap(x, 48000, 4800);
        check(same < 2e-3 && other > 0.02, fmt("modulation 5 Hz: gap %g after a period, %g after half", same, other));
        p[kParamModDepth] = 0.0f;
        KickVoice w;
        w.start(p, 50.0, 48000);
        w.process(x.data(), 48000);
        p[kParamModDepth] = 1.5f;
        w.setLiveParams(p);
        w.process(x.data() + 48000, 48000);
        const double before = rmsGap(x, 33600, 4800), after = rmsGap(x, 72000, 4800);
        check(before < 2e-3 && after > 0.02, fmt("modulation turned up while held: %g before, %g after", before, after));
    }

    // MOD: settings attached to it
    {
        const auto joined = [](const float* const q, const KickEnvelopes& k, std::vector<float>& out) {
            RenderedKick r;
            renderKickAndTail(q, 50.0, 48000, r, 0, &k);
            out.assign(r.samples.begin(), r.samples.begin() + r.tailStart);
            out.resize(r.samples.size());
            KickVoice v = r.tail;
            v.release();
            v.process(out.data() + r.tailStart, static_cast<long>(out.size()) - r.tailStart);
        };
        const auto largest = [](const std::vector<float>& x, const std::vector<float>& y) {
            double g = x.size() == y.size() ? 0.0 : 1e9;
            for (size_t i = 0; i < std::min(x.size(), y.size()); ++i)
                g = std::max(g, std::fabs(static_cast<double>(x[i]) - y[i]));
            return g;
        };
        std::vector<float> a, b, c;
        // the former modulation, converted: the same movement
        for (int st = 0; st < kStageCount; ++st)
        {
            thumpstenApplyPreset(2, p);
            const int peak = st == 0 ? kParamPeakFreq1 : st == 1 ? kParamPeakFreq2 : kParamPeakFreq3;
            p[peak] = 600.0f; p[peak + 1] = 12.0f; p[peak + 2] = 2.0f;
            renderKick(p, 50.0, 48000, c, false);
            p[kParamModTarget] = static_cast<float>(st); p[kParamModDepth] = 1.5f; p[kParamModRate] = 7.0f;
            renderKick(p, 50.0, 48000, a, false);
            KickEnvelopes k;
            convertOldModulation(p, k);
            check(p[kParamModDepth] == 0.0f && k.curveOf(peak) == kEnvMod, "former modulation attached to MOD");
            renderKick(p, 50.0, 48000, b, false, 0, &k);
            const double gap = largest(a, b), heard = largest(a, c);
            check(gap < 1e-3 && heard > 0.05, fmt("former modulation == attached to MOD: gap %g, heard %g", gap, heard));
        }
        // any setting, the dry/wet too: heard, within 0 dBFS, rendered == head + tail (bit); depth 0: the middle
        thumpstenApplyPreset(2, p);
        p[kParamModRate] = 9.0f;
        for (const int t : { static_cast<int>(kTargetWet), kTargetWet + 2, static_cast<int>(kParamDrive1), static_cast<int>(kParamHighCut2),
                             static_cast<int>(kParamOutput), static_cast<int>(kParamTune), static_cast<int>(kParamSweepEnd) })
        {
            KickEnvelopes k, middle;
            const float lo = thumpstenTargetMin(t), hi = thumpstenTargetMax(t);
            const float low = thumpstenCurveValue(t, 0.4, lo, hi), high = thumpstenCurveValue(t, 0.7, lo, hi);
            k.attach(thumpstenTargetSlot(t), kEnvMod, low, high);
            middle.attach(thumpstenTargetSlot(t), kEnvCurve1, low, high);
            middle.e[kEnvCurve1].g[0] = middle.e[kEnvCurve1].g[1] = 0.5f;
            const std::string name = thumpstenTargetSymbol(t);
            renderKick(p, 50.0, 48000, a, false, 0, &k);
            joined(p, k, b);
            check(a == b, "MOD, rendered == head + tail (bit): " + name);
            renderKick(p, 50.0, 48000, b, false, 0, &middle);
            const long tail = KickVoice::tailStartSamples(p, 50.0, 48000);
            double before = 0.0;
            for (long i = 0; i < tail; ++i)
                before = std::max(before, std::fabs(static_cast<double>(a[i]) - b[i]));
            bool good = largest(a, b) > 0.003 && before < 1e-5;
            for (const float y : a)
                good = good && std::isfinite(y) && std::fabs(y) <= 1.0f;
            check(good, "MOD, from the middle, from the tail on: " + name + fmt(" (gap %g, before %g)", largest(a, b), before));
            p[kParamModAmount] = 0.0f;
            renderKick(p, 50.0, 48000, c, false, 0, &k);
            check(largest(b, c) < 1e-5, "MOD, depth 0: the middle: " + name + fmt(" (gap %g)", largest(b, c)));
            p[kParamModAmount] = 100.0f;
        }
        // held: goes on, the same after a period (5 Hz: 10 of the note)
        thumpstenApplyPreset(1, p);
        p[kParamGlide] = 0.0f; p[kParamMode] = 1.0f; p[kParamSustain] = 1.0f; p[kParamModRate] = 5.0f;
        KickEnvelopes k;
        k.attach(thumpstenTargetSlot(kParamDrive1), kEnvMod, 3.0f, 24.0f);
        k.attach(thumpstenTargetSlot(kParamHighCut2), kEnvMod, 9000.0f, 500.0f);
        std::vector<float> x(96000);
        KickVoice v;
        v.setEnvelopes(k);
        v.start(p, 50.0, 48000);
        v.process(x.data(), 96000);
        double same = 0.0, other = 0.0;
        for (long i = 48000; i < 62400; ++i)
        {
            same = std::max(same, std::fabs(static_cast<double>(x[i]) - x[i + 9600]));
            other = std::max(other, std::fabs(static_cast<double>(x[i]) - x[i + 4800]));
        }
        check(same < 0.01 && other > 0.05, fmt("MOD while held: gap %g after a period, %g after half", same, other));
        // nothing heard: a stage off
        thumpstenApplyPreset(2, p);
        p[kParamShape3] = kShapeOff;
        KickEnvelopes off;
        off.attach(thumpstenTargetSlot(kParamDrive3), kEnvMod, 0.0f, 20.0f);
        off.attach(thumpstenTargetSlot(kTargetWet + 2), kEnvMod, 0.0f, 1.0f);
        renderKick(p, 50.0, 48000, a, false, 0, &off);
        renderKick(p, 50.0, 48000, b, false);
        check(a == b, "MOD on a stage off: nothing (bit)");
        // text; not on itself
        KickEnvelopes back;
        off.e[kEnvOutput].g[1] = 0.25f;
        off.attach(thumpstenTargetSlot(kParamModRate), kEnvCurve1, 0.5f, 8.0f);
        check(back.fromString(off.toString().c_str()) && back == off, "MOD: text read back");
        off.attach(thumpstenTargetSlot(kParamModAmount), kEnvMod);
        off.sanitize();
        check(back == off, "MOD does not move itself");
        KickEnvelopes only;
        only.attach(thumpstenTargetSlot(kParamWave), kEnvMod, 0.0f, 3.0f);
        check(back.fromString(only.toString().c_str()) && back == only && !back.flat(), "MOD alone: text read back");
    }

    // curve of the body: its volume before the stages, the sub with it
    {
        const auto shape = [](UserEnvelope& e) {
            e.g[1] = 0.2f;
            e.insert(0.3f, 0.5f);
            e.t[1] = 0.6f;
        };
        std::vector<float> a, b, c;
        // no stage: the same as the curve of the output (same place in a linear chain, but for the high-pass and the latency)
        clean(p);
        p[kParamOutLowCut] = kThumpstenParams[kParamOutLowCut].min;
        p[kParamHold] = 200.0f; p[kParamDecay] = 1000.0f; p[kParamLength] = 600.0f;
        KickEnvelopes body, out;
        shape(body.e[kEnvBody]);
        shape(out.e[kEnvOutput]);
        renderKick(p, 50.0, 48000, a, false, 0, &body);
        renderKick(p, 50.0, 48000, b, false, 0, &out);
        renderKick(p, 50.0, 48000, c, false);
        double gap = 0.0, heard = 0.0;
        for (size_t i = 0; i < a.size(); ++i)
        {
            gap = std::max(gap, std::fabs(static_cast<double>(a[i]) - b[i]));
            heard = std::max(heard, std::fabs(static_cast<double>(a[i]) - c[i]));
        }
        check(gap < 0.02 && heard > 0.2, fmt("body curve, clean kick == output curve: gap %g, heard %g", gap, heard));
        // the punch keeps its level; at 0, the body and the sub are silent
        KickEnvelopes none;
        none.e[kEnvBody].g[0] = none.e[kEnvBody].g[1] = 0.0f;
        p[kParamSubDry] = 0.0f;
        renderKick(p, 50.0, 48000, a, false, 0, &none);
        check(std::all_of(a.begin(), a.end(), [](const float y) { return y == 0.0f; }), "body curve at 0: body and sub silent");
        p[kParamPunchLevel] = -6.0f;
        renderKick(p, 50.0, 48000, a, false, 0, &none);
        check(rms(a, 0, 480) > 0.01, "body curve at 0: the punch is heard");
        // before the stages: another sound than the output curve; rendered == head + tail (bit); flat: nothing (bit)
        for (int preset = 0; preset < 3; ++preset)
        {
            thumpstenApplyPreset(preset, p);
            renderKick(p, 50.0, 48000, a, false, 0, &body);
            renderKick(p, 50.0, 48000, b, false, 0, &out);
            check(a != b, "body curve: before the stages");
            RenderedKick r;
            renderKickAndTail(p, 50.0, 48000, r, 0, &body);
            b.assign(r.samples.begin(), r.samples.begin() + r.tailStart);
            b.resize(r.samples.size());
            KickVoice v = r.tail;
            v.release();
            v.process(b.data() + r.tailStart, static_cast<long>(b.size()) - r.tailStart);
            check(a == b, "body curve: rendered == head + tail (bit)");
        }
        KickEnvelopes back, both = body;
        both.e[kEnvOutput] = out.e[kEnvOutput];
        both.attach(thumpstenTargetSlot(kParamDrive1), kEnvMod, 3.0f, 9.0f);
        both.attach(thumpstenTargetSlot(kParamDrive2), kEnvCurveEnd - 1, 3.0f, 9.0f);
        check(back.fromString(both.toString().c_str()) && back == both && back.fromString(body.toString().c_str()) && back == body, "body curve: text read back");
        both.attach(thumpstenTargetSlot(kParamDrive1), kEnvBody);
        both.sanitize();
        check(both.curveOf(kParamDrive1) == -1, "the body curve moves no setting");
    }

    // stereo: two voices, one for each channel
    {
        float p[kParamCount];
        const auto channel = [&](const int c, const PunchSample* const s = nullptr) {
            std::vector<float> x;
            renderKick(p, midiToHz(29), 48000, x, true, 0, nullptr, s, 0, c);
            return x;
        };
        const auto gap = [](const std::vector<float>& a, const std::vector<float>& b) {
            double g = 0.0;
            for (size_t i = 0; i < a.size(); ++i)
                g = std::max(g, std::fabs(static_cast<double>(a[i]) - b[i]));
            return g;
        };
        thumpstenApplyPreset(1, p);
        p[kParamClipper] = 0.0f;
        check(!KickVoice::stereo(p, nullptr, 0) && gap(channel(-1), channel(1)) == 0.0 && gap(channel(-1), channel(0)) == 0.0,
              "stereo: off by default, the channels are the mono kick");
        p[kParamWidth] = 100.0f;
        const std::vector<float> mono = channel(0), l = channel(-1), r = channel(1);
        std::vector<float> mean(l.size()), side(l.size());
        double low = 0.0, all = 0.0, bass = 0.0;   // energy of the side: all of it, and below 80 Hz
        double s1 = 0.0, m1 = 0.0;
        for (size_t i = 0; i < l.size(); ++i)
        {
            mean[i] = 0.5f * (l[i] + r[i]);
            side[i] = 0.5f * (l[i] - r[i]);
        }
        const double k = 1.0 - std::exp(-2.0 * M_PI * 80.0 / 48000.0);
        double sa = 0.0, sb = 0.0, ma = 0.0, mb = 0.0;
        for (size_t i = 0; i < l.size(); ++i)
        {
            sa += k * (side[i] - sa); sb += k * (sa - sb);
            ma += k * (mean[i] - ma); mb += k * (ma - mb);
            low += sb * sb;
            bass += mb * mb;
            all += static_cast<double>(side[i]) * side[i];
            s1 += static_cast<double>(l[i]) * l[i];
            m1 += static_cast<double>(mono[i]) * mono[i];
        }
        check(KickVoice::stereo(p, nullptr, 0) && gap(mean, mono) < 1e-5, fmt("width: the mean of the channels is the mono kick (%g)", gap(mean, mono)));
        check(all > 0.01 * m1 && low < 1e-3 * bass, fmt("width: wide above, centred below (%g, %g)", all / m1, low / bass));
        check(s1 < 1.6 * m1, fmt("width: level of a channel (%g)", s1 / m1));
        p[kParamClipper] = 1.0f;
        float peak = 0.0f;
        for (const float v : channel(1))
            peak = std::max(peak, std::fabs(v));
        check(peak <= 1.0f, fmt("width: clipped (%g)", peak));

        // the buffer and the live tail of each channel are those of renderKick
        RenderedKick rk;
        renderKickAndTail(p, midiToHz(29), 48000, rk);
        std::vector<float> whole;
        renderKick(p, midiToHz(29), 48000, whole, false, 0, nullptr, nullptr, 0, 1);
        check(rk.stereo() && rk.right == whole && rk.samples != rk.right, "width: rendered channels");

        // click: the same on both, then another noise on the right
        thumpstenApplyPreset(0, p);
        p[kParamClickLevel] = -6.0f;
        p[kParamClickRoute] = kIntoOutput;
        check(gap(channel(-1), channel(1)) == 0.0, "click: mono by default");
        p[kParamClickStereo] = 1.0f;
        const std::vector<float> cl = channel(-1), cr = channel(1);
        check(KickVoice::stereo(p, nullptr, 0) && gap(cl, cr) > 0.1 && gap(cl, channel(0)) == 0.0, "click: stereo, left as before");
        check(!KickVoice::stereo(p, nullptr, 1u << kElementClick), "click: muted, one voice");

        // punch: a file whose channels differ (0.5 and -0.25 at 1 kHz, 16 bits)
        std::vector<uint8_t> d;
        const auto put = [&d](const uint32_t v, const int bytes) {
            for (int i = 0; i < bytes; ++i)
                d.push_back(static_cast<uint8_t>(v >> (8 * i)));
        };
        const auto tag = [&d](const char* const s) { d.insert(d.end(), s, s + 4); };
        const uint32_t frames = 4800;
        tag("RIFF"); put(36 + 4 * frames, 4); tag("WAVE"); tag("fmt "); put(16, 4); put(1, 2); put(2, 2);
        put(48000, 4); put(192000, 4); put(4, 2); put(16, 2); tag("data"); put(4 * frames, 4);
        for (uint32_t i = 0; i < frames; ++i)
        {
            const double s = std::cos(2.0 * M_PI * 1000.0 * i / 48000.0);
            put(static_cast<uint16_t>(static_cast<int16_t>(std::lround(16384.0 * s))), 2);
            put(static_cast<uint16_t>(static_cast<int16_t>(std::lround(-8192.0 * s))), 2);
        }
        std::string error;
        const PunchSamplePtr s = PunchSample::decode(PunchSample::encodeWav(d.data(), d.size(), "x.wav", error).c_str());
        check(s && s->stereo() && s->name == "x.wav" && s->wave.size() == frames
              && std::fabs(s->wave[0] - 1.0f) < 1e-3f && std::fabs(s->channel(1)->wave[0] + 0.5f) < 1e-3f
              && std::fabs(s->channel(0)->wave[0] - 0.25f) < 1e-3f, "punch: stereo file, balance kept, peak 1 " + error);
        if (s == nullptr)
            return 1;
        thumpstenApplyPreset(0, p);
        p[kParamClickLevel] = kThumpstenParams[kParamClickLevel].min;
        p[kParamClipper] = 0.0f;
        p[kParamPunchLevel] = -6.0f;
        p[kParamPunchRoute] = kIntoOutput;
        check(!KickVoice::stereo(p, s.get(), 0), "punch: an unused sample is not heard");
        p[kParamPunchSource] = kPunchSample;
        const std::vector<float> pl = channel(-1, s.get()), pr = channel(1, s.get()), pm = channel(0, s.get());
        double balance = 0.0;
        for (size_t i = 0; i < pl.size(); ++i)
            balance = std::max(balance, std::fabs(0.5 * (static_cast<double>(pl[i]) + pr[i]) - pm[i]));
        check(KickVoice::stereo(p, s.get(), 0) && gap(pl, pr) > 0.1 && balance < 1e-5,
              fmt("punch: stereo, its mean in mono (%g)", balance));
    }

    // 27. waves of the oscillators
    {
        const double e = 1e-4;   // dt: no polyBLEP away from the edges
        check(std::fabs(waveSample(kWaveTriangle, 0.125, e) - 0.5) < 1e-12 && std::fabs(waveSample(kWaveSaw, 0.125, e) - 0.25) < 1e-12
              && std::fabs(waveSample(kWaveSaw, 0.625, e) + 0.75) < 1e-12 && waveSample(kWaveSquare, 0.125, e) == 1.0
              && waveSample(kWaveSquare, 0.625, e) == -1.0 && std::fabs(waveSample(kWaveSine, 0.25, e) - 1.0) < 1e-12,
              "waves: values off the edges");
        const double expect[kWaveCount] = { 1.0, 8.0 / (M_PI * M_PI), 2.0 / M_PI, 4.0 / M_PI };
        for (int w = 0; w < kWaveCount; ++w)
        {
            const int n = 1 << 16;
            double a1 = 0.0, b1 = 0.0;
            for (int i = 0; i < n; ++i)
            {
                const double u = (i + 0.5) / n, y = waveSample(w, u, 1.0 / 256.0);
                a1 += y * std::sin(2.0 * M_PI * u);
                b1 += y * std::cos(2.0 * M_PI * u);
            }
            a1 *= 2.0 / n; b1 *= 2.0 / n;
            check(std::fabs(a1 / expect[w] - 1.0) < 0.01 && std::fabs(b1) < 0.01 * expect[w],
                  fmt("wave %g: fundamental %g in phase (%g out of phase)", w, a1, b1));
        }

        // aliasing of a clean steady tail at 16 x 43.95 Hz (703 Hz)
        const double f0 = 16.0 * 48000.0 * kCycles / kN;
        for (const int w : { kWaveSaw, kWaveSquare, kWaveTriangle })
        {
            clean(p);
            p[kParamWave] = static_cast<float>(w);
            p[kParamPitchStart] = 800.0f; p[kParamPitchTime] = 1.0f;
            p[kParamHold] = 1700.0f; p[kParamLength] = 1900.0f; p[kParamOutLowCut] = 10.0f;
            std::vector<float> x;
            renderKick(p, f0, 48000, x, true);
            const double db = inharmonicDb(x, 9600);
            std::printf("aliasing of the wave %d at 703 Hz: %.1f dB\n", w, db);
            check(db <= -90.0, fmt("aliasing, wave %g: %g dB", w, db));
        }

        // the sub takes the sine
        auto tone = [&](const std::vector<float>& x, const double hz) {   // dB, 200-500 ms, Hann
            std::complex<double> s = 0.0;
            for (long i = 9600; i < 24000; ++i)
                s += static_cast<double>(x[i]) * (0.5 - 0.5 * std::cos(2.0 * M_PI * (i - 9600) / 14400.0))
                   * std::polar(1.0, -2.0 * M_PI * hz * i / 48000.0);
            return 20.0 * std::log10(std::abs(s) / 3600.0 + 1e-12);
        };
        clean(p);
        p[kParamHold] = 500.0f; p[kParamLength] = 600.0f; p[kParamOutLowCut] = 10.0f;
        p[kParamSubSplit] = 600.0f;
        const float none = kThumpstenParams[kParamSubDry].min;
        std::vector<float> sine, square;
        p[kParamSubDry] = 0.0f; p[kParamSubWet] = none;
        renderKick(p, f1, 48000, sine, true);
        p[kParamWave] = kWaveSquare;
        renderKick(p, f1, 48000, square, true);
        const double sub = tone(square, f1) - tone(sine, f1);
        p[kParamSubDry] = none; p[kParamSubWet] = 0.0f;
        renderKick(p, f1, 48000, square, true);
        p[kParamWave] = kWaveSine;
        renderKick(p, f1, 48000, sine, true);
        const double raw = tone(square, f1) - tone(sine, f1);
        check(std::fabs(sub) < 0.1 && std::fabs(raw - 20.0 * std::log10(4.0 / M_PI)) < 0.1,
              fmt("waves: the sub a sine (%g dB), without it the square (%g dB)", sub, raw));

        // presets
        for (int pr = 0; pr < kThumpstenPresetCount; ++pr)
            for (const float w : { 0.5f, 1.0f, 1.5f, 2.0f, 2.5f, 3.0f })
            {
                thumpstenApplyPreset(pr, p);
                p[kParamWave] = w;
                std::vector<float> a;
                renderKick(p, f1, 48000, a, false);
                double peak = 0.0;
                bool finite = true;
                for (const float v : a)
                {
                    finite = finite && std::isfinite(v);
                    peak = std::max(peak, std::fabs(static_cast<double>(v)));
                }
                RenderedKick k;
                renderKickAndTail(p, f1, 48000, k);
                std::vector<float> b(k.samples.begin(), k.samples.begin() + k.tailStart);
                b.resize(k.samples.size());
                KickVoice v = k.tail;
                v.release();
                v.process(b.data() + k.tailStart, static_cast<long>(b.size()) - k.tailStart);
                check(finite && peak <= 1.0 + 1e-6 && a == b, fmt("waves: preset %g, wave %g: finite, peak %g, head + tail", pr, w, peak));
            }
    }

    // 28. envelopes of the factory presets: valid, written as toString writes them (read back to the
    // bit), not flat when given; the others flat.  Clap: four hits on the output volume
    {
        int withEnv = 0;
        for (int pr = 0; pr < kThumpstenPresetCount; ++pr)
        {
            const char* const text = thumpstenPresetEnvelopes(pr);
            KickEnvelopes e;
            const bool ok = e.fromString(text);
            const bool given = *text != 0;
            withEnv += given ? 1 : 0;
            check(ok && e.toString() == text && (given ? !(e == KickEnvelopes()) : e == KickEnvelopes()),
                  fmt("envelopes of preset %g: valid, canonical, flat only when not given", pr));
            if (std::strcmp(kThumpstenPresets[pr].name, "Clap") != 0)
                continue;
            thumpstenApplyPreset(pr, p);
            std::vector<float> withIt, flat;
            renderKick(p, f1, 48000, withIt, false, 0, &e);
            renderKick(p, f1, 48000, flat, false);
            // the dips of the drawn volume (0.1 at 2.4, 5.3, 8.2 % of the length) between the hits
            const long len = static_cast<long>(withIt.size());
            const double dip = rms(withIt, std::lround(0.0526 * len) - 48, std::lround(0.0526 * len) + 48);
            const double hit = rms(withIt, std::lround(0.0289 * len) + 48, std::lround(0.0289 * len) + 240);
            check(withIt != flat && dip < 0.3 * hit, fmt("Clap: hits drawn, dip %g, hit %g", dip, hit));
        }
        check(withEnv == 5, fmt("factory presets with envelopes: %g (Raw, Clap, the three reverse)", withEnv));
    }

    // 29. punch wave Noise: the same every time, head + live tail == rendered (bit); its pitch
    // settings do nothing; in the band of the host at the same RMS whatever the rate (oversampling);
    // much brighter than the sine punch; the decay and the tone still shape it
    {
        const unsigned punchAlone = ((1u << kElementCount) - 1u) & ~(1u << kElementPunch);
        auto bandRms = [](const std::vector<float>& x, const double fs, const double ms0, const double ms1) {
            return rms(x, std::lround(ms0 * 1e-3 * fs), std::lround(ms1 * 1e-3 * fs));
        };
        defaults(p);
        p[kParamPunchLevel] = -6.0f; p[kParamPunchWave] = static_cast<float>(kPunchNoise);
        p[kParamPunchDecay] = 200.0f; p[kParamPunchRoute] = kIntoOutput;
        std::vector<float> a, b, c;
        renderKick(p, f1, 48000, a, false);
        renderKick(p, f1, 48000, b, false);
        RenderedKick k;
        renderKickAndTail(p, f1, 48000, k);
        std::vector<float> h(k.samples.begin(), k.samples.begin() + k.tailStart);
        h.resize(k.samples.size());
        KickVoice v = k.tail;
        v.release();
        v.process(h.data() + k.tailStart, static_cast<long>(h.size()) - k.tailStart);
        check(a == b && a == h, "punch noise: the same every time, head + tail == rendered (bit)");
        p[kParamPunchStart] = 9000.0f; p[kParamPunchEnd] = 30.0f; p[kParamPunchTime] = 80.0f;
        renderKick(p, f1, 48000, c, false);
        check(c == a, "punch noise: start, end and time do nothing");
        for (const int q : { kParamPunchStart, kParamPunchEnd, kParamPunchTime })
            p[q] = kThumpstenParams[q].def;
        // the punch alone, clean (clipper off): RMS over 5-25 ms at three rates
        p[kParamClipper] = kClipperOff;
        double r[3];
        const double rates[3] = { 44100.0, 48000.0, 96000.0 };
        for (int i = 0; i < 3; ++i)
        {
            std::vector<float> x;
            renderKick(p, f1, rates[i], x, false, 0, nullptr, nullptr, punchAlone);
            r[i] = bandRms(x, rates[i], 5.0, 25.0);
        }
        const double spread = 20.0 * std::log10(std::max({ r[0], r[1], r[2] }) / std::min({ r[0], r[1], r[2] }));
        check(spread < 1.0, fmt("punch noise: RMS at 44.1, 48, 96 kHz within %g dB", spread));
        // brighter than the sine: share of the power above 5 kHz
        auto above = [](const std::vector<float>& x, const double fs) {
            const long n0 = std::lround(0.005 * fs), n = 4096;
            std::complex<double> s;
            double hi = 0.0, all = 0.0;
            for (int f = 1; f < n / 2; ++f)
            {
                s = 0.0;
                for (long i = 0; i < n; ++i)
                    s += static_cast<double>(x[n0 + i]) * std::polar(1.0, -2.0 * M_PI * f * i / n);
                const double pw = std::norm(s);
                all += pw;
                if (f * fs / n > 5000.0)
                    hi += pw;
            }
            return hi / all;
        };
        std::vector<float> noise, sine, toned, shortDecay;
        renderKick(p, f1, 48000, noise, false, 0, nullptr, nullptr, punchAlone);
        p[kParamPunchWave] = kWaveSine;
        renderKick(p, f1, 48000, sine, false, 0, nullptr, nullptr, punchAlone);
        p[kParamPunchWave] = static_cast<float>(kPunchNoise);
        const double hn = above(noise, 48000), hs = above(sine, 48000);
        check(hn > 0.5 && hs < 0.01, fmt("punch noise: %g of its power above 5 kHz (sine %g)", hn, hs));
        p[kParamPunchTone] = 1000.0f;
        renderKick(p, f1, 48000, toned, false, 0, nullptr, nullptr, punchAlone);
        p[kParamPunchTone] = kThumpstenParams[kParamPunchTone].max;
        p[kParamPunchDecay] = 20.0f;
        renderKick(p, f1, 48000, shortDecay, false, 0, nullptr, nullptr, punchAlone);
        const double ht = above(toned, 48000);
        const double late = bandRms(shortDecay, 48000, 30.0, 40.0), lateLong = bandRms(noise, 48000, 30.0, 40.0);
        check(ht < 0.05 && late < 0.01 * lateLong, fmt("punch noise: tone 1 kHz %g above 5 kHz; decay 20 ms %g vs %g", ht, late, lateLong));
    }

    // 30. equalizer of the stages
    {
        const double fs = 48000;
        // clean, steady tail at hz through a linear stage (hard clip, drive 0 dB: nothing above its limit)
        const auto linear = [&](float* const q, const int stage) {
            clean(q);
            static const int shapes[3] = { kParamShape1, kParamShape2, kParamShape3 };
            q[shapes[stage]] = kShapeHard;
            q[shapes[stage] + 1] = 0.0f;
            q[kParamHold] = 1000.0f;
            q[kParamLength] = 1500.0f;
            q[kParamPitchStart] = 200.0f;
            q[kParamPitchTime] = 1.0f;
            q[kParamOutput] = -24.0f;   // far from full scale with +24 dB
        };
        const auto level = [&](const float* const q, const double hz) {
            std::vector<float> x;
            renderKick(q, hz, fs, x, true);
            return 20.0 * std::log10(rms(x, 24000, 43200));   // 0.4 s: whole periods of 1000, 250 and 500 Hz
        };
        float p[kParamCount], q[kParamCount];
        thumpstenApplyPreset(2, p);
        std::memcpy(q, p, sizeof(q));
        for (int s = 0; s < kStageCount; ++s)
            for (int b = 0; b < kExtraBells; ++b)
            {
                q[thumpstenBellParam(s, b)] = 3000.0f;
                q[thumpstenBellParam(s, b) + 2] = 8.0f;
            }
        std::vector<float> a, c;
        renderKick(p, midiToHz(29.0), fs, a, false);
        renderKick(q, midiToHz(29.0), fs, c, false);
        check(a == c, "bells at 0 dB: nothing changes (bit)");

        // PRE: the equalizer of stage 2 before its drive == the same after a linear stage 1; not the same as POST
        {
            linear(p, 0);
            p[kParamOutput] = -6.0f;
            p[kParamShape2] = kShapeSoft;
            p[kParamDrive2] = 18.0f;
            const auto equalizer = [](float* const v, const int first, const int s) {   // cuts only: stage 1 stays linear
                v[first + 2] = 60.0f; v[first + 3] = 400.0f; v[first + 4] = -8.0f; v[first + 5] = 2.0f; v[first + 6] = 6000.0f;
                v[thumpstenBellParam(s, 1)] = 900.0f; v[thumpstenBellParam(s, 1) + 1] = -10.0f;
            };
            for (const float shape : { static_cast<float>(kShapeSoft), static_cast<float>(kShapeFold), static_cast<float>(kShapeAsym) })
            {
                p[kParamShape2] = shape;
                std::vector<float> before, chain, after;
                std::memcpy(q, p, sizeof(q));
                q[kParamPitchStart] = 1500.0f; q[kParamPitchTime] = 60.0f; q[kParamAttack] = 5.0f;
                float w[kParamCount];
                std::memcpy(w, q, sizeof(w));
                equalizer(q, kParamShape2, 1);
                renderKick(q, 60.0, fs, after, true);
                q[kParamEqPre2] = 1.0f;
                renderKick(q, 60.0, fs, before, true);
                equalizer(w, kParamShape1, 0);
                renderKick(w, 60.0, fs, chain, true);
                double gap = 0.0, far = 0.0;
                for (size_t i = 0; i < before.size(); ++i)
                {
                    gap = std::max(gap, std::fabs(static_cast<double>(before[i]) - chain[i]));
                    far = std::max(far, std::fabs(static_cast<double>(before[i]) - after[i]));
                }
                check(gap < 1e-3 && far > 0.05, fmt("EQ before the drive == after a linear stage: gap %g, against POST %g", gap, far));
            }
            // a stage off: nothing; no filter: PRE == POST; rendered == head and tail, with curves
            thumpstenApplyPreset(2, p);
            std::memcpy(q, p, sizeof(q));
            for (int s = 0; s < kStageCount; ++s)
            {
                static const int shapes[3] = { kParamShape1, kParamShape2, kParamShape3 };
                p[shapes[s]] = q[shapes[s]] = kShapeOff;
                q[kParamEqPre1 + s] = 1.0f;
            }
            renderKick(p, midiToHz(29.0), fs, a, false);
            renderKick(q, midiToHz(29.0), fs, c, false);
            check(a == c, "EQ before the drive, stages off: nothing changes (bit)");
            thumpstenApplyPreset(2, p);
            p[kParamEqPre1] = p[kParamEqPre2] = p[kParamEqPre3] = 1.0f;
            KickEnvelopes k;
            k.attach(thumpstenTargetSlot(kParamHighCut1), 1, 800.0f, 20000.0f);
            k.attach(thumpstenTargetSlot(thumpstenBellParam(1, 0) + 1), 1, 0.0f, 18.0f);
            k.attach(thumpstenTargetSlot(kParamDrive3), 1, 30.0f, 3.0f);
            k.e[1].g[1] = 0.1f;
            renderKick(p, midiToHz(29.0), fs, a, false, 0, &k);
            bool good = true;
            for (const float y : a)
                good = good && std::isfinite(y) && std::fabs(y) <= 1.0f;
            RenderedKick rk;
            renderKickAndTail(p, midiToHz(29.0), fs, rk, 0, &k);
            std::vector<float> joined(rk.samples.begin(), rk.samples.begin() + rk.tailStart);
            joined.resize(rk.samples.size());
            KickVoice tail = rk.tail;
            tail.release();
            tail.process(joined.data() + rk.tailStart, static_cast<long>(joined.size()) - rk.tailStart);
            check(good && a == joined, "EQ before the drive, with curves: head + tail == rendered (bit)");
            thumpstenApplyPreset(2, p);
        }

        double worst = 0.0;
        for (int s = 0; s < kStageCount; ++s)
        {
            linear(p, s);
            const double flat[2] = { level(p, 250.0), level(p, 1000.0) };
            const auto compare = [&](const float* const v) {
                const double hz[2] = { 250.0, 1000.0 };
                double db[2];
                KickVoice::stageResponse(v, s, fs, hz, db, 2);
                for (int i = 0; i < 2; ++i)
                    worst = std::max(worst, std::fabs(level(v, hz[i]) - flat[i] - db[i]));
                return db[1];
            };
            for (int b = 0; b < kExtraBells; ++b)
            {
                std::memcpy(q, p, sizeof(q));
                float* const v = q + thumpstenBellParam(s, b);
                v[0] = 1000.0f; v[1] = b == 1 ? -18.0f : 12.0f; v[2] = 2.0f;
                check(std::fabs(compare(q) - v[1]) < 1e-6, "stageResponse: the gain of a bell at its centre");
                v[0] = 400.0f;
            }
            // all of them, with the peak and the cuts
            static const int lowCut[3] = { kParamLowCut1, kParamLowCut2, kParamLowCut3 };
            q[lowCut[s]] = 150.0f; q[lowCut[s] + 1] = 700.0f; q[lowCut[s] + 2] = -5.0f; q[lowCut[s] + 4] = 2500.0f;
            for (int b = 0; b < kExtraBells; ++b)
            {
                float* const v = q + thumpstenBellParam(s, b);
                v[0] = 200.0f * (b + 1); v[1] = 3.0f * (b + 1); v[2] = 0.7f + b;
            }
            compare(q);
        }
        check(worst < 0.05, fmt("equalizer: level as stageResponse within %g dB", worst));

        for (int pr = 0; pr < kThumpstenPresetCount; ++pr)
        {
            thumpstenApplyPreset(pr, p);
            for (int s = 0; s < kStageCount; ++s)
                for (int b = 0; b < kExtraBells; ++b)
                    p[thumpstenBellParam(s, b) + 1] = b == 1 ? -24.0f : 24.0f;
            KickEnvelopes env;
            env.fromString(thumpstenPresetEnvelopes(pr));
            renderKick(p, midiToHz(29.0), fs, a, false, 0, &env);
            RenderedKick k;
            renderKickAndTail(p, midiToHz(29.0), fs, k, 0, &env);
            std::vector<float> h(k.samples.begin(), k.samples.begin() + k.tailStart);
            h.resize(k.samples.size());
            KickVoice v = k.tail;
            v.release();
            v.process(h.data() + k.tailStart, static_cast<long>(h.size()) - k.tailStart);
            bool good = true;
            for (const float y : a)
                good = good && std::isfinite(y) && std::fabs(y) <= 1.0f;
            check(good, std::string("bells at +-24 dB: finite, peak <= 0 dBFS: ") + kThumpstenPresets[pr].name);
            check(a == h && a == k.samples, std::string("bells: head + tail == rendered (bit): ") + kThumpstenPresets[pr].name);
        }

        // automation: on at +12 dB, then back to 0 dB
        linear(p, 1);
        p[kParamMode] = kModeLive;
        p[kParamSustain] = 1.0f;
        const int bell = thumpstenBellParam(1, 2);
        p[bell] = 1000.0f;
        KickVoice v;
        v.start(p, 1000.0, fs);
        std::vector<float> x(72000);
        v.process(x.data(), 24000);
        p[bell + 1] = 12.0f;
        v.setLiveParams(p);
        v.process(x.data() + 24000, 24000);
        p[bell + 1] = 0.0f;
        v.setLiveParams(p);
        v.process(x.data() + 48000, 24000);
        const double r0 = rms(x, 19200, 24000), r1 = rms(x, 43200, 48000), r2 = rms(x, 67200, 72000);
        check(std::fabs(20.0 * std::log10(r1 / r0) - 12.0) < 0.05 && std::fabs(20.0 * std::log10(r2 / r0)) < 0.05,
              fmt("bell automated: %g dB, then %g", 20.0 * std::log10(r1 / r0), 20.0 * std::log10(r2 / r0)));
        double peak = 0.0;
        for (const float y : x)
            peak = std::max(peak, std::fabs(static_cast<double>(y)));
        check(peak < 1.01 * std::sqrt(2.0) * r1, fmt("bell automated: peak %g, steady %g", peak, std::sqrt(2.0) * r1));
    }

    // 31. free curves
    {
        const double fs = 48000, hz = midiToHz(29.0);
        std::vector<float> a, b;
        float p[kParamCount], q[kParamCount];
        for (int i = 0; i < kTargetSlots; ++i)
        {
            const int t = thumpstenTarget(i);
            const float lo = thumpstenTargetMin(t), hi = thumpstenTargetMax(t);
            KickEnvelopes k;
            bool good = thumpstenTargetSlot(t) == i && k.fromString((std::string("curve3=") + thumpstenTargetSymbol(t) + "@0:0:0 1:1:0").c_str())
                     && k.curveOf(t) == 3 && k.link[i].low == lo && k.link[i].high == hi;
            good = good && thumpstenCurveValue(t, 0.0, hi, lo) == hi && thumpstenCurveValue(t, 1.0, hi, lo) == lo;
            const float mid = thumpstenCurveValue(t, 0.5, lo, hi);
            good = good && mid > lo && mid < hi && std::fabs(thumpstenCurveValue(t, 0.5, hi, lo) - mid) < 1e-5 * hi;
            check(good, std::string("target of a curve: ") + thumpstenTargetSymbol(t));
        }

        // a constant curve is the knob
        thumpstenApplyPreset(2, p);   // Raw: the three stages on
        for (int s = 0; s < kStageCount; ++s)
            for (int i = 1; i < kStageTargets; ++i)
            {
                const int t = thumpstenTarget(s * kStageTargets + i);
                KickEnvelopes k;
                UserEnvelope& e = attach(k, i % kCurveCount, t);
                e.g[0] = e.g[1] = 0.6f;
                std::memcpy(q, p, sizeof(q));
                q[t] = thumpstenCurveValue(t, 0.6f, kThumpstenParams[t].min, kThumpstenParams[t].max);
                renderKick(p, hz, fs, a, false, 0, &k);
                renderKick(q, hz, fs, b, false);
                check(a == b, std::string("constant curve == knob (bit): ") + thumpstenTargetSymbol(t));
            }
        // the rest of the kick: everything on, one channel of two
        p[kParamModDepth] = 0.5f;
        p[kParamModTarget] = 1.0f;
        p[kParamWidth] = 40.0f;
        p[kParamPunchLevel] = -6.0f;
        p[kParamSubDry] = -9.0f;
        p[kParamSweepGain] = 12.0f;
        KickEnvelopes swing;   // for the depth of MOD
        swing.attach(thumpstenTargetSlot(kParamDrive1), kEnvMod, 6.0f, 20.0f);
        for (int i = kStageSlots; i < kTargetSlots; ++i)
        {
            const int t = thumpstenTarget(i);
            KickEnvelopes k = swing;
            UserEnvelope& e = attach(k, i % kCurveCount, t);
            e.g[0] = e.g[1] = 0.6f;
            std::memcpy(q, p, sizeof(q));
            q[t] = thumpstenCurveValue(t, 0.6f, kThumpstenParams[t].min, kThumpstenParams[t].max);
            renderKick(p, hz, fs, a, false, 0, &k, nullptr, 0, 1);
            renderKick(q, hz, fs, b, false, 0, &swing, nullptr, 0, 1);
            check(a == b, std::string("constant curve == knob (bit): ") + thumpstenTargetSymbol(t));
            e.g[1] = 0.1f;
            renderKick(p, hz, fs, b, false, 0, &k, nullptr, 0, 1);
            bool good = a != b;
            for (const float y : b)
                good = good && std::isfinite(y) && std::fabs(y) <= 1.0f;
            check(good, std::string("a moving curve changes the kick: ") + thumpstenTargetSymbol(t));
        }
        // flat at the value of the knob, everything off: nothing (bit); leaving it: heard, in stereo for the width
        thumpstenApplyPreset(2, p);
        p[kParamSubDry] = p[kParamPunchLevel] = kThumpstenParams[kParamSubDry].min;
        p[kParamSubWet] = p[kParamWidth] = p[kParamSweepGain] = p[kParamWave] = 0.0f;
        renderKick(p, hz, fs, b, false, 0, nullptr, nullptr, 0, 1);
        for (const int t : { kParamSubDry, kParamSubWet, kParamPunchLevel, kParamWidth, kParamSweepGain, kParamWave, kParamTune })
        {
            KickEnvelopes k;
            const bool top = t == kParamSubWet || t == kParamTune;
            k.attach(thumpstenTargetSlot(t), 1, top ? kThumpstenParams[t].min : kThumpstenParams[t].max, p[t]);
            renderKick(p, hz, fs, a, false, 0, &k, nullptr, 0, 1);
            check(a == b && !KickVoice::stereo(p, nullptr, 0, &k), std::string("flat at the knob, off: nothing (bit): ") + thumpstenTargetSymbol(t));
            k.e[1].g[1] = 0.5f;
            renderKick(p, hz, fs, a, false, 0, &k, nullptr, 0, 1);
            check(a != b && KickVoice::stereo(p, nullptr, 0, &k) == (t == kParamWidth), std::string("switched on by its curve: ") + thumpstenTargetSymbol(t));
        }
        {
            KickEnvelopes k;   // muted elements stay muted
            k.attach(thumpstenTargetSlot(kParamPunchLevel), 1, -20.0f, 0.0f);
            k.attach(thumpstenTargetSlot(kParamSweepGain), 1, 3.0f, 20.0f);
            k.attach(thumpstenTargetSlot(kParamSubDry), 2, -20.0f, 0.0f);
            const unsigned muted = (1u << kElementPunch) | (1u << kElementSweep);
            KickEnvelopes sub;
            sub.attach(thumpstenTargetSlot(kParamSubDry), 2, -20.0f, 0.0f);
            renderKick(p, hz, fs, a, false, 0, &k, nullptr, muted);
            renderKick(p, hz, fs, b, false, 0, &sub, nullptr, muted);
            check(a == b, "curves of muted elements: nothing (bit)");
        }
        // the pitch follows the curve: an octave up along the kick, in semitones
        {
            clean(q);
            q[kParamHold] = 1000.0f;
            q[kParamLength] = 1200.0f;
            q[kParamPitchStart] = 440.0f;
            q[kParamPitchTime] = 1.0f;
            KickEnvelopes k;
            k.attach(thumpstenTargetSlot(kParamTune), 1, 0.0f, 12.0f);
            k.e[1].g[0] = 0.0f;
            renderKick(q, 440.0, fs, a, true, 0, &k);
            double worst = 0.0;
            for (int j = 1; j < 9; ++j)
            {
                // crossings upwards around the time j / 10 s
                double first = 0.0, last = 0.0;
                int n = -1;
                for (long i = 4800 * j - 480; i < 4800 * j + 480; ++i)
                    if (a[i] < 0.0f && a[i + 1] >= 0.0f)
                    {
                        last = i + a[i] / (static_cast<double>(a[i]) - a[i + 1]);
                        first = ++n == 0 ? last : first;
                    }
                const double at = 0.5 * (first + last) / fs, f = n * fs / (last - first);
                worst = std::max(worst, std::fabs(12.0 * std::log2(f / 440.0) - 12.0 * at / 1.2));
            }
            check(worst < 0.03, fmt("tune: the pitch follows the curve within %g semitone", worst));
        }

        thumpstenApplyPreset(2, p);
        {
            KickEnvelopes k;
            attach(k, 0, kParamDrive2).g[1] = 0.2f;
            std::memcpy(q, p, sizeof(q));
            q[kParamMode] = kModeLive;
            KickVoice v, w;
            v.setEnvelopes(k);
            w.setEnvelopes(k);
            v.start(q, hz, fs);
            w.start(q, hz, fs);
            q[kParamDrive2] = 0.0f;
            v.setLiveParams(q);
            a.assign(20000, 0.0f);
            b = a;
            v.process(a.data(), 20000);
            w.process(b.data(), 20000);
            check(a == b, "an attached parameter ignores its automation");
            KickEnvelopes off;
            attach(off, 0, kParamDrive2).g[1] = 0.2f;
            off.e[kEnvCurve1 + 1].g[1] = 0.1f;
            std::memcpy(q, p, sizeof(q));
            q[kParamShape2] = kShapeOff;
            renderKick(q, hz, fs, a, false, 0, &off);
            renderKick(q, hz, fs, b, false);
            check(a == b, "curve on a stage off, curve not attached: nothing (bit)");
        }

        // one curve, three settings and a dry/wet, one inverted, each within its bottom and top: the knobs there at
        // both ends of the curve (bit)
        for (const float g : { 0.0f, 1.0f })
        {
            KickEnvelopes k;
            k.attach(thumpstenTargetSlot(kParamDrive1), 2, 12.0f, 20.0f);
            k.attach(thumpstenTargetSlot(kParamHighCut2), 2, 8000.0f, 800.0f);
            k.attach(thumpstenTargetSlot(thumpstenBellParam(2, 1) + 1), 2, -6.0f, 9.0f);
            k.attach(thumpstenTargetSlot(kTargetWet + 2), 2, 0.25f, 0.5f);
            k.e[2].g[0] = k.e[2].g[1] = g;
            KickEnvelopes w;
            UserEnvelope& e = attach(w, 0, kTargetWet + 2);
            e.g[0] = e.g[1] = g > 0.5f ? 0.5f : 0.25f;
            std::memcpy(q, p, sizeof(q));
            q[kParamDrive1] = g > 0.5f ? 20.0f : 12.0f;
            q[kParamHighCut2] = g > 0.5f ? 800.0f : 8000.0f;
            q[thumpstenBellParam(2, 1) + 1] = g > 0.5f ? 9.0f : -6.0f;
            renderKick(p, hz, fs, a, false, 0, &k);
            renderKick(q, hz, fs, b, false, 0, &w);
            check(a == b, fmt("one curve at %g, four targets: their bottom or top", g));
        }

        // a ramp of gain, 0 to +24 dB, on a bell at the note, through a linear stage
        clean(p);
        p[kParamShape1] = kShapeHard;
        p[kParamDrive1] = 0.0f;
        p[kParamHold] = 1000.0f;
        p[kParamLength] = 1500.0f;
        p[kParamPitchStart] = 200.0f;
        p[kParamPitchTime] = 1.0f;
        p[kParamOutput] = -24.0f;
        p[thumpstenBellParam(0, 1)] = 1000.0f;
        KickEnvelopes ramp;
        attach(ramp, 5, thumpstenBellParam(0, 1) + 1).g[0] = 0.5f;
        renderKick(p, 1000.0, fs, a, true, 0, &ramp);
        renderKick(p, 1000.0, fs, b, true);
        double worst = 0.0;
        for (long i = 4800; i < 45600; i += 4800)
            worst = std::max(worst, std::fabs(20.0 * std::log10(rms(a, i, i + 480) / rms(b, i, i + 480)) - 24.0 * (i + 240) / 72000.0));
        check(worst < 0.1, fmt("ramp of gain on a bell followed within %g dB", worst));

        // six curves on every preset
        for (int pr = 0; pr < kThumpstenPresetCount; ++pr)
        {
            thumpstenApplyPreset(pr, p);
            KickEnvelopes k;
            k.fromString(thumpstenPresetEnvelopes(pr));
            const int targets[kCurveCount] = { kTargetWet, kParamDrive1, kParamHighCut1, kParamLowCut2,
                                               thumpstenBellParam(0, 2) + 1, thumpstenBellParam(1, 0) };
            for (int c = 0; c < kCurveCount; ++c)
            {
                UserEnvelope& e = attach(k, c, targets[c]);
                e.g[0] = c % 2 ? 0.1f : 1.0f;
                e.g[1] = 0.5f;
                e.insert(0.1f + 0.1f * c, c % 2 ? 0.9f : 0.2f);
                e.t[0] = 0.7f - 0.3f * c;
            }
            k.attach(thumpstenTargetSlot(kParamPeakFreq3), 1, 3000.0f, 200.0f);
            k.attach(thumpstenTargetSlot(kParamPeakGain3), 1, -3.0f, 12.0f);
            for (int i = kStageSlots; i < kTargetSlots; ++i)
                k.attach(i, 1 + i % kCurveCount);
            renderKick(p, hz, fs, a, false, 0, &k);
            bool good = true;
            for (const float y : a)
                good = good && std::isfinite(y) && std::fabs(y) <= 1.0f;
            check(good, std::string("six curves: finite, peak <= 0 dBFS: ") + kThumpstenPresets[pr].name);
            RenderedKick r;
            renderKickAndTail(p, hz, fs, r, 0, &k);
            std::vector<float> h(r.samples.begin(), r.samples.begin() + r.tailStart);
            h.resize(r.samples.size());
            KickVoice v = r.tail;
            v.release();
            v.process(h.data() + r.tailStart, static_cast<long>(h.size()) - r.tailStart);
            renderKick(p, hz, fs, a, false, 0, &k, nullptr, 0, -1);
            check(r.stereo() && a == h && a == r.samples, std::string("six curves: head + tail == rendered (bit): ") + kThumpstenPresets[pr].name);
        }

        // held by a sustain: the ramp stops with the time of the envelopes, goes on after the note-off
        clean(p);
        p[kParamShape1] = kShapeHard;
        p[kParamDrive1] = 0.0f;
        p[kParamHold] = 200.0f;
        p[kParamLength] = 1000.0f;
        p[kParamDecay] = 3000.0f;
        p[kParamOutput] = -24.0f;
        p[kParamMode] = kModeLive;
        p[kParamSustain] = 1.0f;
        p[thumpstenBellParam(0, 1)] = 1000.0f;
        KickVoice v;
        v.setEnvelopes(ramp);
        v.start(p, 1000.0, fs);
        a.assign(72000, 0.0f);
        v.process(a.data(), 72000);
        const double early = rms(a, 14400, 19200), late = rms(a, 67200, 72000);
        check(std::fabs(20.0 * std::log10(late / early)) < 0.01, fmt("curve held by the sustain: %g dB", 20.0 * std::log10(late / early)));
    }

    std::printf("%d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
