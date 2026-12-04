/*
 * Thumpsten - parameters and factory presets shared by the engine, the plugin, the UI, the
 * tests and the tools.
 *
 * Copyright (C) 2026 Thumpsten authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef THUMPSTEN_PARAMS_HPP_INCLUDED
#define THUMPSTEN_PARAMS_HPP_INCLUDED

#include <cstring>

// All values in physical units (dB, Hz, ms, semitones, %).
enum ThumpstenParam {
    // click: short noise burst, band-passed, added after the distortion
    kParamClickLevel = 0,  // peak level of the click, dBFS (minimum = off)
    kParamClickDecay,      // decay time constant of the click, ms
    kParamClickTone,       // centre of its band-pass, Hz
    // pitch of the oscillator (a sine): start -> note (MIDI note + Tune)
    kParamTune,            // offset of the tail from the MIDI note, semitones
    kParamPitchStart,      // frequency at t = 0, Hz
    kParamPitchTime,       // time constant of the fall to the note, ms
    kParamPitchCurve,      // shape of the fall: 0 % exponential in Hz (fast), 100 % in octaves
    // amplitude of the oscillator, before the distortion
    kParamAttack,          // rise, ms (raised cosine)
    kParamHold,            // full level, ms
    kParamDecay,           // then exponential fall, time to -60 dB, ms
    kParamLength,          // length of the kick, ms
    kParamFade,            // fade-out at the end of the length, ms
    // distortion stage 1: shaper, then low cut, peak, high cut
    kParamShape1,          // 0 off, 1 soft (tanh), 2 hard clip, 3 fold (sine), 4 asymmetric
    kParamDrive1,          // gain into the shaper, dB
    kParamLowCut1,         // Hz (minimum = off)
    kParamPeakFreq1,       // Hz
    kParamPeakGain1,       // dB (0 = off)
    kParamPeakQ1,
    kParamHighCut1,        // Hz (maximum = off)
    // resonant sweep, between stage 1 and stage 2: a peak whose frequency falls from Start to End
    kParamSweepGain,       // dB (0 = off)
    kParamSweepStart,      // Hz
    kParamSweepEnd,        // Hz
    kParamSweepTime,       // time constant, ms
    kParamSweepQ,
    // distortion stage 2
    kParamShape2, kParamDrive2, kParamLowCut2, kParamPeakFreq2, kParamPeakGain2, kParamPeakQ2,
    kParamHighCut2,
    // distortion stage 3
    kParamShape3, kParamDrive3, kParamLowCut3, kParamPeakFreq3, kParamPeakGain3, kParamPeakQ3,
    kParamHighCut3,
    // output
    kParamOutLowCut,       // final high-pass (removes the DC of the asymmetric shaper), Hz
    kParamOutput,          // gain before the clipper, dB
    kParamClipper,         // to 0 dBFS: 0 off, 1 soft, 2 hard
    // punch: a second oscillator, independent of the note (no Tune, legato, glide nor bend), its
    // pitch falling fast from Punch start to Punch end; added at one of five points (Punch route)
    kParamPunchLevel,      // level of its envelope at the start, dB (minimum = off; its peak if Punch
                           //   decay is long against its period): before stage 1, against the body
                           //   sine (peak = 0 dB); after stage 3, dBFS (before Output, like the click);
                           //   before stages 2 and 3, against the output of the stage before
    kParamPunchWave,       // 0 sine, 1 triangle, 2 sample (a WAV file: PunchSample.hpp; start, end and
                           //   time without effect; no sample loaded: no punch)
    kParamPunchRoute,      // where it is added (ThumpstenRoute)
    kParamPunchStart,      // frequency at t = 0, Hz
    kParamPunchEnd,        // frequency it falls to, Hz
    kParamPunchTime,       // time constant of the fall (exponential in octaves), ms
    kParamPunchDecay,      // exponential fall of its level, time to -60 dB, ms (sample, maximum: none)
    kParamPunchTone,       // low-pass, 12 dB/octave, Hz (maximum = off)
    // playing
    kParamMode,            // 0 rendered: the kick is computed whole in advance, then replayed (note-off
                           // ignored, almost no CPU); 1 live: computed while it plays (sustain possible)
    kParamSustain,         // live only (0/1): past Hold, the tail stays at full level while the key is
                           // down; decay and the rest of the length start at the note-off
    kParamGlide,           // live, sustain only: pitch change of the tail while the key is held,
    kParamGlideTime,       //   semitones, reached Glide time (ms) after the start of the tail (linear
                           //   in semitones); stops at the note-off, stays there through the decay
    kParamRelease,         // live, sustain only: decay after the note-off of a held tail, time to
                           // -60 dB, ms; the rest of Length is stretched by Release / Decay
                           // (minimum = as Decay)
    kParamLegato,          // live only (0/1): a note played while another is held does not start a new
                           // kick: the tail moves to its pitch (last note priority, back to the
                           // previous held note when it is released)
    kParamPortamento,      // time of that move, ms (linear in semitones; 0: a jump)
    kParamBend,            // live only: pitch bend of the tail, semitones (smoothed, 5 ms), for
                           // automation; the head of the kick is pre-rendered, unbent
    // added after 1.0.0 (at the end: the hosts know the parameters by their rank)
    kParamPunchShift,      // sample of the punch: moved in time against the kick, ms (below 0: earlier, its
                           // start is cut; above 0: later)
    // sub: below Sub split, the body without distortion (dry) and the output of the stages (wet), each with
    // its gain; above it, the output of the stages (dry at its minimum, wet at 0 dB: no split)
    kParamSubDry,          // dB (minimum = off)
    kParamSubSplit,        // Hz
    kParamClickRoute,      // where the click is added (ThumpstenRoute)
    // modulation of the tail: the peak frequency of a stage moves up and down (a sine, from its centre at
    // the start of the tail); without effect if the stage is off or its peak gain 0
    kParamModTarget,       // stage, 0-2
    kParamModRate,         // Hz
    kParamModDepth,        // octaves, each way (0 = off)
    // stereo, before the clipper: the sound above Width above is spread, the lows stay in the centre
    kParamWidth,           // % (0 = off)
    kParamWidthAbove,      // Hz
    kParamClickStereo,     // 0/1: another noise on the right channel
    kParamSubWet,          // dB (minimum = off)
    kParamCount
};

// the plugin adds those that are not of the kick: the engine, the player and the presets ignore them
enum {
    kParamLevel = kParamCount,   // output: level, dBFS, peak with a fall
    kParamTempo,                 // BPM, of PLAY (a loop)
    kParamTempoHost,             // 0/1: the tempo of the host instead, when it gives one
    kParamHostTempo,             // output: tempo of the host, BPM (0: none)
    kParamLooping,               // output, 0/1: PLAY is on
    kParamTotal
};

static inline bool thumpstenIsOutputParam(const int i)
{
    return i == kParamLevel || i == kParamHostTempo || i == kParamLooping;
}

static const int kStageParamCount = kParamHighCut1 - kParamShape1 + 1;   // 7

// states of the plugin, saved with the project: used by the interface only, the inactive A / B
// set ("slot=<0|1>;env=<envelope>;other=<values>") and the note of the display, PLAY and EXPORT
// (MIDI number); used by the sound, the envelopes drawn by the user (output volume, wet of the
// stages: KickEnvelopes::toString, empty: flat) and the sample of the punch (PunchSample.hpp,
// empty: none); the elements muted or solo (Listening.hpp), not restored with the project; PLAY
// ("!<note>": starts, "!": stops), never saved
enum { kStateAB = 0, kStateNote, kStateEnvelopes, kStatePunch, kStateListen, kStateLoop, kStateCount };
static const char* const kStateKeys[kStateCount] = { "ab", "note", "envelopes", "punch", "listen", "loop" };

// settings of the sound, part of the presets (factory and user) and of the A / B sets; the
// others are the way of playing, kept when a preset is loaded
static inline bool thumpstenIsPresetParam(const int i)
{
    return i >= 0 && i < kParamCount && i != kParamMode && i != kParamSustain && i != kParamLegato
        && i != kParamPortamento && i != kParamBend;
}

enum ThumpstenPunchWave { kPunchSine = 0, kPunchTriangle, kPunchSampleWave, kPunchWaveCount };
// point where the punch or the click enters the chain; not in its order: 0 and 1 are those of 1.0.0
enum ThumpstenRoute
{
    kIntoStage1 = 0,   // into stage 1, with the body
    kIntoOutput,       // after stage 3
    kIntoStage2,       // into stage 2 (after the sweep)
    kIntoStage3,       // into stage 3
    kIntoClipper,      // into the clipper: after the low cut and the volume envelope (Output still applies)
    kRouteCount
};

static const char* const kPunchWaveNames[kPunchWaveCount] = { "Sine", "Triangle", "Sample" };
static const char* const kRouteNames[kRouteCount] = { "Stage 1", "Output", "Stage 2", "Stage 3", "Clipper" };

static const char* const kModTargetNames[3] = { "Stage 1", "Stage 2", "Stage 3" };

enum ThumpstenClipper { kClipperOff = 0, kClipperSoft, kClipperHard, kClipperCount };

static const char* const kClipperNames[kClipperCount] = { "Off", "Soft", "Hard" };

enum ThumpstenShape { kShapeOff = 0, kShapeSoft, kShapeHard, kShapeFold, kShapeAsym, kShapeCount };

static const char* const kShapeNames[kShapeCount] = { "Off", "Soft", "Hard", "Fold", "Asym" };

struct ThumpstenParamInfo {
    const char* symbol;   // stable identifier (host, presets, tools)
    const char* name;     // shown
    const char* unit;
    float min, max, def;
    bool integer;
};

static const ThumpstenParamInfo kThumpstenParams[kParamTotal] = {
    { "click_level",  "Click level",  "dB", -60.0f,     6.0f,   -12.0f, false },
    { "click_decay",  "Click decay",  "ms",   0.2f,    20.0f,     2.0f, false },
    { "click_tone",   "Click tone",   "Hz", 200.0f, 16000.0f,  4000.0f, false },
    { "tune",         "Tune",         "st", -24.0f,    24.0f,     0.0f, false },
    { "pitch_start",  "Pitch start",  "Hz", 100.0f, 10000.0f,  2500.0f, false },
    { "pitch_time",   "Pitch time",   "ms",   1.0f,   200.0f,    20.0f, false },
    { "pitch_curve",  "Pitch curve",  "%",    0.0f,   100.0f,    60.0f, false },
    { "attack",       "Attack",       "ms",   0.0f,   200.0f,     0.5f, false },
    { "hold",         "Hold",         "ms",   0.0f,  1000.0f,   150.0f, false },
    { "decay",        "Decay",        "ms",  10.0f,  3000.0f,   300.0f, false },
    { "length",       "Length",       "ms",  50.0f,  3000.0f,   450.0f, false },
    { "fade",         "Fade",         "ms",   1.0f,   100.0f,    10.0f, false },
    { "shape1",       "Shape 1",      "",     0.0f,     4.0f,     1.0f, true  },
    { "drive1",       "Drive 1",      "dB",   0.0f,    48.0f,    18.0f, false },
    { "low_cut1",     "Low cut 1",    "Hz",  10.0f,  1000.0f,    10.0f, false },
    { "peak_freq1",   "Peak freq 1",  "Hz",  40.0f, 10000.0f,   120.0f, false },
    { "peak_gain1",   "Peak gain 1",  "dB", -24.0f,    24.0f,     0.0f, false },
    { "peak_q1",      "Peak Q 1",     "",     0.3f,    10.0f,     1.0f, false },
    { "high_cut1",    "High cut 1",   "Hz", 500.0f, 20000.0f, 20000.0f, false },
    { "sweep_gain",   "Sweep gain",   "dB",   0.0f,    24.0f,     0.0f, false },
    { "sweep_start",  "Sweep start",  "Hz", 100.0f, 10000.0f,  3000.0f, false },
    { "sweep_end",    "Sweep end",    "Hz",  40.0f, 10000.0f,   300.0f, false },
    { "sweep_time",   "Sweep time",   "ms",   1.0f,  1000.0f,   100.0f, false },
    { "sweep_q",      "Sweep Q",      "",     0.5f,    20.0f,     5.0f, false },
    { "shape2",       "Shape 2",      "",     0.0f,     4.0f,     2.0f, true  },
    { "drive2",       "Drive 2",      "dB",   0.0f,    48.0f,     6.0f, false },
    { "low_cut2",     "Low cut 2",    "Hz",  10.0f,  1000.0f,    10.0f, false },
    { "peak_freq2",   "Peak freq 2",  "Hz",  40.0f, 10000.0f,  1500.0f, false },
    { "peak_gain2",   "Peak gain 2",  "dB", -24.0f,    24.0f,     0.0f, false },
    { "peak_q2",      "Peak Q 2",     "",     0.3f,    10.0f,     1.0f, false },
    { "high_cut2",    "High cut 2",   "Hz", 500.0f, 20000.0f, 20000.0f, false },
    { "shape3",       "Shape 3",      "",     0.0f,     4.0f,     0.0f, true  },
    { "drive3",       "Drive 3",      "dB",   0.0f,    48.0f,     0.0f, false },
    { "low_cut3",     "Low cut 3",    "Hz",  10.0f,  1000.0f,    10.0f, false },
    { "peak_freq3",   "Peak freq 3",  "Hz",  40.0f, 10000.0f,  3000.0f, false },
    { "peak_gain3",   "Peak gain 3",  "dB", -24.0f,    24.0f,     0.0f, false },
    { "peak_q3",      "Peak Q 3",     "",     0.3f,    10.0f,     1.0f, false },
    { "high_cut3",    "High cut 3",   "Hz", 500.0f, 20000.0f, 20000.0f, false },
    { "out_low_cut",  "Out low cut",  "Hz",  10.0f,   200.0f,    25.0f, false },
    { "output",       "Output",       "dB", -24.0f,    12.0f,     0.0f, false },
    { "clipper",      "Clipper",      "",     0.0f,     2.0f,     1.0f, true  },
    { "punch_level",  "Punch level",  "dB", -60.0f,     6.0f,   -60.0f, false },
    { "punch_wave",   "Punch wave",   "",     0.0f,     2.0f,     0.0f, true  },
    { "punch_route",  "Punch route",  "",     0.0f,     4.0f,     0.0f, true  },
    { "punch_start",  "Punch start",  "Hz",  50.0f, 10000.0f,  2000.0f, false },
    { "punch_end",    "Punch end",    "Hz",  20.0f,  2000.0f,   150.0f, false },
    { "punch_time",   "Punch time",   "ms",   0.5f,   100.0f,     6.0f, false },
    { "punch_decay",  "Punch decay",  "ms",   5.0f,   500.0f,    40.0f, false },
    { "punch_tone",   "Punch tone",   "Hz", 200.0f, 20000.0f, 20000.0f, false },
    { "mode",         "Mode",         "",     0.0f,     1.0f,     0.0f, true  },
    { "sustain",      "Sustain",      "",     0.0f,     1.0f,     0.0f, true  },
    { "glide",        "Glide",        "st", -24.0f,    12.0f,     0.0f, false },
    { "glide_time",   "Glide time",   "ms",  10.0f,  5000.0f,   500.0f, false },
    { "release",      "Release",      "ms",  10.0f,  3000.0f,    10.0f, false },
    { "legato",       "Legato",       "",     0.0f,     1.0f,     0.0f, true  },
    { "portamento",   "Portamento",   "ms",   0.0f,  1000.0f,    60.0f, false },
    { "bend",         "Bend",         "st", -24.0f,    24.0f,     0.0f, false },
    { "punch_shift",  "Punch shift",  "ms", -100.0f,  100.0f,    0.0f, false },
    { "sub_dry",      "Sub dry",      "dB", -60.0f,    12.0f,   -60.0f, false },
    { "sub_split",    "Sub split",    "Hz", 30.0f,    600.0f,   120.0f, false },
    { "click_route",  "Click route",  "",     0.0f,     4.0f,     1.0f, true  },
    { "mod_target",   "Mod target",   "",     0.0f,     2.0f,     0.0f, true  },
    { "mod_rate",     "Mod rate",     "Hz",   0.1f,    20.0f,     2.0f, false },
    { "mod_depth",    "Mod depth",    "oct",  0.0f,     3.0f,     0.0f, false },
    { "width",        "Width",        "%",    0.0f,   100.0f,     0.0f, false },
    { "width_above",  "Width above",  "Hz", 100.0f,  2000.0f,   300.0f, false },
    { "click_stereo", "Click stereo", "",     0.0f,     1.0f,     0.0f, true  },
    { "sub_wet",      "Sub wet",      "dB", -60.0f,    12.0f,     0.0f, false },
    // not of the kick
    { "level",        "Output level", "dB", -60.0f,     6.0f,   -60.0f, false },
    { "tempo",        "Tempo",        "BPM", 40.0f,   400.0f,   150.0f, false },
    { "tempo_host",   "Tempo of the host", "", 0.0f,    1.0f,     1.0f, true  },
    { "host_tempo",   "Host tempo",   "BPM",  0.0f,  1000.0f,     0.0f, false },
    { "looping",      "Looping",      "",     0.0f,     1.0f,     0.0f, true  },
};

enum ThumpstenMode { kModeRendered = 0, kModeLive };

static inline void thumpstenDefaults(float* const p)
{
    for (int i = 0; i < kParamCount; ++i)
        p[i] = kThumpstenParams[i].def;
}

static inline int thumpstenFindParam(const char* const symbol)
{
    for (int i = 0; i < kParamCount; ++i)
        if (std::strcmp(kThumpstenParams[i].symbol, symbol) == 0)
            return i;
    return -1;
}

// ------------------------------------------------------------------------------------------------
// Factory presets: defaults + the settings given.  Set from recipes and measures, NOT by ear yet.

struct ThumpstenSetting { int param; float value; };

struct ThumpstenPreset {
    const char* name;
    ThumpstenSetting settings[32];   // terminated by { -1, 0 }
};

static const ThumpstenPreset kThumpstenPresets[] = {
    { "Default", { { -1, 0 } } },
    // clean pitched tail, marked tok, two soft stages, mids scooped
    { "Euphoric", {
        { kParamPitchStart, 2500 }, { kParamPitchTime, 18 }, { kParamPitchCurve, 85 }, { kParamGlide, -1 },
        { kParamHold, 160 }, { kParamDecay, 300 }, { kParamLength, 450 },
        { kParamShape1, kShapeSoft }, { kParamDrive1, 18 }, { kParamPeakFreq1, 110 },
        { kParamPeakGain1, 4 }, { kParamPeakQ1, 1 },
        { kParamShape2, kShapeSoft }, { kParamDrive2, 9 }, { kParamPeakFreq2, 1200 },
        { kParamPeakGain2, -6 }, { kParamPeakQ2, 1.2f }, { kParamHighCut2, 12000 },
        { -1, 0 } } },
    // hard clipping, resonant sweep, fold: harsher tail
    { "Raw", {
        { kParamPitchStart, 3000 }, { kParamPitchTime, 14 }, { kParamGlide, -3 },
        { kParamHold, 180 }, { kParamDecay, 280 }, { kParamLength, 470 },
        { kParamShape1, kShapeHard }, { kParamDrive1, 24 }, { kParamPeakFreq1, 700 },
        { kParamPeakGain1, 6 }, { kParamPeakQ1, 2 },
        { kParamSweepGain, 12 }, { kParamSweepStart, 4000 }, { kParamSweepEnd, 400 },
        { kParamSweepTime, 80 }, { kParamSweepQ, 6 },
        { kParamShape2, kShapeFold }, { kParamDrive2, 12 },
        { kParamShape3, kShapeHard }, { kParamDrive3, 6 }, { kParamHighCut3, 10000 },
        { -1, 0 } } },
    // gabber: one very hot soft stage, a bright hard one, shorter
    { "Hardcore", {
        { kParamPitchStart, 1200 }, { kParamPitchTime, 35 }, { kParamPitchCurve, 40 },
        { kParamHold, 80 }, { kParamDecay, 220 }, { kParamLength, 350 },
        { kParamShape1, kShapeSoft }, { kParamDrive1, 30 },
        { kParamShape2, kShapeHard }, { kParamDrive2, 12 }, { kParamPeakFreq2, 2500 },
        { kParamPeakGain2, 4 },
        { -1, 0 } } },
    // short, punchy, little tail
    { "Tok", {
        { kParamClickLevel, -8 }, { kParamPitchStart, 4000 }, { kParamPitchTime, 8 },
        { kParamHold, 30 }, { kParamDecay, 120 }, { kParamLength, 250 },
        { kParamShape1, kShapeSoft }, { kParamDrive1, 12 },
        { kParamShape2, kShapeOff },
        { -1, 0 } } },
    // almost clean sine kick
    { "Clean sub", {
        { kParamClickLevel, -60 }, { kParamPitchStart, 800 }, { kParamPitchTime, 30 },
        { kParamHold, 100 }, { kParamDecay, 400 }, { kParamLength, 500 },
        { kParamShape1, kShapeSoft }, { kParamDrive1, 3 },
        { kParamShape2, kShapeOff },
        { -1, 0 } } },
    // the next two: settings fitted to the spectrogram of hardstyle kicks (LISEZMOI.md, "Pour reprendre");
    // long, almost pure low tail under a layer of saturated mids
    { "Deep", {
        { kParamPitchStart, 240 }, { kParamPitchTime, 33 }, { kParamPitchCurve, 58 },
        { kParamHold, 210 }, { kParamDecay, 520 }, { kParamLength, 860 },
        { kParamShape1, kShapeHard }, { kParamDrive1, 38 }, { kParamLowCut1, 16 }, { kParamPeakFreq1, 210 },
        { kParamPeakGain1, -24 }, { kParamPeakQ1, 0.61f },
        { kParamSweepGain, 13 }, { kParamSweepStart, 6200 }, { kParamSweepEnd, 10000 }, { kParamSweepQ, 1.4f },
        { kParamShape2, kShapeAsym }, { kParamDrive2, 2.3f }, { kParamLowCut2, 17 }, { kParamPeakFreq2, 510 },
        { kParamPeakGain2, 11 },
        { kParamShape3, kShapeSoft }, { kParamDrive3, 3.1f }, { kParamOutput, 1.2f },
        { -1, 0 } } },
    { "Crunch", {
        { kParamClickLevel, -3.4f }, { kParamPitchStart, 250 }, { kParamPitchTime, 45 }, { kParamPitchCurve, 82 },
        { kParamDecay, 570 }, { kParamLength, 1000 },
        { kParamShape1, kShapeSoft }, { kParamDrive1, 35 }, { kParamPeakFreq1, 160 }, { kParamPeakGain1, -11 },
        { kParamPeakQ1, 1.3f }, { kParamHighCut1, 1400 },
        { kParamShape2, kShapeAsym }, { kParamDrive2, 13 }, { kParamLowCut2, 12 }, { kParamPeakFreq2, 180 },
        { kParamPeakGain2, -18 }, { kParamPeakQ2, 0.39f },
        { kParamShape3, kShapeAsym }, { kParamDrive3, 11 }, { kParamLowCut3, 65 }, { kParamPeakFreq3, 8300 },
        { kParamPeakGain3, 13 }, { kParamOutput, 3.6f },
        { -1, 0 } } },
    // fitted the same way to the kick of a 2014 hardstyle track (E1, 150 BPM): a tok near 700 Hz, then a
    // fully driven low tail that lasts the whole beat
    { "HardBass2014", {
        { kParamClickLevel, 5.9f }, { kParamPitchStart, 1700 }, { kParamPitchTime, 29 },
        { kParamPitchCurve, 95 }, { kParamAttack, 6.5f }, { kParamHold, 110 }, { kParamDecay, 1100 },
        { kParamLength, 450 }, { kParamFade, 40 }, { kParamDrive1, 23.2f }, { kParamLowCut1, 94 },
        { kParamPeakFreq1, 600 }, { kParamPeakGain1, 22.1f }, { kParamPeakQ1, 2.4f },
        { kParamSweepGain, 14.9f }, { kParamSweepStart, 100 }, { kParamSweepEnd, 82 },
        { kParamSweepTime, 4.5f }, { kParamSweepQ, 20 }, { kParamDrive2, 0 }, { kParamPeakFreq2, 270 },
        { kParamPeakGain2, -18.4f }, { kParamPeakQ2, 2.1f }, { kParamShape3, kShapeAsym },
        { kParamDrive3, 38.6f }, { kParamPeakFreq3, 1800 }, { kParamPeakGain3, -13.4f },
        { kParamPeakQ3, 0.61f }, { kParamOutput, -3.4f }, { kParamPunchLevel, -9.4f },
        { kParamPunchStart, 190 },
        { -1, 0 } } },
};

static const int kThumpstenPresetCount = sizeof(kThumpstenPresets) / sizeof(kThumpstenPresets[0]);

static inline void thumpstenApplyPreset(const int index, float* const p)
{
    thumpstenDefaults(p);
    for (const ThumpstenSetting* s = kThumpstenPresets[index].settings; s->param >= 0; ++s)
        p[s->param] = s->value;
}

#endif
