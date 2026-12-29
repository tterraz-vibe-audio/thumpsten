/*
 * Thumpsten - tests of the presets saved by the user.
 * Run with HOME / XDG_CONFIG_HOME (Linux) or APPDATA (Windows) pointing to an empty folder.
 *
 * Copyright (C) 2026 Thumpsten authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "ThumpstenUserPresets.hpp"

#include <clocale>
#include <cstdio>

using namespace ThumpstenUserPresets;

static int failures = 0;

static void check(const bool ok, const char* const what)
{
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        ++failures;
}

// the settings of the way of playing are not saved
static bool sameValues(const float* const a, const float* const b)
{
    for (int i = 0; i < kParamCount; ++i)
        if (thumpstenIsPresetParam(i) && a[i] != b[i])
            return false;
    return true;
}

int main()
{
    // a host may set a locale with a decimal comma: the files must not depend on it
    const bool comma = std::setlocale(LC_ALL, "fr_FR.UTF-8") != nullptr;
    std::printf("locale with a decimal comma: %s\n", comma ? "yes" : "not available");

    check(list().empty(), "no preset at first");

    check(validName("My kick 2"), "valid name");
    check(!validName("") && !validName(" lead") && !validName("lead ") && !validName("lead."),
          "empty name, leading or trailing space or dot refused");
    check(!validName("a/b") && !validName("a:b") && !validName("a?") && !validName("tab\tname"),
          "forbidden characters refused");
    check(!validName("CON") && !validName("com1") && !validName("nul.txt") && validName("Console"),
          "reserved Windows names refused");
    check(!validName("abcdefghijklmnopqrstuvwxy"), "name longer than 24 characters refused");
    float d[kParamCount];
    thumpstenDefaults(d);
    check(!save("Kick", d) && !save("hihat", d) && !save("euphoric", d), "factory names refused");

    // every parameter away from its default, odd values
    float a[kParamCount], b[kParamCount];
    for (int i = 0; i < kParamCount; ++i)
    {
        const ThumpstenParamInfo& q = kThumpstenParams[i];
        a[i] = q.min + (q.max - q.min) * std::fmod(0.123457f + 0.031f * i, 1.0f);
        if (q.integer)
            a[i] = std::round(a[i]);
        b[i] = q.min;   // the other end
    }
    check(save("Bright", a), "save (all the parameters)");
    float r[kParamCount] = { 0 };
    check(load("Bright", r) && sameValues(a, r), "read back exactly");
    bool playing = true;
    for (int i = 0; i < kParamCount; ++i)
        if (!thumpstenIsPresetParam(i))
            playing = playing && r[i] == kThumpstenParams[i].def;
    check(playing, "the way of playing is not saved (defaults read)");

    check(save("aggressive", b) && save("Calm", d), "save two more");
    const std::vector<std::string> names = list();
    check(names.size() == 3 && names[0] == "aggressive" && names[1] == "Bright" && names[2] == "Calm",
          "list sorted without case");

    check(save("bright", b) && list().size() == 3 && list()[1] == "bright" && load("bright", r)
          && sameValues(b, r), "same name with another case replaces the preset");

    check(erase("Calm") && list().size() == 2 && !load("Calm", r), "delete");

    // volume envelope: saved when not flat, read back to the bit; absent: flat
    {
        a[kParamModDepth] = a[kParamModTarget] = 0.0f;   // the former modulation is converted, tested below
        thumpsten::KickEnvelopes e, back;
        e.e[thumpsten::kEnvBody].insert(0.6f, 0.75f);
        e.e[thumpsten::kEnvOutput].insert(0.3f, 0.25f);
        e.e[thumpsten::kEnvOutput].t[0] = -0.4f;
        e.e[thumpsten::kEnvOutput].g[2] = 0.0f;
        e.attach(thumpstenTargetSlot(kParamDrive3), thumpsten::kEnvCurve1 + 2, 3.5f, 1.25f);
        e.attach(thumpstenTargetSlot(kParamHighCut1), thumpsten::kEnvCurve1 + 2);
        e.e[thumpsten::kEnvCurve1 + 2].g[1] = 0.0f;
        back.e[thumpsten::kEnvCurve1].insert(0.5f, 0.5f);
        check(save("Shaped", a, e) && load("Shaped", r, &back) && back == e && sameValues(a, r),
              "envelope read back exactly");
        check(load("bright", r, &back) && back.flat(), "no envelope saved: flat");
        check(erase("Shaped"), "delete the preset with an envelope");
    }
    // sample of the punch: a long line, read back; absent: empty
    {
        std::string text = "PWAV1 48000 " + std::string(38400, 'A') + " a=b;other=1.wav", back = "x";
        check(save("Sampled", a, thumpsten::KickEnvelopes(), text) && load("Sampled", r, nullptr, &back)
              && back == text && sameValues(a, r), "sample of the punch read back exactly");
        check(load("bright", r, nullptr, &back) && back.empty(), "no sample saved: none");
        check(erase("Sampled"), "delete the preset with a sample");
    }
    {
        // the clipper is always on: OFF (until 1.3.0) is read as HARD, SOFT and HARD as they are
        float old[kParamCount];
        std::copy(a, a + kParamCount, old);
        bool good = true;
        for (const int c : { kClipperOff, kClipperSoft, kClipperHard })
        {
            old[kParamClipper] = static_cast<float>(c);
            good = good && save("Old", old) && load("Old", r) && r[kParamClipper] == (c == kClipperSoft ? 1.0f : 2.0f);
        }
        check(good && erase("Old"), "clipper: OFF read as HARD");
        float p[kParamCount];
        for (int i = 0; i < kThumpstenPresetCount; ++i)
        {
            thumpstenApplyPreset(i, p);
            check(p[kParamClipper] >= kClipperSoft, "factory preset: clipper on");
        }
    }
    {
        // until 1.3.0, MOD moved bell 1 of a stage: read as this frequency attached to MOD
        float old[kParamCount];
        thumpstenApplyPreset(2, old);
        old[kParamModDepth] = 1.0f;
        old[kParamModTarget] = 1.0f;
        old[kParamPeakFreq2] = 500.0f;
        thumpsten::KickEnvelopes back;
        check(save("Old", old) && load("Old", r, &back) && r[kParamModDepth] == 0.0f && r[kParamModAmount] == 100.0f, "former MOD read");
        const thumpsten::CurveLink& l = back.link[thumpstenTargetSlot(kParamPeakFreq2)];
        check(l.curve == thumpsten::kEnvMod && std::fabs(l.low - 250.0f) < 0.01f && std::fabs(l.high - 1000.0f) < 0.01f, "former MOD attached");
        check(erase("Old"), "delete");
    }
    check(!erase("Calm"), "delete a missing preset fails");

    // hand-written file: missing keys take the default, unknown lines are ignored, values are
    // clamped, CRLF ends of line, the way of playing ignored
    std::FILE* const f = openPreset("Hand", true);
    check(f != nullptr, "open for writing");
    if (f != nullptr)
    {
        std::fputs("# comment\r\nvolume=11\r\ndrive1=99\r\nhold=40.5\r\nlength=x\r\nmode=1\r\n", f);
        std::fclose(f);
    }
    bool ok = load("Hand", r) && r[kParamDrive1] == 48.0f && r[kParamHold] == 40.5f;
    for (int i = 0; i < kParamCount; ++i)
        if (i != kParamDrive1 && i != kParamHold)
            ok = ok && r[i] == kThumpstenParams[i].def;
    check(ok, "missing keys: default, unknown lines ignored, clamped, mode ignored");

    // written before 1.2.0 (no punch_source): punch_wave 2 was the sample; with punch_source, 2 is the saw
    for (const bool old : { true, false })
    {
        std::FILE* const h = openPreset("Old", true);
        if (h != nullptr)
        {
            std::fputs(old ? "punch_wave=2\n" : "punch_source=0\npunch_wave=2\n", h);
            std::fclose(h);
        }
        const bool read = load("Old", r);
        check(read && (old ? r[kParamPunchSource] == kPunchSample && r[kParamPunchWave] == kWaveSine
                           : r[kParamPunchSource] == kPunchOscillator && r[kParamPunchWave] == kWaveSaw),
              old ? "before 1.2.0: punch_wave 2 read as the sample" : "punch_wave 2 with punch_source: the saw");
        check(erase("Old"), "delete the old preset");
    }

    // files that are not presets are not listed
#ifdef _WIN32
    std::FILE* const g = _wfopen((folder() + L"\\notes.txt").c_str(), L"wb");
#else
    std::FILE* const g = std::fopen((folder() + "/notes.txt").c_str(), "wb");
#endif
    if (g != nullptr)
        std::fclose(g);
    check(list().size() == 3, "other files ignored");

    std::printf("%s\n", failures == 0 ? "all user preset tests passed" : "USER PRESET TESTS FAILED");
    return failures == 0 ? 0 : 1;
}
