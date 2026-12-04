/*
 * Thumpsten - the engine and the player of the plugin, compiled to WebAssembly for the mobile version.
 *
 * Copyright (C) 2026 Thumpsten authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * No thread: KickPlayer::serviceWorker() is never called, every kick is computed while it plays (the same
 * samples as from the cache).  The page makes two instances: one plays (audio thread), one renders the
 * kick shown and exported (web worker).  Interface: numbers, C strings and float arrays in the memory.
 */
#include "KickLoop.hpp"
#include "KickPlayer.hpp"

using namespace thumpsten;

#define EXPORT(name) extern "C" __attribute__((export_name(#name)))

static const int kMaxFrames = 4096, kMaxEvents = 128;

// ---- settings and presets, for the page

EXPORT(param_count) int param_count() { return kParamCount; }
EXPORT(param_symbol) const char* param_symbol(const int i) { return kThumpstenParams[i].symbol; }
EXPORT(param_unit) const char* param_unit(const int i) { return kThumpstenParams[i].unit; }
EXPORT(param_min) float param_min(const int i) { return kThumpstenParams[i].min; }
EXPORT(param_max) float param_max(const int i) { return kThumpstenParams[i].max; }
EXPORT(param_def) float param_def(const int i) { return kThumpstenParams[i].def; }
EXPORT(param_integer) int param_integer(const int i) { return kThumpstenParams[i].integer; }
EXPORT(param_in_presets) int param_in_presets(const int i) { return thumpstenIsPresetParam(i); }

EXPORT(preset_count) int preset_count() { return kThumpstenPresetCount; }
EXPORT(preset_name) const char* preset_name(const int i) { return kThumpstenPresets[i].name; }
EXPORT(preset_value) float preset_value(const int i, const int param)
{
    float p[kParamCount];
    thumpstenApplyPreset(i, p);
    return p[param];
}

// ---- playing

static KickPlayer gPlayer;
static KickLoop gLoop;
static KickPlayer::Event gEvents[kMaxEvents];
static int gEventCount = 0, gLoopNote = -1;
static double gBpm = 150.0;
static float gOut[2][kMaxFrames];

EXPORT(start) void start(const double fs) { gPlayer.setRate(fs); gLoop.reset(); }
EXPORT(set_param) void set_param(const int i, const float v) { gPlayer.setParam(i, v); }
EXPORT(set_loop) void set_loop(const int note, const double bpm) { gLoopNote = note; gBpm = bpm; }

// velocity 0: note-off; heard from the next block
EXPORT(note) void note(const int n, const int velocity)
{
    if (gEventCount < kMaxEvents / 2)
        gEvents[gEventCount++] = { 0, velocity > 0 ? KickPlayer::kNoteOn : KickPlayer::kNoteOff,
                                   static_cast<uint8_t>(n), static_cast<uint8_t>(velocity) };
}

// the next samples (at most kMaxFrames), then in output(0), left, and output(1), right
EXPORT(process) void process(const int frames)
{
    const int n = gLoop.run(gLoopNote, gBpm, gPlayer.rate(), static_cast<uint32_t>(frames), -1.0, gEvents, gEventCount, kMaxEvents);
    gEventCount = 0;
    gPlayer.process(gEvents, n, gOut[0], static_cast<uint32_t>(frames), gOut[1]);
}

EXPORT(output) const float* output(const int channel) { return gOut[channel]; }

// ---- the kick shown and exported: settings written in values(), then render()

static float gValues[kParamCount];
static std::vector<float> gKick;

EXPORT(values) float* values() { return gValues; }
EXPORT(stereo) int stereo() { return KickVoice::stereo(gValues, nullptr, 0); }

// channel -1, 1: left, right of a stereo kick; 0: in mono.  Returns the number of samples, in kick()
EXPORT(render) int render(const int n, const double fs, const int channel)
{
    renderKick(gValues, midiToHz(n), fs, gKick, true, 0, nullptr, nullptr, 0, channel);
    return static_cast<int>(gKick.size());
}

EXPORT(kick) const float* kick() { return gKick.data(); }
EXPORT(frequency) double frequency(const int n, const double t) { return KickVoice::oscillatorFrequency(gValues, midiToHz(n), t); }
