/*
 * Thumpsten - cost of a voice: time to compute each factory preset (the rendered mode computes
 * it once per change; the live mode while it plays, in % of one core).  Median of 7 runs.
 *
 * Copyright (C) 2026 Thumpsten authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KickEngine.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>

using namespace thumpsten;

int main()
{
    float p[kParamCount];
    std::vector<float> out;
    std::printf("%-12s %7s %9s %9s %9s\n", "preset", "rate", "length", "compute", "live CPU");
    for (const double fs : { 48000.0, 96000.0 })
        for (int pr = 0; pr < kThumpstenPresetCount; ++pr)
        {
            thumpstenApplyPreset(pr, p);
            double t[7];
            for (double& v : t)
            {
                const auto t0 = std::chrono::steady_clock::now();
                renderKick(p, midiToHz(29.0), fs, out, false);
                v = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            }
            std::sort(t, t + 7);
            const double len = out.size() * 1000.0 / fs;
            std::printf("%-12s %7.0f %6.0f ms %6.1f ms %8.1f %%\n", kThumpstenPresets[pr].name, fs, len, t[3],
                        100.0 * t[3] / len);
        }
    return 0;
}
