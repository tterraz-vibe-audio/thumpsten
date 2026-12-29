/*
 * Thumpsten - parameters and factory presets shared by the engine, the plugin, the UI, the
 * tests and the tools.
 *
 * Copyright (C) 2026 Thumpsten authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef THUMPSTEN_PARAMS_HPP_INCLUDED
#define THUMPSTEN_PARAMS_HPP_INCLUDED

#include <cmath>
#include <cstring>

// All values in physical units (dB, Hz, ms, semitones, %).
enum ThumpstenParam {
    // click: short noise burst, band-passed, added after the distortion
    kParamClickLevel = 0,  // peak level of the click, dBFS (minimum = off)
    kParamClickDecay,      // decay time constant of the click, ms
    kParamClickTone,       // centre of its band-pass, Hz
    // the oscillator: its wave, its pitch falling from start to the note (MIDI note + Tune)
    kParamWave,            // 0 sine, 1 triangle, 2 saw, 3 square, continuous: a crossfade of the two neighbours
                           //   (all start at 0 upwards, fundamental in phase; saw and square band-limited)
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
    kParamClipper,         // to 0 dBFS, always on: 1 soft, 2 hard (0, off: the engine alone, for the measurements)
    // punch: a second oscillator, independent of the note (no Tune, legato, glide nor bend), its
    // pitch falling fast from Punch start to Punch end; added at one of five points (Punch route)
    kParamPunchLevel,      // level of its envelope at the start, dB (minimum = off; its peak if Punch
                           //   decay is long against its period): before stage 1, against the body
                           //   sine (peak = 0 dB); after stage 3, dBFS (before Output, like the click);
                           //   before stages 2 and 3, against the output of the stage before
    kParamPunchSource,     // 0 its oscillator, 1 a sample (a WAV file: PunchSample.hpp; wave, start, end and
                           //   time without effect; no sample loaded: no punch)
    kParamPunchWave,       // of the oscillator: 0 sine, 1 triangle, 2 saw, 3 square (ThumpstenWave), 4 white noise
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
    kParamModTarget,       // until 1.3.0, still played: stage (0-2) whose bell 1 is modulated by Mod depth
    kParamModRate,         // Hz, of the settings attached to MOD (KickEnvelopes) and of Mod depth
    kParamModDepth,        // until 1.3.0, still played: octaves, each way (0 = off); no knob any more
    // stereo, before the clipper: the sound above Width above is spread, the lows stay in the centre
    kParamWidth,           // % (0 = off)
    kParamWidthAbove,      // Hz
    kParamClickStereo,     // 0/1: another noise on the right channel
    kParamSubWet,          // dB (minimum = off)
    // equalizer of the stages: three more bells after the peak of each stage (bell 1), kBellParams each
    // (frequency, Hz; gain, dB, 0 = off; Q), stage by stage: thumpstenBellParam()
    kParamBells,
    kParamBellsLast = kParamBells + 26,
    // equalizer of a stage (cuts and bells): 0 after its shaper, 1 before its drive
    kParamEqPre1, kParamEqPre2, kParamEqPre3,
    kParamModAmount,       // %, part of the way from the middle to the bottom and the top of each setting attached to MOD
    kParamPunchTrack,      // 0/1: Start and End of the punch follow the note (as set at kPunchTrackNote)
    kParamCount
};

static const int kStageCount = 3;
static const int kPunchTrackNote = 29;   // F1: the note at which a punch that follows the note is as set
static const int kExtraBells = 3;    // bells 2 to 4 of a stage
static const int kBellParams = 3;    // frequency, gain, Q

// frequency of a bell added to a stage (bell: 0 to kExtraBells - 1); its gain and its Q follow
static inline int thumpstenBellParam(const int stage, const int bell)
{
    return kParamBells + (stage * kExtraBells + bell) * kBellParams;
}

static_assert(kParamBellsLast - kParamBells + 1 == kStageCount * kExtraBells * kBellParams, "one value per bell setting");

// the plugin adds those that are not of the kick: the engine, the player and the presets ignore them
enum {
    kParamLevel = kParamCount,   // output: level, dBFS, peak with a fall
    kParamTempo,                 // BPM, of PLAY (a loop), when the host gives none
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

// waves of the oscillators (the body: the nodes of its Wave; the punch: its Punch wave)
enum ThumpstenWave { kWaveSine = 0, kWaveTriangle, kWaveSaw, kWaveSquare, kWaveCount };
enum ThumpstenPunchSource { kPunchOscillator = 0, kPunchSample, kPunchSourceCount };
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

static const char* const kWaveNames[kWaveCount] = { "Sine", "Triangle", "Saw", "Square" };
// the punch: the waves, and white noise (no pitch: Punch start, end and time unused)
static const int kPunchNoise = kWaveCount;
static const int kPunchWaveCount = kWaveCount + 1;
static const char* const kPunchWaveNames[kPunchWaveCount] = { "Sine", "Triangle", "Saw", "Square", "Noise" };
static const char* const kPunchSourceNames[kPunchSourceCount] = { "Oscillator", "Sample" };
static const char* const kRouteNames[kRouteCount] = { "Stage 1", "Output", "Stage 2", "Stage 3", "Clipper" };

static const char* const kEqPreNames[2] = { "Post", "Pre" };

static const char* const kModTargetNames[3] = { "Stage 1", "Stage 2", "Stage 3" };

enum ThumpstenClipper { kClipperOff = 0, kClipperSoft, kClipperHard, kClipperCount };

static const char* const kClipperNames[kClipperCount - kClipperSoft] = { "Soft", "Hard" };   // from kClipperSoft

enum ThumpstenShape { kShapeOff = 0, kShapeSoft, kShapeHard, kShapeFold, kShapeAsym, kShapeCount };

static const char* const kShapeNames[kShapeCount] = { "Off", "Soft", "Hard", "Fold", "Asym" };

struct ThumpstenParamInfo {
    const char* symbol;   // stable identifier (host, presets, tools)
    const char* name;     // shown
    const char* unit;
    float min, max, def;
    bool integer;
};

#define BELL(stage, bell, frequency)                                                                              \
    { "eq" stage "_freq" bell, "EQ " stage " bell " bell " freq", "Hz",  20.0f, 20000.0f, frequency, false },     \
    { "eq" stage "_gain" bell, "EQ " stage " bell " bell " gain", "dB", -24.0f,    24.0f,      0.0f, false },     \
    { "eq" stage "_q" bell,    "EQ " stage " bell " bell " Q",    "",     0.3f,    10.0f,      1.0f, false }
#define BELLS(stage) BELL(stage, "2", 200.0f), BELL(stage, "3", 800.0f), BELL(stage, "4", 5000.0f)

static const ThumpstenParamInfo kThumpstenParams[kParamTotal] = {
    { "click_level",  "Click level",  "dB", -60.0f,     6.0f,   -12.0f, false },
    { "click_decay",  "Click decay",  "ms",   0.2f,    20.0f,     2.0f, false },
    { "click_tone",   "Click tone",   "Hz", 200.0f, 16000.0f,  4000.0f, false },
    { "wave",         "Wave",         "",     0.0f,     3.0f,     0.0f, false },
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
    { "clipper",      "Clipper",      "",     1.0f,     2.0f,     1.0f, true  },
    { "punch_level",  "Punch level",  "dB", -60.0f,     6.0f,   -60.0f, false },
    { "punch_source", "Punch source", "",     0.0f,     1.0f,     0.0f, true  },
    { "punch_wave",   "Punch wave",   "",     0.0f,     4.0f,     0.0f, true  },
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
    { "mod_target",   "Mod target (old)", "",     0.0f,     2.0f,     0.0f, true  },
    { "mod_rate",     "Mod rate",     "Hz",   0.1f,    20.0f,     2.0f, false },
    { "mod_depth",    "Mod depth (old)", "oct",  0.0f,     3.0f,     0.0f, false },
    { "width",        "Width",        "%",    0.0f,   100.0f,     0.0f, false },
    { "width_above",  "Width above",  "Hz", 100.0f,  2000.0f,   300.0f, false },
    { "click_stereo", "Click stereo", "",     0.0f,     1.0f,     0.0f, true  },
    { "sub_wet",      "Sub wet",      "dB", -60.0f,    12.0f,     0.0f, false },
    BELLS("1"), BELLS("2"), BELLS("3"),
    { "eq1_pre",      "EQ 1 position", "",    0.0f,     1.0f,     0.0f, true  },
    { "eq2_pre",      "EQ 2 position", "",    0.0f,     1.0f,     0.0f, true  },
    { "eq3_pre",      "EQ 3 position", "",    0.0f,     1.0f,     0.0f, true  },
    { "mod_amount",   "Mod depth",    "%",    0.0f,   100.0f,   100.0f, false },
    { "punch_track",  "Punch follows note", "", 0.0f,     1.0f,     0.0f, true  },
    // not of the kick
    { "level",        "Output level", "dB", -60.0f,     6.0f,   -60.0f, false },
    { "tempo",        "Tempo",        "BPM", 40.0f,   400.0f,   150.0f, false },
    { "host_tempo",   "Host tempo",   "BPM",  0.0f,  1000.0f,     0.0f, false },
    { "looping",      "Looping",      "",     0.0f,     1.0f,     0.0f, true  },
};

// a value read from a project or a preset, within the range of its parameter.  Until 1.3.0 the clipper had an OFF (0):
// read as HARD, the same samples as long as the kick stays within 0 dBFS
static inline float thumpstenAccept(const int i, const float v)
{
    if (i == kParamClipper && v < 0.5f)
        return static_cast<float>(kClipperHard);
    const ThumpstenParamInfo& q = kThumpstenParams[i];
    return v < q.min ? q.min : v > q.max ? q.max : v;
}

#undef BELLS
#undef BELL

enum ThumpstenMode { kModeRendered = 0, kModeLive };

// ------------------------------------------------------------------------------------------------
// Targets of the free curves drawn on the kick (UserEnvelope.hpp): the dry/wet of a stage (no knob of its
// own), a parameter of a stage (its drive and all its equalizer), or one of kOtherTargets: the settings of the rest
// of the kick that make sense while it plays (not the times, the selectors, nor the click, over in a few ms)
enum { kTargetNone = -1, kTargetWet = kParamTotal };   // kTargetWet + stage
static const int kStageTargets = 7 + kExtraBells * kBellParams;
static const int kStageSlots = kStageCount * kStageTargets;
static const int kOtherTargetCount = 16;
static const int kTargetSlots = kStageSlots + kOtherTargetCount;

static inline bool thumpstenTargetIsWet(const int target) { return target >= kTargetWet && target < kTargetWet + kStageCount; }

// target of a slot, 0 to kTargetSlots - 1, stage by stage: wet, drive, low cut, peak (frequency, gain, Q), the other
// bells, high cut; then the others
static inline int thumpstenTarget(const int slot)
{
    static const int drive[kStageCount] = { kParamDrive1, kParamDrive2, kParamDrive3 };
    static const int others[kOtherTargetCount] = {
        kParamWave, kParamTune, kParamPunchLevel, kParamPunchTone, kParamSweepGain, kParamSweepEnd, kParamSweepQ,
        kParamSubDry, kParamSubWet, kParamSubSplit, kParamModAmount, kParamModRate,
        kParamOutLowCut, kParamOutput, kParamWidth, kParamWidthAbove };
    if (slot >= kStageSlots)
        return others[slot - kStageSlots];
    const int stage = slot / kStageTargets, i = slot % kStageTargets;
    return i == 0 ? kTargetWet + stage : i <= 5 ? drive[stage] + i - 1
         : i == kStageTargets - 1 ? drive[stage] + 5 : thumpstenBellParam(stage, 0) + i - 6;
}

// slot of a target, -1: not a target
static inline int thumpstenTargetSlot(const int target)
{
    for (int k = 0; k < kTargetSlots; ++k)
        if (thumpstenTarget(k) == target)
            return k;
    return -1;
}

// in the texts (state, presets)
static inline const char* thumpstenTargetSymbol(const int target)
{
    static const char* const wet[kStageCount] = { "wet1", "wet2", "wet3" };
    return thumpstenTargetIsWet(target) ? wet[target - kTargetWet] : kThumpstenParams[target].symbol;
}

static inline float thumpstenTargetMin(const int target) { return thumpstenTargetIsWet(target) ? 0.0f : kThumpstenParams[target].min; }
static inline float thumpstenTargetMax(const int target) { return thumpstenTargetIsWet(target) ? 1.0f : kThumpstenParams[target].max; }

// value of a target at the position g of its curve, from low (0, the bottom) to high (1, the top): in ratios for
// the frequencies and the Qs (the travel of their knobs), linear otherwise
static inline float thumpstenCurveValue(const int target, const double g, const float low, const float high)
{
    if (g <= 0.0 || g >= 1.0)
        return g <= 0.0 ? low : high;
    const float lo = thumpstenTargetMin(target);
    return static_cast<float>(lo > 0.0f && thumpstenTargetMax(target) / lo >= 20.0f
                              ? low * std::pow(static_cast<double>(high) / low, g) : low + g * (static_cast<double>(high) - low));
}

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
// Factory presets: defaults + the settings given (and the envelopes drawn, if any).  Set from recipes and measures, NOT by ear yet,
// except Kick, Snare and Hihat (the user's, by ear), Zap reverse and Raw reverse (kept by the user after listening).
// The plugin starts on the first one (Kick): thumpstenStartValues; the defaults of the table above stay the base of the presets and the
// value of a key missing from a user preset or an A / B set.

struct ThumpstenSetting { int param; float value; };

struct ThumpstenPreset {
    const char* name;
    ThumpstenSetting settings[48];   // terminated by { -1, 0 }
    const char* envelopes;           // drawn envelopes (KickEnvelopes::toString); nullptr: flat
};

static const ThumpstenPreset kThumpstenPresets[] = {
    // the user's kick: low start, short hold, long decay; a triangle punch into the output
    { "Kick", {
        { kParamClickLevel, -14 }, { kParamClickDecay, 1.2f }, { kParamClickTone, 3000 }, { kParamTune, 2 },
        { kParamPitchStart, 260 }, { kParamPitchTime, 22 }, { kParamPitchCurve, 40 },
        { kParamAttack, 0 }, { kParamHold, 25 }, { kParamDecay, 520 }, { kParamLength, 650 }, { kParamFade, 30 },
        { kParamDrive1, 5 }, { kParamHighCut1, 9000 }, { kParamShape2, kShapeOff },
        { kParamOutLowCut, 20 }, { kParamOutput, -1 },
        { kParamPunchLevel, -14 }, { kParamPunchWave, kWaveTriangle }, { kParamPunchRoute, kIntoOutput },
        { kParamPunchStart, 900 }, { kParamPunchEnd, 180 }, { kParamPunchTime, 2 }, { kParamPunchDecay, 12 },
        { kParamPunchTone, 6000 },
        { -1, 0 } }, nullptr },
    // clean pitched tail, marked tok, two soft stages, mids scooped; white noise (punch) over the attack
    { "Euphoric", {
        { kParamPitchStart, 2500 }, { kParamPitchTime, 18 }, { kParamPitchCurve, 85 }, { kParamGlide, -1 },
        { kParamHold, 160 }, { kParamDecay, 300 }, { kParamLength, 450 },
        { kParamShape1, kShapeSoft }, { kParamDrive1, 18 }, { kParamPeakFreq1, 110 },
        { kParamPeakGain1, 4 }, { kParamPeakQ1, 1 },
        { kParamShape2, kShapeSoft }, { kParamDrive2, 16 }, { kParamPeakFreq2, 1200 },
        { kParamPeakGain2, -6 }, { kParamPeakQ2, 1.2f }, { kParamHighCut2, 12000 },
        { kParamPunchLevel, -4 }, { kParamPunchWave, kPunchNoise }, { kParamPunchRoute, kIntoOutput }, { kParamPunchDecay, 150 },
        { -1, 0 } }, nullptr },
    // the user's, by ear (2026-12-09): hard stage, then asym, then fold with a bump at 7 kHz (fizz);
    // a resonant sweep (24 dB, Q 8) near 400 Hz into stage 2; a saw punch into stage 1; the clean
    // low end of SUB under 120 Hz keeps the tail tuned.  2026-12-29, by ear too: the fold goes from 5
    // to 11 dB between 25 and 45 ms (curve 1), a dirtier tail behind the same attack
    { "Raw", {
        { kParamPitchStart, 4000 }, { kParamPitchTime, 10 }, { kParamPitchCurve, 70 },
        { kParamAttack, 0.3f }, { kParamHold, 250 }, { kParamDecay, 281.09402f }, { kParamLength, 700 },
        { kParamFade, 100 },
        { kParamShape1, kShapeHard }, { kParamDrive1, 36 }, { kParamPeakFreq1, 150 }, { kParamPeakGain1, 3 },
        { kParamSweepGain, 24 }, { kParamSweepStart, 322.9161f }, { kParamSweepEnd, 400 },
        { kParamSweepTime, 249.99603f }, { kParamSweepQ, 8 },
        { kParamShape2, kShapeAsym }, { kParamDrive2, 18 }, { kParamLowCut2, 80 }, { kParamPeakGain2, 10 },
        { kParamShape3, kShapeFold }, { kParamDrive3, 5 }, { kParamPeakFreq3, 7000 }, { kParamPeakGain3, 6 },
        { kParamPeakQ3, 0.7f },
        { kParamOutput, 3.4363613f }, { kParamClipper, kClipperHard },
        { kParamPunchLevel, -8 }, { kParamPunchWave, kWaveSaw }, { kParamPunchStart, 3000 }, { kParamPunchEnd, 300 },
        { kParamPunchTime, 4 }, { kParamPunchDecay, 30 },
        { kParamSubDry, -8.86412f }, { kParamSubWet, -1.5679455f },
        { -1, 0 } },
      "curve1=drive3:5:11@0:0:0 0.0357000008:0:0 0.0643000007:1:0 1:1:0" },
    // gabber: one very hot soft stage, a bright hard one, shorter
    { "Hardcore", {
        { kParamPitchStart, 1200 }, { kParamPitchTime, 35 }, { kParamPitchCurve, 40 },
        { kParamHold, 80 }, { kParamDecay, 220 }, { kParamLength, 350 },
        { kParamShape1, kShapeSoft }, { kParamDrive1, 30 },
        { kParamShape2, kShapeHard }, { kParamDrive2, 12 }, { kParamPeakFreq2, 2500 },
        { kParamPeakGain2, 4 },
        { -1, 0 } }, nullptr },
    // short, punchy, little tail
    { "Tok", {
        { kParamClickLevel, -8 }, { kParamPitchStart, 4000 }, { kParamPitchTime, 8 },
        { kParamHold, 30 }, { kParamDecay, 120 }, { kParamLength, 250 },
        { kParamShape1, kShapeSoft }, { kParamDrive1, 12 },
        { kParamShape2, kShapeOff },
        { -1, 0 } }, nullptr },
    // almost clean sine kick
    { "Clean sub", {
        { kParamClickLevel, -60 }, { kParamPitchStart, 800 }, { kParamPitchTime, 30 },
        { kParamHold, 100 }, { kParamDecay, 400 }, { kParamLength, 500 },
        { kParamShape1, kShapeSoft }, { kParamDrive1, 3 },
        { kParamShape2, kShapeOff },
        { -1, 0 } }, nullptr },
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
        { -1, 0 } }, nullptr },
    { "Crunch", {
        { kParamClickLevel, -3.4f }, { kParamPitchStart, 250 }, { kParamPitchTime, 45 }, { kParamPitchCurve, 82 },
        { kParamDecay, 570 }, { kParamLength, 1000 },
        { kParamShape1, kShapeSoft }, { kParamDrive1, 35 }, { kParamPeakFreq1, 160 }, { kParamPeakGain1, -11 },
        { kParamPeakQ1, 1.3f }, { kParamHighCut1, 1400 },
        { kParamShape2, kShapeAsym }, { kParamDrive2, 13 }, { kParamLowCut2, 12 }, { kParamPeakFreq2, 180 },
        { kParamPeakGain2, -18 }, { kParamPeakQ2, 0.39f },
        { kParamShape3, kShapeAsym }, { kParamDrive3, 11 }, { kParamLowCut3, 65 }, { kParamPeakFreq3, 8300 },
        { kParamPeakGain3, 13 }, { kParamOutput, 3.6f },
        { -1, 0 } }, nullptr },
    // the next two: the user's, by ear.  Snare: long click into stage 2, body two octaves up through
    // high-passed stages, a triangle punch for the tone, the dry sub (600 Hz) for the body
    { "Snare", {
        { kParamClickLevel, 0 }, { kParamClickDecay, 20 }, { kParamClickTone, 4500 }, { kParamClickRoute, kIntoStage2 },
        { kParamTune, 24 }, { kParamPitchStart, 260 }, { kParamPitchTime, 12 },
        { kParamHold, 8 }, { kParamDecay, 200 }, { kParamLength, 420 }, { kParamFade, 40 },
        { kParamDrive1, 0 }, { kParamLowCut1, 1000 }, { kParamPeakFreq1, 40 }, { kParamPeakQ1, 0.3f },
        { kParamShape2, kShapeSoft }, { kParamDrive2, 18 }, { kParamLowCut2, 1000 }, { kParamPeakFreq2, 6000 },
        { kParamPeakGain2, 2 }, { kParamPeakQ2, 0.7f }, { kParamHighCut2, 12000 },
        { kParamShape3, kShapeSoft }, { kParamPeakGain3, -4 }, { kParamPeakQ3, 0.7f },
        { kParamOutLowCut, 60 }, { kParamOutput, -3 },
        { kParamPunchLevel, -6 }, { kParamPunchWave, kWaveTriangle }, { kParamPunchRoute, kIntoOutput },
        { kParamPunchStart, 420 }, { kParamPunchEnd, 330 }, { kParamPunchTime, 8 }, { kParamPunchDecay, 110 },
        { kParamPunchTone, 3000 },
        { kParamSubDry, 3 }, { kParamSubSplit, 600 }, { kParamSubWet, -60 },
        { -1, 0 } }, nullptr },
    // Hihat: the click alone, bright, into stage 2 (hard), the body cut off by stage 1
    { "Hihat", {
        { kParamClickLevel, 0 }, { kParamClickDecay, 9 }, { kParamClickTone, 11000 }, { kParamClickRoute, kIntoStage2 },
        { kParamPitchStart, 100 }, { kParamPitchTime, 1 },
        { kParamHold, 0 }, { kParamDecay, 10 }, { kParamLength, 110 },
        { kParamDrive1, 0 }, { kParamLowCut1, 1000 }, { kParamPeakFreq1, 40 }, { kParamPeakGain1, -24 },
        { kParamPeakQ1, 0.3f }, { kParamHighCut1, 500 },
        { kParamDrive2, 10 }, { kParamLowCut2, 1000 }, { kParamPeakFreq2, 10000 }, { kParamPeakGain2, 4 },
        { kParamShape3, kShapeSoft }, { kParamLowCut3, 1000 }, { kParamPeakFreq3, 7500 },
        { kParamOutLowCut, 200 }, { kParamOutput, -10 },
        { kParamSubSplit, 600 }, { kParamSubWet, -60 },
        { -1, 0 } }, nullptr },
    // Clap: the user's, by ear.  The click alone, low tone, into a very hot stage 2; four hits drawn on
    // the volume of the output, the last one decaying
    { "Clap", {
        { kParamClickLevel, 0 }, { kParamClickDecay, 20 }, { kParamClickTone, 1800 }, { kParamClickRoute, kIntoStage2 },
        { kParamPitchStart, 100 }, { kParamPitchTime, 1 },
        { kParamHold, 0 }, { kParamDecay, 10 }, { kParamLength, 380 }, { kParamFade, 30 },
        { kParamDrive1, 0 }, { kParamLowCut1, 1000 }, { kParamPeakFreq1, 40 }, { kParamPeakGain1, -24 },
        { kParamPeakQ1, 0.3f }, { kParamHighCut1, 500 },
        { kParamShape2, kShapeSoft }, { kParamDrive2, 44 }, { kParamLowCut2, 700 }, { kParamPeakFreq2, 1400 },
        { kParamPeakGain2, 6 }, { kParamPeakQ2, 1.2f }, { kParamHighCut2, 7500 },
        { kParamShape3, kShapeSoft }, { kParamLowCut3, 500 }, { kParamPeakFreq3, 3200 }, { kParamPeakGain3, 3 },
        { kParamPeakQ3, 0.8f }, { kParamHighCut3, 12000 },
        { kParamOutLowCut, 150 }, { kParamOutput, -7 },
        { kParamSubSplit, 600 }, { kParamSubWet, -60 },
        { -1, 0 } },
      "out=0:1:-0.25 0.0236841999:0.100000001:0 0.0289473999:1:-0.25 0.0526316017:0.100000001:0"
      " 0.0578946993:1:-0.25 0.0815789029:0.100000001:0 0.0868420973:0.75:-0.449999988 1:0:0" },
    // the next two: kept by the user after listening, set from the measures of hardstyle kicks (pitch and level read on
    // their waveform); both end on a reverse bass (triangle and saw, Wave 1.5) that rises after the kick.  Zap reverse: a
    // long fall from 4 kHz into two soft stages, Wave from sine to saw at 115-160 ms
    { "Zap reverse", {
        { kParamClickLevel, -60 }, { kParamPitchStart, 4285 }, { kParamPitchTime, 38.3f },
        { kParamPitchCurve, 100 }, { kParamAttack, 0.3f }, { kParamHold, 366 }, { kParamLength, 366 },
        { kParamFade, 16 }, { kParamDrive1, 3.695f }, { kParamHighCut1, 6811 }, { kParamShape2, kShapeSoft },
        { kParamDrive2, 0.3891f }, { kParamPeakFreq2, 2940 }, { kParamPeakGain2, 10.59f },
        { kParamHighCut2, 18050 }, { kParamOutLowCut, 20 }, { kParamOutput, 4.047f },
        { kParamPunchLevel, 2.449f }, { kParamPunchStart, 50 }, { kParamPunchEnd, 37.62f },
        { kParamPunchDecay, 93.31f },
        { -1, 0 } },
      "body=0:0.223800004:0 0.00819700025:0.702199996:0 0.0819699988:0.836700022:0 "
      "0.163900003:0.439999998:0 0.273200005:1:0 0.368900001:0.322299987:0 0.43720001:0.825699985:0 "
      "0.505500019:0.620400012:0 0.587400019:0.674000025:0 0.696699977:0.609899998:0 "
      "0.819700003:0.69660002:0 0.942600012:0.802999973:0 1:0.699999988:0|curve1=wave:0:1.54999995@0:0:0 "
      "0.318500012:0:0 0.441399992:1:0 1:1:0|curve2=drive1:0:3.69000006,drive2:0:0.388999999@0:1:0 "
      "0.300500005:1:0 0.441399992:0:0 1:0:0|curve3=tune:-12:12@0:0.5:0 0.0819699988:0.5:0 "
      "0.123000003:0.480100006:0 0.204899997:0.300000012:0 0.409799993:0.5:0 1:0.5:0" },
    // Raw reverse: the punch (266 Hz at F1, following the note as the bass does) through a folder, cut at 130 ms, is the kick, with the body falling
    // under it for its lows; the body then rises: the bass, clean below Sub split.  Hold ends at the top of the bass
    // (Sustain holds it there); the body curve makes up for Decay.  The faders of SUB are on no curve
    { "Raw reverse", {
        { kParamClickLevel, 5.024f }, { kParamClickDecay, 3.365f }, { kParamClickTone, 5249 },
        { kParamPitchStart, 200 }, { kParamPitchTime, 25 }, { kParamAttack, 0 }, { kParamHold, 340 }, { kParamDecay, 1500 },
        { kParamLength, 1120 }, { kParamFade, 60 }, { kParamShape1, kShapeFold }, { kParamDrive1, 24.13f },
        { kParamLowCut1, 16.69f }, { kParamPeakFreq1, 509.5f }, { kParamPeakGain1, -0.9574f },
        { kParamHighCut1, 4861 }, { kParamSweepGain, 3.373f }, { kParamSweepStart, 2395 },
        { kParamSweepEnd, 2395 }, { kParamSweepQ, 4.4f }, { kParamShape2, kShapeAsym }, { kParamDrive2, 18.04f },
        { kParamLowCut2, 103.4f }, { kParamPeakFreq2, 655.7f }, { kParamPeakGain2, 18 }, { kParamHighCut2, 5698 },
        { kParamShape3, kShapeSoft }, { kParamDrive3, 15.92f }, { kParamLowCut3, 95.63f },
        { kParamPeakFreq3, 6074 }, { kParamPeakGain3, -9.944f }, { kParamHighCut3, 11630 },
        { kParamOutLowCut, 20 }, { kParamOutput, -4 }, { kParamPunchLevel, 2.718f },
        { kParamPunchStart, 1481 }, { kParamPunchEnd, 266 }, { kParamPunchTime, 3.046f },
        { kParamPunchDecay, 500 }, { kParamPunchTrack, 1 }, { kParamSubDry, 5.2f }, { kParamSubWet, -2.095f }, { kParamSubSplit, 300 },
        { thumpstenBellParam(2, 0), 266 }, { thumpstenBellParam(2, 0) + 1, 4 },
        { -1, 0 } },
      "body=0:0.699999988:0 0.123199999:0:0 0.196400002:0.923099995:0 0.303600013:1:0 "
      "0.321399987:0.998000026:0 0.35710001:0.794200003:0 0.39289999:0.36590001:0 "
      "0.410699993:0.245000005:0 1:0:0|curve1=drive1:0:24.1299992@0:0.854399979:0 "
      "0.00357099995:0.0790000036:0 0.0116100004:0.704900026:0 0.0160700008:0.209600002:0 "
      "0.0232100002:0.86619997:0 0.0285700001:0.283800006:0 0.0535699986:0.961099982:0 "
      "0.114299998:0.279700011:0 0.125:0:0 1:0:0|curve2=wave:0:1.47000003@0:1:0 0.363599986:0.958299994:0 "
      "0.410699993:0:0 1:0:0|curve3=drive2:8.03499985:18.0400009,punch_level:-60:2.71799994,"
      "sweep_gain:0:3.37299991@0:1:0 0.114299998:1:0 0.1241:0:0 1:0:0|curve4=tune:-1:1@0:0.872200012:0 "
      "0.116099998:0.872200012:0 0.118699998:0.5:0 1:0.5:0" },
    // Euphoric until 105 ms, then a reverse bass as in the two above: the body dips, comes back as a triangle and saw
    // with less drive; Hold ends at the top of the bass, Decay does the fall
    { "Euphoric reverse", {
        { kParamPitchStart, 2500 }, { kParamPitchTime, 18 }, { kParamPitchCurve, 85 },
        { kParamHold, 340 }, { kParamDecay, 400 }, { kParamLength, 600 }, { kParamFade, 30 },
        { kParamShape1, kShapeSoft }, { kParamDrive1, 18 }, { kParamPeakFreq1, 110 },
        { kParamPeakGain1, 4 }, { kParamPeakQ1, 1 },
        { kParamShape2, kShapeSoft }, { kParamDrive2, 16 }, { kParamPeakFreq2, 1200 },
        { kParamPeakGain2, -6 }, { kParamPeakQ2, 1.2f }, { kParamHighCut2, 12000 },
        { kParamPunchLevel, -4 }, { kParamPunchWave, kPunchNoise }, { kParamPunchRoute, kIntoOutput }, { kParamPunchDecay, 150 },
        { -1, 0 } },
      "body=0:1:0 0.174999997:1:0 0.2333:0:0 0.400000006:1:0 1:1:0|curve1=drive1:18:6,drive2:16:3,"
      "wave:0:1.5@0:0:0 0.174999997:0:0 0.2333:1:0 1:1:0" },
};

static const int kThumpstenPresetCount = sizeof(kThumpstenPresets) / sizeof(kThumpstenPresets[0]);

static inline void thumpstenApplyPreset(const int index, float* const p)
{
    thumpstenDefaults(p);
    for (const ThumpstenSetting* s = kThumpstenPresets[index].settings; s->param >= 0; ++s)
        p[s->param] = s->value;
}

// the drawn envelopes of a factory preset, as text ("": flat)
static inline const char* thumpstenPresetEnvelopes(const int index)
{
    const char* const e = kThumpstenPresets[index].envelopes;
    return e != nullptr ? e : "";
}

// the values the plugin starts on (and its defaults for the host): those of the first preset
static inline void thumpstenStartValues(float* const p)
{
    thumpstenApplyPreset(0, p);
}

static inline float thumpstenStartValue(const int i)
{
    if (i < 0 || i >= kParamCount)
        return i >= 0 && i < kParamTotal ? kThumpstenParams[i].def : 0.0f;
    float p[kParamCount];
    thumpstenStartValues(p);
    return p[i];
}

#endif
