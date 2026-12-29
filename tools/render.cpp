/*
 * Thumpsten - renders a kick into a WAV file (32-bit float, stereo if the kick is), outside the plugin.
 *
 *   render [-p PRESET] [-n NOTE] [-r RATE] [-f FACTOR] [-s HELD] [-b ST@MS] [-g NOTE@MS]
 *          [-a symbol=value@MS] [-e ENVELOPE] [-w PUNCH.wav] [-m MUTES] [symbol=value ...] out.wav
 *   render -l          list of the parameters (symbol, range, default) and of the presets
 *
 * Without -s, -b, -g, -a: the rendered mode (the kick whole).  Otherwise the live mode as the
 * plugin plays it: head pre-rendered, live tail; -s HELD: Sustain on, the key held HELD ms;
 * -b ST@MS: bend of ST semitones from MS ms on (repeatable: -b 12@600 -b 0@900); -g NOTE@MS:
 * legato to NOTE at MS (in Portamento; repeatable); -a symbol=value@MS: automation of a
 * parameter followed by the tail (drives, filters of the stages, out_low_cut, output;
 * repeatable).  Events before the start of the live tail apply at its start.  -e: envelopes,
 * "out=u:g:t u:g:t ...|curve1=<target>@u:g:t ..." (UserEnvelope.hpp, KickEnvelopes; one argument, quoted; a bare
 * "u:g:t ..." is the output volume; without -e: those of the preset).  -w: the punch from a WAV
 * file (sets punch_source; give punch_level too).  -m: elements muted (Listening::toString, e.g.
 * 02000000: the punch alone).  Latency removed.
 * PRESET: name or number (default: Kick, the first); NOTE: MIDI note (default 29, F1 = 43.65 Hz);
 * RATE: Hz (default 48000); FACTOR: oversampling forced (default: the engine's choice).
 * Prints the render time, the peak and the length.
 *
 * Copyright (C) 2026 Thumpsten authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KickEngine.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

using namespace thumpsten;

static bool writeWav(const char* const path, const std::vector<float>& x, const unsigned rate,
                     const unsigned channels)
{
    FILE* const f = std::fopen(path, "wb");
    if (!f)
        return false;
    const uint32_t data = static_cast<uint32_t>(x.size() * 4);
    auto u32 = [f](uint32_t v) { unsigned char b[4] = { (unsigned char)v, (unsigned char)(v >> 8),
                                  (unsigned char)(v >> 16), (unsigned char)(v >> 24) }; std::fwrite(b, 1, 4, f); };
    auto u16 = [f](unsigned v) { unsigned char b[2] = { (unsigned char)v, (unsigned char)(v >> 8) };
                                 std::fwrite(b, 1, 2, f); };
    std::fwrite("RIFF", 1, 4, f); u32(36 + data); std::fwrite("WAVE", 1, 4, f);
    std::fwrite("fmt ", 1, 4, f); u32(16); u16(3); u16(channels); u32(rate);
    u32(rate * 4 * channels); u16(4 * channels); u16(32);
    std::fwrite("data", 1, 4, f); u32(data);
    for (const float v : x)
    {
        uint32_t b;
        std::memcpy(&b, &v, 4);
        u32(b);
    }
    return std::fclose(f) == 0;
}

static void list()
{
    std::printf("Parameters (symbol, min, max, default, unit):\n");
    for (int i = 0; i < kParamCount; ++i)
    {
        const ThumpstenParamInfo& q = kThumpstenParams[i];
        std::printf("  %-12s %9g %9g %9g %s\n", q.symbol, q.min, q.max, q.def, q.unit);
    }
    std::printf("Shapes: 0 Off, 1 Soft, 2 Hard, 3 Fold, 4 Asym\nPresets:\n");
    for (int i = 0; i < kThumpstenPresetCount; ++i)
        std::printf("  %d %s\n", i, kThumpstenPresets[i].name);
}

struct Event { double ms; int kind; int param; double value; };   // kind 0 bend, 1 legato, 2 automation

// the head of the kick, then its tail, live: held, with its events
static void playHeld(const RenderedKick& rk, const bool right, const float* const settings,
                     const std::vector<Event>& events, const double held, const double rate, std::vector<float>& out)
{
    float p[kParamCount];
    std::memcpy(p, settings, sizeof(p));
    const std::vector<float>& head = right ? rk.right : rk.samples;
    out.assign(head.begin(), head.begin() + rk.tailStart);
    KickVoice v = right ? rk.tailRight : rk.tail;
    const long lat = v.latency();
    const long nHeld = std::lround(std::max(0.0, held) * 1e-3 * rate) + lat;
    long done = rk.tailStart;
    float buf[64];
    size_t next = 0;
    while (v.active())
    {
        if (done >= nHeld)
            v.release();
        // events are given in kick time: the output is late by lat
        for (; next < events.size() && done >= std::lround(events[next].ms * 1e-3 * rate) + lat; ++next)
        {
            const Event& e = events[next];
            if (e.kind == 0)
                v.setBend(e.value);
            else if (e.kind == 1)
                v.setNote(midiToHz(e.value));
            else
            {
                const ThumpstenParamInfo& q = kThumpstenParams[e.param];
                p[e.param] = std::max(q.min, std::min(q.max, static_cast<float>(e.value)));
                v.setLiveParams(p);
            }
        }
        v.process(buf, 64);
        out.insert(out.end(), buf, buf + 64);
        done += 64;
    }
    out.erase(out.begin(), out.begin() + lat);
}

int main(int argc, char** argv)
{
    int preset = 0;
    double note = 29.0, rate = 48000.0;
    unsigned factor = 0;
    double held = -1.0;
    std::vector<Event> events;
    const char* outPath = nullptr;
    std::vector<std::pair<int, float>> overrides;
    KickEnvelopes env;
    bool envGiven = false;
    PunchSamplePtr punch;
    Listening listen;

    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        if (a == "-l")
        {
            list();
            return 0;
        }
        if ((a == "-p" || a == "-n" || a == "-r" || a == "-f" || a == "-s" || a == "-b" || a == "-g" || a == "-a"
             || a == "-e" || a == "-w" || a == "-m")
            && i + 1 < argc)
        {
            const char* const v = argv[++i];
            if (a == "-p")
            {
                preset = -1;
                for (int k = 0; k < kThumpstenPresetCount; ++k)
                    if (std::strcmp(kThumpstenPresets[k].name, v) == 0 || std::to_string(k) == v)
                        preset = k;
                if (preset < 0)
                {
                    std::fprintf(stderr, "unknown preset: %s\n", v);
                    return 1;
                }
            }
            else if (a == "-n")
                note = std::atof(v);
            else if (a == "-r")
                rate = std::atof(v);
            else if (a == "-s")
                held = std::atof(v);
            else if (a == "-e")
            {
                const bool bare = std::strchr(v, '=') == nullptr;
                if (bare ? !env.e[kEnvOutput].fromString(v) : !env.fromString(v))
                {
                    std::fprintf(stderr, "bad envelope: %s (\"out=u:g:t ...|curve1=<target>@u:g:t ...\")\n", v);
                    return 1;
                }
                envGiven = true;
            }
            else if (a == "-m")
                listen.fromString(v);
            else if (a == "-w")
            {
                std::vector<uint8_t> data;
                if (FILE* const f = std::fopen(v, "rb"))
                {
                    for (int c; (c = std::fgetc(f)) != EOF;)
                        data.push_back(static_cast<uint8_t>(c));
                    std::fclose(f);
                }
                std::string error;
                punch = PunchSample::decode(PunchSample::encodeWav(data.data(), data.size(), v, error).c_str());
                if (!punch)
                {
                    std::fprintf(stderr, "%s: %s\n", v, error.c_str());
                    return 1;
                }
                overrides.push_back({ kParamPunchSource, static_cast<float>(kPunchSample) });
            }
            else if (a == "-b" || a == "-g")
            {
                const char* const at = std::strchr(v, '@');
                events.push_back({ at ? std::atof(at + 1) : 0.0, a == "-b" ? 0 : 1, 0, std::atof(v) });
            }
            else if (a == "-a")
            {
                const char* const eq = std::strchr(v, '=');
                const char* const at = std::strchr(v, '@');
                const int id = eq ? thumpstenFindParam(std::string(v, eq).c_str()) : -1;
                if (id < 0)
                {
                    std::fprintf(stderr, "bad automation: %s (symbol=value@ms)\n", v);
                    return 1;
                }
                events.push_back({ at ? std::atof(at + 1) : 0.0, 2, id, std::atof(eq + 1) });
            }
            else
                factor = static_cast<unsigned>(std::atoi(v));
            continue;
        }
        const size_t eq = a.find('=');
        if (eq != std::string::npos)
        {
            const int id = thumpstenFindParam(a.substr(0, eq).c_str());
            if (id < 0)
            {
                std::fprintf(stderr, "unknown parameter: %s (render -l)\n", a.substr(0, eq).c_str());
                return 1;
            }
            const ThumpstenParamInfo& q = kThumpstenParams[id];
            const float v = std::strtof(a.c_str() + eq + 1, nullptr);
            // clipper=0: off, for the measurements only (doc/figures.py); the plugin has no such value
            const float low = id == kParamClipper ? static_cast<float>(kClipperOff) : q.min;
            overrides.push_back({ id, std::max(low, std::min(q.max, v)) });
            continue;
        }
        outPath = argv[i];
    }
    if (!outPath)
    {
        std::fprintf(stderr, "usage: render [-p PRESET] [-n NOTE] [-r RATE] [-f FACTOR] [-s HELD] "
                             "[-e ENVELOPE] [symbol=value ...] out.wav  |  render -l\n");
        return 1;
    }

    float p[kParamCount];
    thumpstenApplyPreset(preset, p);
    if (!envGiven)
        env.fromString(thumpstenPresetEnvelopes(preset));   // those of the preset (none: flat)
    for (const auto& o : overrides)
        p[o.first] = o.second;

    const auto t0 = std::chrono::steady_clock::now();
    const unsigned channels = KickVoice::stereo(p, punch.get(), listen.mask(), &env) ? 2 : 1;
    RenderedKick rk;
    if (held >= 0.0 || !events.empty())
    {
        p[kParamSustain] = held >= 0.0 ? 1.0f : 0.0f;
        renderKickAndTail(p, midiToHz(note), rate, rk, factor, &env, punch.get(), listen.mask());
        std::stable_sort(events.begin(), events.end(), [](const Event& x, const Event& y) { return x.ms < y.ms; });
        std::printf("tail live from %.1f ms\n", 1000.0 * (rk.tailStart - rk.tail.latency()) / rate);
    }
    std::vector<float> out;   // channels interleaved
    for (unsigned c = 0; c < channels; ++c)
    {
        std::vector<float> x;
        if (held < 0.0 && events.empty())
            renderKick(p, midiToHz(note), rate, x, true, factor, &env, punch.get(), listen.mask(),
                       channels == 1 ? 0 : c == 0 ? -1 : 1);
        else
            playHeld(rk, c == 1, p, events, held, rate, x);
        out.resize(channels * x.size());
        for (size_t i = 0; i < x.size(); ++i)
            out[channels * i + c] = x[i];
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();

    float peak = 0.0f;
    for (const float v : out)
        peak = std::max(peak, std::fabs(v));
    if (!writeWav(outPath, out, static_cast<unsigned>(rate), channels))
    {
        std::fprintf(stderr, "cannot write %s\n", outPath);
        return 1;
    }
    std::printf("%s: preset %s, note %g (%.2f Hz), %g Hz x%u, %.0f ms, %s, peak %.2f dBFS, render %.1f ms\n",
                outPath, kThumpstenPresets[preset].name, note, midiToHz(note) * std::pow(2.0, p[kParamTune] / 12.0),
                rate, factor ? factor : KickVoice::oversamplingFor(rate), out.size() / channels * 1000.0 / rate,
                channels == 1 ? "mono" : "stereo", 20.0 * std::log10(std::max(peak, 1e-9f)), ms);
    return 0;
}
