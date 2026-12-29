/*
 * Thumpsten - user interface (DPF / NanoVG).
 *
 * Copyright (C) 2026 Thumpsten authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Everything is drawn in a logical 1510 x 840 space, scaled to the window size (resizable,
 * aspect ratio kept):
 *   top:    the sources, 1 BODY (pitch fall, envelope), 2 PUNCH (second oscillator), 3 CLICK,
 *           4 SUB (clean low end); MOD (moves the peak of a stage during the tail); PLAY (mode,
 *           sustain, legato, portamento, bend: the way of playing, not part of the presets; glide,
 *           glide time and release, which depend on the sound, are);
 *   middle: the chain, 5 STAGE 1 -> 6 SWEEP -> 7 STAGE 2 -> 8 STAGE 3 -> 9 OUTPUT;
 *   bottom: the kick at NOTE (waveform and pitch, rendered here by the engine, at most every
 *           60 ms while a setting moves), the spectrum of its tail, NOTE, EXPORT WAV (file browser of
 *           DPF; 32-bit float, stereo if the kick is), in the standalone program only TEMPO and PLAY (the
 *           note in a loop, KickLoop.hpp; state "loop"); the
 *           envelopes drawn on the kick (UserEnvelope.hpp; OUT volume of the output, 1-6 free curves,
 *           each moving settings of the kick, chosen in the panel above the plot; chosen at the left, the others
 *           drawn thin; a click on the knob of a setting attached shows its curve): drag a point,
 *           drag the small diamond of a segment for its tension, double-click to add a point,
 *           double-click or right-click a point to remove it, double-click an end: flat; state
 *           "envelopes" (the plugin plays them), part of the presets and of the A / B sets;
 *   EQ (small, in the frame of each stage; a click opens it): the equalizer of the stage in the place of the
 *           kick (its low cut, its peak as bell 1, bells 2 to 4, its high cut), its response computed by the engine
 *           (KickVoice::stageResponse); handles dragged on the curve, wheel: Q, right-click: off,
 *           double-click: default, or a bell that is off brought there;
 *   PUNCH, wave WAV: the start of a WAV file instead of the oscillator (PunchSample.hpp; state
 *           "punch", part of the presets of the user and of the A / B sets whose wave is WAV); its
 *           waveform and name take the place of START and END, a click there loads another file;
 *   M, S in the titles of the sources, BYP in those of SWEEP and the stages: mute,
 *           solo, bypass (Listening.hpp, state "listen"): a way to listen, followed by the display
 *           and EXPORT WAV, in no preset nor project; ALL ON (header) ends them;
 *   KEYS (header): an on-screen keyboard, C0 to C5, folded under the window (the window grows by
 *           kKeysH; a preference of the user, ThumpstenPrefs.hpp): notes sent as MIDI while held,
 *           velocity from the height of the click, a drag goes from key to key (legato in Live).
 * Knobs: drag vertically (Shift = fine), mouse wheel, double-click or Ctrl+click = default,
 * right-click = type a value (Enter / Escape).  Every control has a tooltip.
 * A / B: two sets of settings of the sound (header); the inactive one is saved with the project
 * (state "ab").  NOTE is saved with the project too (state "note").
 * Presets: drop-down list in the header (factory presets, then those saved by the user,
 * ThumpstenUserPresets.hpp); they hold the sound, not the way of playing.
 * Themes FORGE (dark, tungsten filament) and STEEL (light), a preference of the user
 * (ThumpstenPrefs.hpp).  RANDOM draws every setting of the sound (Clipper kept, Output at its default).
 */

#include "DistrhoUI.hpp"
#include "DistrhoStandaloneUtils.hpp"
#include "Application.hpp"
#include "ThumpstenParams.hpp"
#include "ThumpstenPrefs.hpp"
#include "ThumpstenUserPresets.hpp"
#include "KickEngine.hpp"
#include "Transport.hpp"

#include <chrono>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <locale>
#include <random>
#include <sstream>
#include <string>
#include <vector>

START_NAMESPACE_DISTRHO

using DGL_NAMESPACE::Color;

static const float kW = 1510.0f;
static const float kH = 840.0f;
static const float kKeysH = 108.0f;   // height added by the on-screen keyboard
static const float kPi = 3.14159265358979f;
static const float kArcStart = 0.75f * kPi;
static const float kArcSweep = 1.5f * kPi;

// ------------------------------------------------------------------------------------------------
// Themes.  Forge: charcoal steel, tungsten filament orange, the pitch in a cold blue.  Steel:
// light brushed grey, burnt orange accents.

struct Theme {
    Color bg0, bg1, bgGlow, header0, header1, headerLine, panel0, panel1, panelEdge, panelShadow, divider;
    Color text, dim, faint, onAccent;
    Color hot, gold, deep, arrow, brandGlow;
    Color btnOn0, btnOn1, btnOff0, btnOff1, btnOnEdge, ledGlow, ledGlowEnd, ledOn, ledOff;
    Color well, plot, deepWell, hoverEdge, sel0, sel1;
    Color knobShadow, knob0, knob1, knobIn0, knobIn1, knobEdge, arcGlow, arcGlowActive, pointerGlow, pointer;
    Color grid, gridZero, waveFill, waveLine, pitch, meterEdge;
    Color tipBg, tipEdge;
};

static Color transparent(const Color& c)
{
    Color t(c);
    t.alpha = 0.0f;
    return t;
}

static const Theme kThemes[ThumpstenPrefs::kThemeCount] = {
    {   // Forge
        Color(12, 12, 14), Color(28, 29, 33), Color(255, 120, 40, 0.10f), Color(34, 35, 40), Color(17, 17, 20),
        Color(255, 140, 60, 0.35f),
        Color(32, 33, 38), Color(23, 24, 28), Color(64, 66, 74), Color(0, 0, 0, 0.55f), Color(64, 66, 74, 0.7f),
        Color(232, 230, 226), Color(150, 148, 145), Color(98, 98, 102), Color(255, 250, 244),
        Color(255, 138, 48), Color(255, 204, 120), Color(122, 52, 18), Color(255, 138, 48, 0.7f),
        Color(255, 138, 48, 0.6f),
        Color(214, 104, 34), Color(140, 60, 18), Color(44, 45, 51), Color(30, 31, 35), Color(255, 150, 70, 0.8f),
        Color(255, 170, 90, 0.8f), Color(255, 170, 90, 0.0f), Color(255, 236, 210), Color(60, 60, 66),
        Color(17, 17, 20), Color(13, 13, 15), Color(9, 9, 11), Color(255, 138, 48, 0.6f),
        Color(200, 96, 32), Color(130, 56, 18),
        Color(0, 0, 0, 0.7f), Color(96, 98, 106), Color(34, 35, 40), Color(84, 86, 94), Color(30, 31, 36),
        Color(0, 0, 0, 0.6f), Color(255, 138, 48, 0.18f), Color(255, 138, 48, 0.32f), Color(255, 138, 48, 0.35f),
        Color(240, 236, 230),
        Color(80, 82, 90, 0.6f), Color(130, 130, 138, 0.8f), Color(255, 138, 48, 0.30f), Color(255, 170, 100),
        Color(120, 190, 255), Color(58, 60, 66),
        Color(10, 10, 12, 0.95f), Color(255, 138, 48, 0.6f),
    },
    {   // Steel
        Color(206, 208, 212), Color(232, 233, 236), Color(230, 120, 50, 0.12f), Color(248, 248, 250),
        Color(230, 231, 235), Color(200, 90, 30, 0.45f),
        Color(250, 250, 252), Color(238, 239, 242), Color(192, 194, 200), Color(40, 40, 60, 0.15f),
        Color(192, 194, 200, 0.8f),
        Color(34, 35, 40), Color(98, 100, 108), Color(150, 152, 160), Color(255, 252, 248),
        Color(214, 96, 24), Color(176, 70, 10), Color(90, 40, 12), Color(214, 96, 24, 0.75f),
        Color(230, 120, 50, 0.3f),
        Color(226, 112, 40), Color(184, 80, 20), Color(252, 252, 253), Color(236, 237, 240), Color(214, 96, 24, 0.9f),
        Color(240, 140, 60, 0.55f), Color(240, 140, 60, 0.0f), Color(255, 120, 30), Color(200, 200, 206),
        Color(236, 237, 240), Color(246, 246, 248), Color(226, 227, 231), Color(214, 96, 24, 0.7f),
        Color(226, 112, 40), Color(184, 80, 20),
        Color(40, 40, 60, 0.25f), Color(255, 255, 255), Color(214, 216, 222), Color(250, 250, 252),
        Color(222, 224, 230),
        Color(120, 122, 132, 0.45f), Color(214, 96, 24, 0.12f), Color(214, 96, 24, 0.22f), Color(214, 96, 24, 0.18f),
        Color(60, 62, 70),
        Color(150, 152, 162, 0.35f), Color(120, 122, 130, 0.7f), Color(214, 96, 24, 0.28f), Color(190, 80, 16),
        Color(40, 100, 190), Color(196, 198, 204),
        Color(254, 254, 255, 0.97f), Color(214, 96, 24, 0.6f),
    },
};

static const char* const kThemeNames[ThumpstenPrefs::kThemeCount] = { "FORGE", "STEEL" };

// ------------------------------------------------------------------------------------------------
// Layout

struct Rect {
    float x, y, w, h;
    bool contains(const float px, const float py) const
    {
        return px >= x && px <= x + w && py >= y && py <= y + h;
    }
};

// sections
static const Rect kSecBody   = { 20, 68, 400, 262 };     // 1 BODY
static const Rect kSecPunch  = { 430, 68, 260, 262 };    // 2 PUNCH
static const Rect kSecClick  = { 700, 68, 170, 262 };    // 3 CLICK
static const Rect kSecSub    = { 880, 68, 130, 262 };    // 4 SUB
static const Rect kSecMod    = { 1020, 68, 128, 262 };   // MOD
static const Rect kSecPlay   = { 1158, 68, 332, 262 };   // PLAY
static const float kChainY = 340.0f, kChainH = 196.0f;   // second row: the chain, as low as the two rows of SWEEP allow
static const Rect kSecStage[3] = { { 20, kChainY, 308, kChainH }, { 590, kChainY, 308, kChainH }, { 908, kChainY, 308, kChainH } };   // 5, 7, 8
static const Rect kSecSweep  = { 338, kChainY, 242, kChainH };   // 6 SWEEP
static const Rect kSecOut    = { 1226, kChainY, 264, kChainH };  // 9 OUTPUT
static const Rect kBottom    = { 20, 546, 1470, 282 };
static const Rect kViewTabs  = { 76, 550, 400, 18 };     // what the plot below shows: the kick, the equalizer of a stage
static const Rect kWave      = { 76, 574, 954, 222 };    // the kick: waveform and pitch
static const Rect kSpec      = { 1102, 564, 226, 188 };  // spectrum of the tail
static const Rect kNoteBox   = { 1354, 564, 124, 24 };
static const Rect kExport    = { 1354, 593, 124, 24 };   // EXPORT WAV
static const Rect kTempoBox  = { 1354, 622, 124, 24 };   // standalone program only, like PLAY: a host plays the notes
static const Rect kAudition  = { 1354, 651, 124, 24 };   // PLAY (the note, in a loop)
static const Rect kEnvSel    = { 24, 666, 48, 89 };      // envelope edited: OUT, BODY, curves 1 to 6, MOD (view of the kick)
static const Rect kTargetBox = { 486, 550, 250, 18 };    // what the curve edited moves; its panel opens above
static const float kTargetRowH = 17.0f;
static const Rect kTargetMenu = { 486, 546 - 40 - (kStageTargets + 1) * 17.0f, 1004, 36 + (kStageTargets + 1) * 17.0f };
static const float kTargetGridW = 640.0f;                // the settings to attach; on the right, those attached
static const int kLinkRows = kStageTargets;              // settings attached listed at most

static const float kRow1a = 158.0f, kRow1b = 262.0f;     // knob centres, top sections
static const float kSubFaderY = 153.0f, kSubFaderR = 41.0f;   // faders of SUB: centre and half length
static const float kRow2 = 454.0f;                       // second row: OUTPUT
static const float kRowDrive = 438.0f;
static const float kRowSa = 398.0f, kRowSb = 478.0f;     // SWEEP
static const float kRowPa = 180.0f, kRowPb = 266.0f;     // PUNCH, CLICK, MOD: under the selectors of PUNCH

// segmented selector of the shape of a stage, under its title
static Rect shapeRect(const int s) { return { kSecStage[s].x + 14, 374, kSecStage[s].w - 28, 22 }; }

// the response of the equalizer of a stage, right of its DRIVE; a click opens it in the place of the kick
static Rect eqRect(const int s) { return { kSecStage[s].x + 102, 404, kSecStage[s].w - 116, 124 }; }

// the equalizer of a stage before or after its drive, under it
static Rect eqPreRect(const int s) { return { kSecStage[s].x + 12, 510, 80, 17 }; }
static const char* const kEqPreLabels[2] = { "PRE", "POST" };   // 1, 0

static const Rect kPunchSource = { 444, 98, 94, 22 };   // OSC | WAV
static const Rect kPunchWave  = { 444, 126, 166, 20 };  // SINE | TRI | SAW | SQR | NOISE, oscillator only
static const Rect kPunchTrack = { 616, 126, 60, 20 };   // its pitch follows the note, oscillator only
static const Rect kPunchRoute = { 544, 98, 132, 22 };   // S1 | S2 | S3 | OUT | CLIP
static const Rect kClickRoute = { 714, 98, 142, 22 };
static const Rect kClickStereo = { 788, 254, 74, 24 };
static const Rect kPunchFile  = { 520, 144, 156, 72 };  // source WAV: the sample, instead of START and END
static const Rect kMode    = { 1172, 104, 134, 26 };     // RENDERED | LIVE
static const Rect kSustain = { 1312, 104, 82, 26 };
static const Rect kLegato  = { 1400, 104, 78, 26 };
static const Rect kModBox = { 1030, 98, 108, 22 };     // what MOD moves; opens the panel
static const Rect kClipper = { 1268, 374, 108, 22 };    // SOFT | HARD
static const float kMeterX = 1388.0f, kMeterY = 388.0f, kMeterW = 62.0f, kMeterH = 9.0f;

static const Rect kPreset  = { 790, 16, 230, 26 };     // drop-down box; the list opens below it
static const Rect kAB      = { 1028, 17, 50, 24 };     // A | B
static const Rect kCopy    = { 1082, 17, 34, 24 };     // copy the current set to the other
static const Rect kTheme   = { 1126, 17, 100, 24 };
static const Rect kRandom  = { 1234, 17, 64, 24 };
static const Rect kKeysBtn = { 1306, 17, 56, 24 };     // shows or folds the keyboard
static const Rect kAllOn   = { 1370, 17, 64, 24 };     // shown when an element is muted, solo or bypassed

// M and S (sources) or BYP (treatments), at the right of the title of the section of an element
static Rect listenRect(const int element)
{
    const Rect& r = element == thumpsten::kElementBody ? kSecBody : element == thumpsten::kElementPunch ? kSecPunch
                  : element == thumpsten::kElementClick ? kSecClick : element == thumpsten::kElementSweep ? kSecSweep
                  : element == thumpsten::kElementSub ? kSecSub
                  : kSecStage[element == thumpsten::kElementStage1 ? 0 : element == thumpsten::kElementStage2 ? 1 : 2];
    return { r.x + r.w - 50, r.y + 9, 40, 16 };
}

// on-screen keyboard, under the window when shown: C0 (MIDI 12) to C5 (72)
static const Rect kKeysPanel = { 20, kH - 2, 1470, 98 };
static const Rect kKeys      = { 32, kH + 6, 1446, 80 };
static const int kKeyLow = 12, kKeyHigh = 72;
static const int kWhiteKeys = 36;                      // C0 .. C5
static const float kBlackH = 0.6f;                      // height of the black keys, of the white ones
static const float kMenuItemH = 22.0f;
static const float kMenuHeaderH = 20.0f;
static const float kMenuDividerH = 9.0f;

enum { kRowHeader = 0, kRowFactory, kRowUser, kRowNone, kRowDivider, kRowSave };

struct MenuRow {
    int kind;
    int index;
    float y, h;
};

// ------------------------------------------------------------------------------------------------
// Knobs

// knobs, faders (cx, cy = centre of the track, r = half its length) and the number box of the tempo
struct KnobDef {
    int param;
    float cx, cy, r;
    const char* label;
    const char* help;
};

static const char* const kHelpDrive =
    "Gain into the shaper of the stage: more drive, more distortion and more harmonics.";

#define STAGE_KNOB(n, x) { kParamDrive##n, (x) + 52.0f, kRowDrive, 24.0f, "DRIVE", kHelpDrive }

static const KnobDef kKnobs[] = {
    // 1 BODY
    { kParamWave, 60.0f, kRow1a, 20.0f, "WAVE",
      "Wave of the oscillator, from SINE through TRI (triangle) and SAW to SQUARE; in between, a mix of the two "
      "neighbours. Brighter waves give the stages more to distort; with little drive they are heard as they are. "
      "SUB DRY stays a sine." },
    { kParamTune, 140.0f, kRow1a, 20.0f, "TUNE",
      "Tuning of the tail from the MIDI note, semitones. The display and EXPORT use NOTE (bottom "
      "right)." },
    { kParamPitchStart, 220.0f, kRow1a, 20.0f, "START",
      "Frequency at the start of the kick: the fall from it to the note makes the attack (the tok). "
      "Higher: a sharper, clickier attack." },
    { kParamPitchTime, 300.0f, kRow1a, 20.0f, "TIME",
      "Time constant of the fall to the note: short, a tight punch; long, a laser-like zap." },
    { kParamPitchCurve, 380.0f, kRow1a, 20.0f, "CURVE",
      "Shape of the fall. 0 %: exponential in hertz (drops fast, then lingers above the note); "
      "100 %: exponential in octaves (an even glide down)." },
    { kParamAttack, 60.0f, kRow1b, 20.0f, "ATTACK",
      "Rise of the level at the start (raised cosine), up to 200 ms: a fade-in for a soft or swelling "
      "kick. 0: instant." },
    { kParamHold, 140.0f, kRow1b, 20.0f, "HOLD",
      "Full level after the attack, before the decay: the body of the tail. With SUSTAIN (Live), the "
      "tail holds here while the key is down. Ends at the latest where the FADE of LENGTH starts." },
    { kParamDecay, 220.0f, kRow1b, 20.0f, "DECAY",
      "Fall from full level to -60 dB after HOLD (exponential)." },
    { kParamLength, 300.0f, kRow1b, 20.0f, "LENGTH",
      "Length of the kick: it ends there, after FADE. Hardstyle: about a beat (400 ms at 150 BPM). "
      "At least ATTACK + FADE." },
    { kParamFade, 380.0f, kRow1b, 20.0f, "FADE",
      "Fade-out at the end of LENGTH (raised cosine): no click when the tail is cut." },
    // 2 PUNCH
    { kParamPunchLevel, 475.0f, kRowPa, 20.0f, "LEVEL",
      "Level of the punch, a second oscillator whose pitch falls fast, whatever the note (unless NOTE is on): the tok "
      "of the kick. Into S1: against the body (0 dB = its level), distorted with it. Into OUT, CLIP: "
      "dBFS, clean. Minimum: off." },
    { kParamPunchStart, 560.0f, kRowPa, 20.0f, "START",
      "Frequency of the punch at the start of the kick." },
    { kParamPunchEnd, 645.0f, kRowPa, 20.0f, "END", "Frequency the punch falls to." },
    { kParamPunchTime, 475.0f, kRowPb, 20.0f, "TIME",
      "Time constant of the fall of the punch from START to END (even in octaves)." },
    { kParamPunchShift, 475.0f, kRowPb, 20.0f, "SHIFT",
      "Moves the sample against the kick. To the left: earlier, its start is cut (dimmed on the waveform). "
      "To the right: later."},
    { kParamPunchDecay, 560.0f, kRowPb, 20.0f, "DECAY",
      "Fall of the level of the punch to -60 dB (exponential): short, a snap; long, a tone." },
    { kParamPunchTone, 645.0f, kRowPb, 20.0f, "TONE",
      "Low-pass on the punch (12 dB/octave): softens it. Maximum: off." },
    // 3 CLICK
    { kParamClickLevel, 745.0f, kRowPa, 20.0f, "LEVEL",
      "Peak level of the click, a short noise burst; minimum: off." },
    { kParamClickDecay, 825.0f, kRowPa, 20.0f, "DECAY",
      "Decay time constant of the click: short, a tick; long, a burst of noise." },
    { kParamClickTone, 745.0f, kRowPb, 20.0f, "TONE",
      "Centre of the band-pass of the click: low, a thud; high, a tick." },
    // 9 OUTPUT
    { kParamOutLowCut, 1267.0f, kRow2, 18.0f, "LOW CUT",
      "High-pass at the output (12 dB/octave): removes the sub rumble and the DC of the asymmetric "
      "shaper." },
    { kParamOutput, 1328.0f, kRow2, 18.0f, "OUTPUT",
      "Gain before the clipper: higher, louder and more clipped. The output never goes over 0 dBFS." },
    { kParamWidth, 1389.0f, kRow2, 18.0f, "WIDTH",
      "Stereo: spreads the mids and highs between left and right, before the clipper. The lows stay in the "
      "centre; in mono, the kick sounds as without it. 0: off." },
    { kParamWidthAbove, 1450.0f, kRow2, 18.0f, "ABOVE",
      "WIDTH spreads the sound above this frequency; below it, the kick stays in the centre." },
    // PLAY
    { kParamGlide, 1192.0f, 214.0f, 20.0f, "GLIDE",
      "Live mode with SUSTAIN: the held tail glides by this many semitones, from the start of the tail, "
      "in GLIDE TIME; it stops at the note-off and keeps its pitch in the decay. No effect otherwise." },
    { kParamGlideTime, 1258.0f, 214.0f, 20.0f, "GLIDE TIME",
      "Time of the glide of the held tail (linear in semitones)." },
    { kParamRelease, 1324.0f, 214.0f, 20.0f, "RELEASE",
      "Live mode with SUSTAIN: fall to -60 dB after the note-off of a held tail, instead of DECAY; the "
      "rest of LENGTH and FADE is stretched alike. Longer: the tone of the distortion changes more "
      "slowly as the level falls. Minimum: as DECAY." },
    { kParamPortamento, 1390.0f, 214.0f, 20.0f, "PORTAMENTO",
      "Live mode with LEGATO: time of the move of the tail to a new note (linear in semitones; 0: a "
      "jump)." },
    { kParamBend, 1456.0f, 214.0f, 20.0f, "BEND",
      "Live mode: bends the tail, in semitones (smoothed in 5 ms), for automation; the pitch wheel of a MIDI keyboard "
      "adds up to 12 semitones. The pre-rendered head is not bent; a bend left on bends every new tail." },
    { kParamModRate, 1084.0f, kRowPb, 20.0f, "RATE",
      "Speed of the modulation. It starts with the tail, from the middle, at every note, and goes on while a note is held "
      "(SUSTAIN)." },
    { kParamModAmount, 1084.0f, kRowPa, 20.0f, "DEPTH",
      "How far the settings moved by MOD swing around their middle: 100 %, from their BOTTOM to their TOP; 0 %, they "
      "stay in the middle. A free curve can move it: a movement that comes in little by little." },
    // 5 STAGE 1, 7 STAGE 2, 8 STAGE 3
    STAGE_KNOB(1, 20.0f),
    STAGE_KNOB(2, 590.0f),
    STAGE_KNOB(3, 908.0f),
    // 6 SWEEP
    { kParamSweepGain, 384.0f, kRowSa, 18.0f, "GAIN",
      "A resonant peak between stage 1 and stage 2, whose frequency falls from START to END: the "
      "screech of raw kicks, distorted by the next stages. 0: off." },
    { kParamSweepStart, 459.0f, kRowSa, 18.0f, "START", "Frequency of the peak at the start of the kick." },
    { kParamSweepEnd, 534.0f, kRowSa, 18.0f, "END", "Frequency the peak falls to." },
    { kParamSweepTime, 422.0f, kRowSb, 18.0f, "TIME",
      "Time constant of the fall of the peak from START to END." },
    { kParamSweepQ, 497.0f, kRowSb, 18.0f, "Q", "Sharpness of the peak: high, a whistling resonance." },
    // 4 SUB
    { kParamSubDry, 912.0f, kSubFaderY, kSubFaderR, "DRY",
      "Clean low end: below SPLIT, the body without any distortion, added to the kick (0 dB: the level of the "
      "body). Minimum: off." },
    { kParamSubWet, 978.0f, kSubFaderY, kSubFaderR, "WET",
      "Distorted low end: what the stages make of the kick, below SPLIT. 0 dB: as it is; minimum: off, only DRY is "
      "left there." },
    { kParamSubSplit, 945.0f, kRow1b, 20.0f, "SPLIT",
      "DRY and WET act below this frequency; above it, the kick does not change. Keep it above the note (F1: 44 Hz)." },
    // under the spectrum
    { kParamTempo, kTempoBox.x + kTempoBox.w * 0.5f, kTempoBox.y + kTempoBox.h * 0.5f, 12.0f, "TEMPO",
      "Tempo of PLAY. Drag or wheel (Shift: fine), right-click to type it. When the host gives a "
      "tempo, that one is used." },
};

#undef STAGE_KNOBS

// position of the faders: piecewise linear in dB, off at the bottom
static const int kLawPoints = 6;
static const float kLawDb[kLawPoints] = { -60.0f, -40.0f, -24.0f, -12.0f, 0.0f, 12.0f };
static const float kLawPos[kLawPoints] = { 0.0f, 0.12f, 0.30f, 0.50f, 0.78f, 1.0f };

static const int kNumKnobs = sizeof(kKnobs) / sizeof(kKnobs[0]);

// ------------------------------------------------------------------------------------------------
// Hover zones with a tooltip (knobs apart)

enum {
    kZoneShape1 = 0, kZoneShape2, kZoneShape3, kZoneMode, kZoneSustain, kZoneLegato, kZoneClipper,
    kZoneMeter, kZoneWave, kZoneSpec, kZoneNote, kZoneAudition, kZoneExport, kZonePreset, kZoneAB,
    kZoneCopy, kZoneTheme, kZoneRandom, kZoneKeys, kZonePunchSource, kZonePunchWave, kZonePunchRoute, kZoneClickRoute, kZoneModTarget, kZoneEnvSel,
    kZoneClickStereo,
    kZonePunchFile, kZoneAllOn, kZoneTempo, kZoneListen,   // kZoneListen: one per element (KickElement)
    kZoneListenLast = kZoneListen + thumpsten::kElementCount - 1,
    kZoneEq1, kZoneEq2, kZoneEq3, kZoneEqPlot, kZoneView, kZoneTarget, kZoneEqPre1, kZoneEqPre2, kZoneEqPre3,
    kZonePunchTrack,
    kNumZones
};

struct Zone {
    Rect r;
    const char* title;
    const char* help;
};

static const char* const kHelpShape =
    "Shaper of the stage. OFF: the stage is bypassed. SOFT: tanh, round. HARD: clipping, square and "
    "loud. FOLD: wave folder, metallic. ASYM: biased tanh, even harmonics (and a DC, removed). Each "
    "stage distorts the output of the one before.";

static const char* const kHelpSource =
    "M: mutes this part of the kick; S: solo, the parts that are not solo are silent. To listen only: "
    "heard from the next kick, followed by the display and EXPORT WAV, in no preset nor project. "
    "A punch that goes into a stage is distorted with the body: alone, it does not sound as it does in the kick.";
static const char* const kHelpBypass =
    "Bypasses this treatment, its settings kept. To listen only: heard from the next kick, followed "
    "by the display and EXPORT WAV, in no preset nor project.";

static const char* const kHelpEq =
    "Response of the filters of the stage: low cut, four bells, high cut. A click opens it below, in "
    "the place of the kick, to move them; another click: the kick again. Cutting the lows before the next stage makes "
    "its grain less muddy; cutting the highs tames the fizz.";

static const char* const kHelpEqPre =
    "Where the equalizer of the stage acts, cuts and bells together. PRE: before DRIVE, it shapes what the stage distorts "
    "(a boost there: more distortion of these frequencies). POST: after the shaper, it shapes the result, and what the "
    "next stage distorts. From the next kick on.";

static const Zone kZones[kNumZones] = {
    { shapeRect(0), "SHAPE 1", kHelpShape },
    { shapeRect(1), "SHAPE 2", kHelpShape },
    { shapeRect(2), "SHAPE 3", kHelpShape },
    { kMode, "MODE",
      "RENDERED: each kick is computed in advance and replayed (note-off ignored, almost no CPU). "
      "LIVE: the head is replayed, the tail is computed while it plays (about 5 % of a core), so "
      "SUSTAIN, GLIDE, LEGATO, BEND and the automation of the drives, filters and output follow it." },
    { kSustain, "SUSTAIN",
      "Live mode: past HOLD the tail stays at full level while the key is down; the decay (RELEASE) "
      "starts at the note-off. Released within HOLD: the usual kick." },
    { kLegato, "LEGATO",
      "Live mode: a note played while another key is held moves the tail to its pitch (in PORTAMENTO) "
      "instead of starting a new kick; releasing it goes back to the note still held." },
    { kClipper, "CLIPPER",
      "Clipper at the output, always on. SOFT: linear to -3 dBFS, then a rounded shoulder to 0 dBFS. HARD: linear to "
      "0 dBFS, then flat, louder and harsher." },
    { { kMeterX - 6, kMeterY - 16, 108, 26 }, "LEVEL", "Peak level at the output of the plugin, dBFS." },
    { kWave, "KICK AND CURVES",
      "The kick at NOTE, at the sample rate of the host: waveform and pitch of the oscillator (right "
      "scale, Hz). Dashed line: where the live tail starts (Live mode); dotted: end of HOLD. "
      "Gold: the curve chosen at the left (OUT, BODY: a volume; 1 to 6 and MOD: the settings chosen above the plot, from their "
      "BOTTOM to their TOP), across LENGTH, held with SUSTAIN. "
      "Drag a point (Shift: fine); drag a diamond: tension of the segment; double-click: add a point; "
      "double-click or right-click a point: remove it; double-click an end: flat." },
    { kSpec, "SPECTRUM OF THE TAIL",
      "Spectrum of the first 200 ms of the tail: the harmonics made by the distortion stages. dB below "
      "the highest point." },
    { kNoteBox, "NOTE",
      "Note of the display, of EXPORT and of PLAY (standalone program). In a host, the MIDI note played sets the pitch. "
      "Click the left or right half, or the wheel: down or up a semitone." },
    { kAudition, "PLAY",
      "Plays NOTE in a loop, one kick per beat, until the next click. PLAY and STOP of a MIDI keyboard work too (Mackie Control). While the "
      "host plays, the kicks are on its beats. A new NOTE is heard from the next beat." },
    { kExport, "EXPORT WAV",
      "Writes the kick at NOTE to a WAV file (32-bit float, stereo if the kick is, sample rate of the host, latency "
      "removed): to drop it into a sampler or the arrangement." },
    { kPreset, "PRESETS",
      "Click to choose a preset: factory presets, then yours (saved for all projects on this "
      "computer). Wheel: next / previous. A * means a setting was changed since it was loaded. "
      "Presets hold the sound; MODE, SUSTAIN, LEGATO, PORTAMENTO and BEND are kept." },
    { kAB, "A / B", "Two sets of settings of the sound to compare: click A or B to switch. Both are saved with the project." },
    { kCopy, "COPY", "Copies the current settings into the other set (A > B or B > A)." },
    { kTheme, "THEME",
      "FORGE: dark. STEEL: light. Kept for all instances and projects (a setting of this computer, not "
      "of the project)." },
    { kRandom, "RANDOM",
      "Draws every setting of the sound at random over the travel of its knob (shapes: one of them), the EQs of the "
      "stages included; OUTPUT goes to its default, CLIPPER, the curves and the way of playing are kept. To come back, copy to the other set (A>B) first." },
    { kKeysBtn, "KEYS",
      "Shows or folds an on-screen keyboard (C0 to C5) under the window. A key sends its note as MIDI "
      "while held, louder the lower it is clicked; drag to go from key to key (legato in Live mode). "
      "The dot marks NOTE. Kept for all instances and projects." },
    { kPunchSource, "PUNCH SOURCE",
      "OSC: the own oscillator of the punch, its pitch falling from START to END. WAV: the start of a sound "
      "file (a tok, a kick), with LEVEL, DECAY and TONE; click to choose the file if none is loaded." },
    { kPunchWave, "PUNCH WAVE",
      "Wave of the oscillator of the punch: SINE, round; TRI (triangle), a little brighter (odd harmonics); "
      "SAW, bright (all harmonics); SQR (square), hollow and bright (odd harmonics); NOISE, white noise, "
      "no pitch (START, END and TIME unused), shaped by LEVEL, DECAY and TONE." },
    { kPunchRoute, "PUNCH INTO",
      "Where the punch enters. S1, S2, S3: into that stage, distorted by it and the next ones (S2: after "
      "the sweep). OUT: after the stages, clean, like the click. CLIP: just before the clipper, untouched "
      "by the OUT curve and the LOW CUT." },
    { kClickRoute, "CLICK INTO",
      "Where the click enters. OUT: after the stages, clean. S1, S2, S3: into that stage, distorted by it and "
      "the next ones. CLIP: just before the clipper, untouched by the OUT curve and the LOW CUT." },
    { kModBox, "SETTINGS MOVED BY MOD",
      "MOD moves as many settings as you like, as a free curve does, but back and forth at RATE, during the tail. Click to "
      "choose them and their BOTTOM and TOP. A former MOD (bell 1 of a stage) is played as before; a click brings it here." },
    { { kEnvSel.x - 1, kEnvSel.y, kEnvSel.w + 2, kEnvSel.h }, "CURVES",
      "Movements drawn over LENGTH, the same at every kick. Click one to draw it on the kick. OUT: the volume, before "
      "the clipper. BODY: the volume of the body alone, before the stages (the SUB follows it); dashed: "
      "ATTACK, HOLD and DECAY, which it multiplies (set with their knobs); filled: the volume that results. 1 to 6: free curves; each moves as many settings as you like (dry/wet, DRIVE and EQ of the stages, "
      "body, punch, sweep, sub, MOD, output), chosen with CURVE MOVES above the plot, each between its own BOTTOM and TOP. "
      "MOD: the same, but a swing at RATE during the tail. A dot: the curve is heard; the others heard are drawn thin." },
    { kClickStereo, "CLICK: STEREO",
      "Two different noises, one on the left, one on the right: a wide click. Off: the same on both. A click into "
      "a stage makes the distortion wide with it." },
    { kPunchFile, "PUNCH SAMPLE",
      "The sample of the punch. Click: load a WAV file. Its first 0.3 s are kept in the project (and "
      "in your presets), from the first sound on, in stereo if the file is, peak at LEVEL. DECAY at its maximum: as recorded." },
    { kAllOn, "ALL ON", "An element is muted, solo or bypassed: click to hear the whole kick again." },
    { kTempoBox, "TEMPO", "Tempo of PLAY: that of the host." },
    { listenRect(thumpsten::kElementBody), "BODY: MUTE, SOLO", kHelpSource },
    { listenRect(thumpsten::kElementPunch), "PUNCH: MUTE, SOLO", kHelpSource },
    { listenRect(thumpsten::kElementClick), "CLICK: MUTE, SOLO", kHelpSource },
    { listenRect(thumpsten::kElementSub), "SUB: MUTE, SOLO", kHelpSource },
    { listenRect(thumpsten::kElementStage1), "STAGE 1: BYPASS", kHelpBypass },
    { listenRect(thumpsten::kElementSweep), "SWEEP: BYPASS", kHelpBypass },
    { listenRect(thumpsten::kElementStage2), "STAGE 2: BYPASS", kHelpBypass },
    { listenRect(thumpsten::kElementStage3), "STAGE 3: BYPASS", kHelpBypass },
    { eqRect(0), "STAGE 1: EQUALIZER", kHelpEq },
    { eqRect(1), "STAGE 2: EQUALIZER", kHelpEq },
    { eqRect(2), "STAGE 3: EQUALIZER", kHelpEq },
    { kWave, "EQUALIZER",
      "Response of the filters of the stage, before its DRIVE (PRE) or after its shaper (POST). Drag a point: frequency and gain (Shift: fine); "
      "wheel on it: Q of the bell (Shift: fine); right-click: off; double-click: default. Double-click elsewhere: a bell "
      "that is off comes there. L, H: the cuts, dragged sideways. Behind, in blue: the spectrum of the tail as it leaves the stage, this EQ included. The distortion that "
      "follows acts more on what is boosted here." },
    { kViewTabs, "VIEW",
      "What is shown below. CURVES: the kick, with the curves that move its settings. EQ STAGE 1, 2, 3: the equalizer of a stage (a dot: one "
      "of its filters is on), also opened by a click on the small one in its frame." },
    { kTargetBox, "SETTINGS MOVED BY THE CURVE",
      "The curve moves any number of settings, the same at every kick: those of the stages (dry/wet, drive, equalizer), "
      "the body, punch, sweep, sub, modulation and output. Each "
      "goes from its own value at the bottom of the curve to its own value at the top, set here (bottom above top: "
      "inverted). The curve then replaces their knobs; a click on such a knob shows the curve." },
    { eqPreRect(0), "EQ 1: PRE, POST", kHelpEqPre },
    { eqPreRect(1), "EQ 2: PRE, POST", kHelpEqPre },
    { eqPreRect(2), "EQ 3: PRE, POST", kHelpEqPre },
    { kPunchTrack, "PUNCH: NOTE",
      "On: the pitch of the punch follows the note, like the body: START and END are those heard at F1 (an octave "
      "above, both double). Off: the same punch whatever the note. TUNE, GLIDE, LEGATO and BEND do not move it." },
};

static const int kHoverZoneBase = 100;

static const char* const kShapeLabels[kShapeCount] = { "OFF", "SOFT", "HARD", "FOLD", "ASYM" };
static const char* const kPunchSourceLabels[kPunchSourceCount] = { "OSC", "WAV" };
static const char* const kWaveLabels[kPunchWaveCount] = { "SINE", "TRI", "SAW", "SQR", "NOISE" };
// in the order of the chain
static const char* const kRouteLabels[kRouteCount] = { "S1", "S2", "S3", "OUT", "CLIP" };
static const int kRouteOrder[kRouteCount] = { kIntoStage1, kIntoStage2, kIntoStage3, kIntoOutput, kIntoClipper };
static const char* const kClipperLabels[kClipperCount - kClipperSoft] = { "SOFT", "HARD" };   // from kClipperSoft
static const int kShapeParam[3] = { kParamShape1, kParamShape2, kParamShape3 };

// ------------------------------------------------------------------------------------------------

class ThumpstenUI : public UI
{
public:
    ThumpstenUI()
        : UI(DISTRHO_UI_DEFAULT_WIDTH, DISTRHO_UI_DEFAULT_HEIGHT, true)
    {
        for (int i = 0; i < kParamTotal; ++i)
            fValues[i] = thumpstenStartValue(i);
        thumpstenApplyPreset(0, fPresetValues);
        // without JACK, DPF opens the MIDI inputs (all those plugged in) only when asked to
        if (fStandalone && supportsMIDI() && !isMIDIEnabled())
            requestMIDI();
        loadSharedResources();
        fFont = findFont(NANOVG_DEJAVU_SANS_TTF);
#ifdef THUMPSTEN_UI_DEMO_THEME
        fTheme = THUMPSTEN_UI_DEMO_THEME;   // screenshots: forced, never saved
#else
        fTheme = ThumpstenPrefs::loadTheme();
#endif
#ifdef THUMPSTEN_UI_DEMO_KEYS
        fKeysShown = THUMPSTEN_UI_DEMO_KEYS != 0;   // screenshots: forced, never saved
#else
        fKeysShown = ThumpstenPrefs::loadKeyboard();
#endif
        if (fKeysShown)
            applyKeys();
        fT = &kThemes[fTheme];
        fLastPaint = fLastRender = std::chrono::steady_clock::now();
#ifdef THUMPSTEN_UI_DEMO
        fHover = THUMPSTEN_UI_DEMO;   // screenshots: a tooltip and a level, since there is no audio
        fValues[kParamLevel] = -0.4f;
# ifdef THUMPSTEN_UI_DEMO_HOST
        fValues[kParamHostTempo] = THUMPSTEN_UI_DEMO_HOST;   // BPM
# endif
#endif
    }

protected:
    // ------------------------------------------------------------------ host -> UI

    void parameterChanged(const uint32_t index, const float value) override
    {
        if (index >= static_cast<uint32_t>(kParamTotal) || fValues[index] == value)
            return;
#ifdef THUMPSTEN_UI_DEMO
        if (thumpstenIsOutputParam(static_cast<int>(index)))
            return;   // keep the level (and the tempo of the host) of the screenshot
#endif
        fValues[index] = index == kParamClipper ? thumpstenAccept(kParamClipper, value) : value;
        if (thumpstenIsOutputParam(static_cast<int>(index)))
            fMeterChanged = true;
        else
        {
            fKickDirty = fKickDirty || index < static_cast<uint32_t>(kParamCount);
            repaint();
        }
    }

    void stateChanged(const char* const key, const char* const value) override
    {
        if (std::strcmp(key, kStateKeys[kStateAB]) == 0)
            readABState(value);
        else if (std::strcmp(key, kStateKeys[kStateEnvelopes]) == 0)
        {
            thumpsten::KickEnvelopes e;
            e.fromString(value);
            if (e != fEnvs)
            {
                fEnvs = e;
                fKickDirty = true;
                repaint();
            }
        }
        else if (std::strcmp(key, kStateKeys[kStatePunch]) == 0)
        {
            if (value != punchText(fPunch))
            {
                fPunch = thumpsten::PunchSample::decode(value);
                fKickDirty = true;
                repaint();
            }
        }
        else if (std::strcmp(key, kStateKeys[kStateListen]) == 0 && value[0] != '!')
        {
            // a project loaded with the interface open gives its mutes here, the plugin ignores them: told
            // what is shown (uiIdle)
            fListen.fromString(value);
            fListenSend = fKickDirty = true;
            repaint();
        }
        else if (std::strcmp(key, kStateKeys[kStateNote]) == 0 && value[0] != '\0')
        {
            const int n = std::atoi(value);
            if (n >= 0 && n <= 127 && n != fNote)
            {
                fNote = n;
                fKickDirty = true;
                repaint();
            }
        }
    }

    void programLoaded(const uint32_t index) override
    {
        if (index >= static_cast<uint32_t>(kThumpstenPresetCount))
            return;
        fPreset = static_cast<int>(index);
        fPresetUser = false;
        fPresetName = kThumpstenPresets[index].name;
        float p[kParamCount];
        thumpstenApplyPreset(fPreset, p);
        for (int i = 0; i < kParamCount; ++i)
            if (thumpstenIsPresetParam(i))
                fValues[i] = fPresetValues[i] = p[i];
        fEnvs = fPresetEnvs = thumpsten::KickEnvelopes();   // those of the preset, as the plugin
        fEnvs.fromString(thumpstenPresetEnvelopes(fPreset));
        fPresetEnvs = fEnvs;
        fKickDirty = true;
        repaint();
    }

    // EXPORT WAV or sample of the punch: the file chosen (nullptr: cancelled)
    void uiFileBrowserSelected(const char* const filename) override
    {
        if (filename == nullptr)
            return;
        if (fBrowsePunch)
            loadPunch(filename);
        else
            exportWav(filename);
    }

    void uiIdle() override
    {
#ifdef THUMPSTEN_UI_DEMO_PRESET
        if (!fDemoPresetDone)
        {
            fDemoPresetDone = true;
            applyPreset(THUMPSTEN_UI_DEMO_PRESET);
# ifdef THUMPSTEN_UI_DEMO_MOD
            setOnce(kParamModAmount, THUMPSTEN_UI_DEMO_MOD);   // screenshots: depth of the modulation, %
# endif
# ifdef THUMPSTEN_UI_DEMO_SUB
            setOnce(kParamSubDry, THUMPSTEN_UI_DEMO_SUB);   // screenshots: clean low end, dB
# endif
# ifdef THUMPSTEN_UI_DEMO_PUNCH
            setOnce(kParamPunchLevel, THUMPSTEN_UI_DEMO_PUNCH);   // screenshots: the punch on (dB)
# endif
# ifdef THUMPSTEN_UI_DEMO_PUNCHWAV
            loadPunch(THUMPSTEN_UI_DEMO_PUNCHWAV);   // screenshots: a WAV file (a string)
#  ifdef THUMPSTEN_UI_DEMO_PUNCHSHIFT
            setOnce(kParamPunchShift, THUMPSTEN_UI_DEMO_PUNCHSHIFT);
#  endif
# endif
        }
#endif
#ifdef THUMPSTEN_UI_DEMO_ENVELOPE
        if (!fDemoEnvelopeDone)
        {
            fDemoEnvelopeDone = true;   // screenshots: envelopes (text of KickEnvelopes)
            thumpsten::KickEnvelopes e;
            e.fromString(THUMPSTEN_UI_DEMO_ENVELOPE);
            setEnvelopes(e);
# ifdef THUMPSTEN_UI_DEMO_ENVSEL
            fEnvSel = THUMPSTEN_UI_DEMO_ENVSEL;
# endif
# ifdef THUMPSTEN_UI_DEMO_TARGETS
            fTargetOpen = true;   // screenshots: the menu of the targets
# endif
        }
#endif
#ifdef THUMPSTEN_UI_DEMO_EQ
        if (!fDemoEqDone)
        {
            fDemoEqDone = true;   // screenshots: equalizer of a stage (0 to 2), with bells on
            showEq(THUMPSTEN_UI_DEMO_EQ);
            fHover = THUMPSTEN_UI_DEMO;
            eqPlaceBell(eqX(90.0f), eqY(6.0f));
            eqPlaceBell(eqX(420.0f), eqY(-9.0f));
            eqPlaceBell(eqX(3500.0f), eqY(8.0f));
        }
#endif
#ifdef THUMPSTEN_UI_DEMO_EXPORT
        // test of EXPORT WAV without a click: the file given (a string), once
        if (!fDemoExportDone)
        {
            fDemoExportDone = true;
            exportWav(THUMPSTEN_UI_DEMO_EXPORT);
        }
#endif
#ifdef THUMPSTEN_UI_DEMO_LIVE
        if (!fDemoLiveDone)
        {
            fDemoLiveDone = true;
            setOnce(kParamMode, 1.0f);
            setOnce(kParamSustain, 1.0f);
        }
#endif
        if (fListenSend)
            sendListening();
#ifdef THUMPSTEN_UI_DEMO_LISTEN
        fListen.fromString(THUMPSTEN_UI_DEMO_LISTEN);   // screenshots (a string)
#endif
        if (fStandalone)
            pressButtons(thumpsten::buttonsPressed().exchange(0, std::memory_order_relaxed));
        const auto now = std::chrono::steady_clock::now();
        // the kick: rendered again at most every 60 ms while a setting moves
        if (fKickDirty && now - fLastRender >= std::chrono::milliseconds(60))
        {
            renderKick();
            fLastRender = now;
            repaint();
        }
        if (!fStatus.empty() && now - fStatusTime > std::chrono::seconds(6))
        {
            fStatus.clear();
            repaint();
        }
        // meter: at most 30 repaints per second
        if (!fMeterChanged || now - fLastPaint < std::chrono::milliseconds(33))
            return;
        fMeterChanged = false;
        fLastPaint = now;
        repaint();
    }

    // ------------------------------------------------------------------ drawing

    void onNanoDisplay() override
    {
        if (!fKickValid)
            renderKick();
        const float s = scaleFactor();
        save();
        scale(s, s);

        drawBackground();
        drawHeader();
        drawTopSections();
        drawPlaySection();
        drawChain();
        drawBottom();
        if (fKeysShown)
            drawKeyboard();
        if (fMenuOpen)
            drawPresetMenu();
        else if (fTargetOpen)
            drawTargetMenu();
        else if (fNaming)
            drawNamingHint();
        else if (fHover >= 0 && fDrag < 0 && fEdit < 0 && fKeyNote < 0)
            drawTooltip(fHover);

        restore();
    }

    // ------------------------------------------------------------------ mouse

    bool onMouse(const MouseEvent& ev) override
    {
        const float s = scaleFactor();
        const float x = static_cast<float>(ev.pos.getX()) / s;
        const float y = static_cast<float>(ev.pos.getY()) / s;

        if (!ev.press)
        {
            if (ev.button == kMouseButtonLeft && fKeyNote >= 0)
            {
                sendNote(0, static_cast<uint8_t>(fKeyNote), 0);
                fKeyNote = -1;
                repaint();
                return true;
            }
            if (ev.button == kMouseButtonLeft && fEnvDragKind != kEnvNone)
            {
                fEnvDragKind = kEnvNone;
                fEnvDragIndex = -1;
                repaint();
                return true;
            }
            if (ev.button == kMouseButtonLeft && fRangeDrag >= 0)
            {
                fRangeDrag = -1;
                repaint();
                return true;
            }
            if (ev.button == kMouseButtonLeft && fEqDrag >= 0)
            {
                eqGesture(fEqDrag, false);
                fEqDrag = -1;
                repaint();
                return true;
            }
            if (ev.button == kMouseButtonLeft && fDrag >= 0)
            {
                editParameter(kKnobs[fDrag].param, false);
                fDrag = -1;
                repaint();
                return true;
            }
            return false;
        }

        if (editing())
            commitEdit(true);
        if (fNaming)
            cancelNaming();

        if (fMenuOpen)
        {
            menuClick(x, y, ev.button == kMouseButtonLeft);
            return true;
        }
        if (fTargetOpen && targetPanelMouse(x, y, ev))
            return true;

        if (ev.button == kMouseButtonLeft && kViewTabs.contains(x, y))
        {
            showEq(static_cast<int>(segmentAt(kViewTabs, x, 1 + kStageCount)) - 1);
            return true;
        }
        if (ev.button == kMouseButtonLeft && targetBoxShown() && kTargetBox.contains(x, y))
        {
            fTargetOpen = !fTargetOpen;
            fHover = -1;
            targetMotion(x, y);
            repaint();
            return true;
        }
        const Rect envArea = { kWave.x - 8, kWave.y - 8, kWave.w + 16, kWave.h + 16 };
        if (envArea.contains(x, y) && (fEqStage >= 0 ? eqMouse(x, y, ev) : envelopeMouse(x, y, ev)))
            return true;

        const int k = knobAt(x, y);
        if (k >= 0 && attached(kKnobs[k].param))
        {
            showCurve(fEnvs.curveOf(kKnobs[k].param));   // moved by a curve: there it is
            return true;
        }

        if (ev.button == kMouseButtonRight)
        {
            if (k < 0)
                return false;
            fEdit = k;
            formatNumber(kKnobs[k].param, fEditText, sizeof(fEditText));
            fEditFresh = true;
            repaint();
            return true;
        }

        if (ev.button != kMouseButtonLeft)
            return false;

        if (kPreset.contains(x, y)) { openMenu(); return true; }
        if (kAB.contains(x, y)) { switchSlot(static_cast<int>(segmentAt(kAB, x, 2))); return true; }
        if (kCopy.contains(x, y)) { copySlot(); return true; }
        if (kRandom.contains(x, y)) { randomize(); return true; }
        if (kKeysBtn.contains(x, y)) { setKeysShown(!fKeysShown); return true; }
        if (fKeysShown && kKeys.contains(x, y))
        {
            const int n = keyAt(x, y);
            if (n >= 0)
            {
                fKeyNote = n;
                sendNote(0, static_cast<uint8_t>(n), keyVelocity(n, y));
                repaint();
            }
            return true;
        }
        if (kTheme.contains(x, y)) { setTheme(static_cast<int>(segmentAt(kTheme, x, ThumpstenPrefs::kThemeCount))); return true; }
        for (int st = 0; st < 3; ++st)
            if (shapeRect(st).contains(x, y))
            {
                setOnce(kShapeParam[st], segmentAt(shapeRect(st), x, kShapeCount));
                return true;
            }
        for (int st = 0; st < 3; ++st)
            if (eqPreRect(st).contains(x, y))
            {
                setOnce(kParamEqPre1 + st, segmentAt(eqPreRect(st), x, 2) < 0.5f ? 1.0f : 0.0f);
                return true;
            }
        for (int st = 0; st < 3; ++st)
            if (eqRect(st).contains(x, y))
            {
                showEq(st == fEqStage ? -1 : st);
                return true;
            }
        if (kMode.contains(x, y)) { setOnce(kParamMode, segmentAt(kMode, x, 2)); return true; }
        if (kPunchSource.contains(x, y))
        {
            const int w = segmentAt(kPunchSource, x, kPunchSourceCount);
            if (w == kPunchSample && !fPunch)
                browsePunch();   // the source is set when a file is loaded
            else
                setOnce(kParamPunchSource, static_cast<float>(w));
            return true;
        }
        if (!punchIsSample() && kPunchWave.contains(x, y))
        {
            setOnce(kParamPunchWave, static_cast<float>(segmentAt(kPunchWave, x, kPunchWaveCount)));
            return true;
        }
        if (!punchIsSample() && kPunchTrack.contains(x, y)) { toggle(kParamPunchTrack); return true; }
        if (punchIsSample() && kPunchFile.contains(x, y)) { browsePunch(); return true; }
        for (const int p : { kParamPunchRoute, kParamClickRoute })
        {
            const Rect& r = p == kParamPunchRoute ? kPunchRoute : kClickRoute;
            if (r.contains(x, y))
            {
                setOnce(p, kRouteOrder[static_cast<int>(segmentAt(r, x, kRouteCount))]);
                return true;
            }
        }
        if (kModBox.contains(x, y))
        {
            bringOldModulation();
            showCurve(thumpsten::kEnvMod);
            fTargetOpen = true;
            return true;
        }
        if (kClickStereo.contains(x, y)) { toggle(kParamClickStereo); return true; }
        if (kSustain.contains(x, y)) { toggle(kParamSustain); return true; }
        if (kLegato.contains(x, y)) { toggle(kParamLegato); return true; }
        if (kClipper.contains(x, y)) { setOnce(kParamClipper, kClipperSoft + segmentAt(kClipper, x, kClipperCount - kClipperSoft)); return true; }
        if (fListen.any() && kAllOn.contains(x, y))
        {
            fListen = thumpsten::Listening();
            sendListening();
            return true;
        }
        for (int e = 0; e < thumpsten::kElementCount; ++e)
            if (listenRect(e).contains(x, y))
            {
                const bool solo = e < thumpsten::kSourceCount && segmentAt(listenRect(e), x, 2) > 0.5f;
                fListen.toggle(e, solo ? thumpsten::Listening::kSolo : thumpsten::Listening::kMuted);
                sendListening();
                return true;
            }
        if (kNoteBox.contains(x, y)) { setNote(fNote + (x < kNoteBox.x + kNoteBox.w * 0.5f ? -1 : 1)); return true; }
        if (fStandalone && kAudition.contains(x, y))
        {
            setLooping(!looping());
            return true;
        }
        if (kExport.contains(x, y)) { browseExport(); return true; }
        if (fEqStage < 0 && kEnvSel.contains(x, y))
        {
            for (int e = 0; e <= thumpsten::kEnvMod; ++e)
                if (envSelRow(e).contains(x, y))
                    showCurve(e);
            return true;
        }

        if (k < 0)
            return false;

        const int p = kKnobs[k].param;
        const bool doubleClick = k == fLastClickTarget && ev.time - fLastClickTime < 350;
        fLastClickTarget = k;
        fLastClickTime = ev.time;

        if (doubleClick || (ev.mod & kModifierControl))
        {
            setOnce(p, thumpstenStartValue(p));   // the default for the host
            fLastClickTarget = -1;
            return true;
        }

        fDrag = k;
        fLastY = y;
        editParameter(p, true);
        repaint();
        return true;
    }

    bool onMotion(const MotionEvent& ev) override
    {
        const float s = scaleFactor();
        const float x = static_cast<float>(ev.pos.getX()) / s;
        const float y = static_cast<float>(ev.pos.getY()) / s;

        if (fMenuOpen)
        {
            int row = rowAt(x, y);
            if (row >= 0 && fRows[row].kind != kRowFactory && fRows[row].kind != kRowUser && fRows[row].kind != kRowSave)
                row = -1;
            const bool onCross = row >= 0 && fRows[row].kind == kRowUser && crossRect(rowRect(row)).contains(x, y);
            if (row != fMenuHover || onCross != fMenuOnCross)
            {
                if (row != fMenuHover)
                    fDeleteArmed = -1;
                fMenuHover = row;
                fMenuOnCross = onCross;
                repaint();
            }
            return true;
        }

        if (fRangeDrag >= 0)
        {
            fRangeNorm = std::fmin(std::fmax(fRangeNorm + (fLastY - y) / ((ev.mod & kModifierShift) ? 900.0f : 220.0f), 0.0f), 1.0f);
            fLastY = y;
            setRange(fRangeDrag, rangeFromNorm(thumpstenTarget(fRangeDrag / 2), fRangeNorm));
            return true;
        }
        if (fTargetOpen && fEnvDragKind == kEnvNone && fKeyNote < 0)
        {
            targetMotion(x, y);
            if (y < kBottom.y)
                return true;   // the curve and the bottom of the window stay at hand
        }

        if (fKeyNote >= 0)
        {
            // drag along the keyboard: the new note first, then the old one off (legato in Live)
            const int n = keyAt(x, y);
            if (n >= 0 && n != fKeyNote)
            {
                sendNote(0, static_cast<uint8_t>(n), keyVelocity(n, y));
                sendNote(0, static_cast<uint8_t>(fKeyNote), 0);
                fKeyNote = n;
                repaint();
            }
            return true;
        }

        if (fEqDrag >= 0)
        {
            eqDrag(x, y, (ev.mod & kModifierShift) != 0);
            return true;
        }
        if (fEqStage >= 0 && fDrag < 0)
        {
            const int band = eqHit(x, y);
            if (band != fEqHover)
            {
                fEqHover = band;
                repaint();
            }
        }
        if (fEnvDragKind != kEnvNone)
        {
            envelopeDrag(x, y, (ev.mod & kModifierShift) != 0);
            return true;
        }
        {
            int index = -1;
            const int kind = fDrag < 0 && fEqStage < 0 ? envelopeHit(x, y, index) : kEnvNone;
            if (kind != fEnvHoverKind || (kind != kEnvNone && index != fEnvHoverIndex))
            {
                fEnvHoverKind = kind;
                fEnvHoverIndex = index;
                repaint();
            }
        }

        if (fDrag >= 0)
        {
            const int p = kKnobs[fDrag].param;
            float pixels = (ev.mod & kModifierShift) ? 900.0f : 220.0f;
            if (isFader(p))
                pixels = 2.0f * kKnobs[fDrag].r * ((ev.mod & kModifierShift) ? 4.0f : 1.0f);   // follows the mouse
            else if (p == kParamTempo)   // 0.1 BPM per pixel (Shift), or 0.5
                pixels = (kThumpstenParams[p].max - kThumpstenParams[p].min) * ((ev.mod & kModifierShift) ? 10.0f : 2.0f);
            const float norm = toNorm(p, fValues[p]) + (fLastY - y) / pixels;
            fLastY = y;
            changeValue(p, fromNorm(p, norm));
            return true;
        }

#ifdef THUMPSTEN_UI_DEMO
        return false;   // screenshots: the tooltip asked for stays, wherever the pointer is
#endif
        int h = knobAt(x, y);
        if (h < 0)
            for (int z = 0; z < kNumZones; ++z)
                if (kZones[z].r.contains(x, y) && zoneShown(z) && fEqHover < 0)
                {
                    h = kHoverZoneBase + z;
                    break;
                }
        if (h != fHover)
        {
            fHover = h;
            repaint();
        }
        return false;
    }

    bool onScroll(const ScrollEvent& ev) override
    {
        const float s = scaleFactor();
        const float x = static_cast<float>(ev.pos.getX()) / s, y = static_cast<float>(ev.pos.getY()) / s;
        const float d = static_cast<float>(ev.delta.getY());
        if (fMenuOpen)
        {
            const float most = fMenuContentH - menuVisibleH();
            if (most > 0.0f && d != 0.0f)
            {
                fMenuScroll = std::fmin(std::fmax(fMenuScroll - d * kMenuItemH, 0.0f), most);
                fMenuHover = fDeleteArmed = -1;
                repaint();
            }
            return true;
        }
        if (fTargetOpen && y < kBottom.y)
        {
            const int range = rangeAt(x, y);
            if (range >= 0 && d != 0.0f)
            {
                const int target = thumpstenTarget(range / 2);
                setRange(range, rangeFromNorm(target, rangeToNorm(target, rangeValue(range)) + d * ((ev.mod & kModifierShift) ? 0.005f : 0.025f)));
            }
            return true;
        }
        if (kPreset.contains(x, y) && !fNaming)
        {
            if (d != 0.0f)
                stepPreset(d > 0.0f ? -1 : 1);
            return true;
        }
        if (kNoteBox.contains(x, y))
        {
            if (d != 0.0f)
                setNote(fNote + (d > 0.0f ? 1 : -1));
            return true;
        }
        for (int st = 0; st < 3; ++st)
            if (shapeRect(st).contains(x, y))
            {
                if (d != 0.0f)
                    setOnce(kShapeParam[st], clampValue(kShapeParam[st], std::round(fValues[kShapeParam[st]]) + (d > 0.0f ? -1.0f : 1.0f)));
                return true;
            }
        if (fEqStage >= 0)
        {
            const int band = eqHit(x, y);
            if (band >= 0 && eqIsBell(band) && d != 0.0f)
            {
                const int q = eqParam(band) + 2;
                if (attached(q))
                    return true;
                setOnce(q, fromNorm(q, toNorm(q, fValues[q]) + d * ((ev.mod & kModifierShift) ? 0.005f : 0.025f)));
                return true;
            }
        }
        const int k = knobAt(x, y);
        if (k < 0)
            return false;
        const int p = kKnobs[k].param;
        if (attached(p))
            return true;
        if (p == kParamTempo)   // 1 BPM (Shift: 0.1)
        {
            setOnce(p, clampValue(p, fValues[p] + d * ((ev.mod & kModifierShift) ? 0.1f : 1.0f)));
            return true;
        }
        const float step = (ev.mod & kModifierShift) ? 0.005f : 0.025f;
        setOnce(p, fromNorm(p, toNorm(p, fValues[p]) + d * step));
        return true;
    }

    // ------------------------------------------------------------------ keyboard (value entry)

    bool onKeyboard(const KeyboardEvent& ev) override
    {
        if (fMenuOpen && ev.press && ev.key == kKeyEscape)
        {
            closeMenu();
            return true;
        }
        if (fTargetOpen && !editing() && ev.press && ev.key == kKeyEscape)
        {
            fTargetOpen = false;
            repaint();
            return true;
        }
        if (fNaming)
        {
            if (!ev.press)
                return true;
            if (ev.key == kKeyEnter)
                commitNaming();
            else if (ev.key == kKeyEscape)
                cancelNaming();
            else if ((ev.key == kKeyBackspace || ev.key == kKeyDelete) && !fNameText.empty())
            {
                fNameText.pop_back();
                fNameError = false;
                repaint();
            }
            return true;
        }
        if (!editing() || !ev.press)
            return editing();
        if (ev.key == kKeyEnter)
            commitEdit(true);
        else if (ev.key == kKeyEscape)
            commitEdit(false);
        else if (ev.key == kKeyBackspace || ev.key == kKeyDelete)
        {
            const size_t n = std::strlen(fEditText);
            if (fEditFresh)
                fEditText[0] = '\0';
            else if (n > 0)
                fEditText[n - 1] = '\0';
            fEditFresh = false;
            repaint();
        }
        return true;
    }

    bool onCharacterInput(const CharacterInputEvent& ev) override
    {
        if (fNaming)
        {
            const uint32_t c = ev.character;
            if (c >= 32 && c <= 126 && std::strchr("<>:\"/\\|?*", static_cast<int>(c)) == nullptr
                && fNameText.size() < ThumpstenUserPresets::kMaxNameLength)
            {
                fNameText.push_back(static_cast<char>(c));
                fNameError = false;
                repaint();
            }
            return true;
        }
        if (!editing())
            return false;
        char c = static_cast<char>(ev.character);
        if (c == ',')
            c = '.';
        if ((c >= '0' && c <= '9') || c == '.' || c == '-' || c == '+')
        {
            if (fEditFresh)
                fEditText[0] = '\0';
            fEditFresh = false;
            const size_t n = std::strlen(fEditText);
            if (n + 1 < sizeof(fEditText))
            {
                fEditText[n] = c;
                fEditText[n + 1] = '\0';
            }
            repaint();
        }
        return true;
    }

private:
    // ------------------------------------------------------------------ helpers

    float scaleFactor() const { return static_cast<float>(getWidth()) / kW; }

    double sampleRate() const { return getSampleRate() > 0.0 ? getSampleRate() : 48000.0; }

    // same rule as the plugin (hints): ratio >= 20 with a positive minimum
    static bool logarithmic(const int p)
    {
        const ThumpstenParamInfo& q = kThumpstenParams[p];
        return !q.integer && q.min > 0.0f && q.max / q.min >= 20.0f;
    }

    static bool isFader(const int p) { return p == kParamSubDry || p == kParamSubWet; }

    // piecewise linear from the points of a to those of b
    static float law(const float* const a, const float* const b, const float x)
    {
        if (x <= a[0])
            return b[0];
        for (int i = 1; i < kLawPoints; ++i)
            if (x <= a[i])
                return b[i - 1] + (b[i] - b[i - 1]) * (x - a[i - 1]) / (a[i] - a[i - 1]);
        return b[kLawPoints - 1];
    }

    static float toNorm(const int p, const float v)
    {
        const ThumpstenParamInfo& q = kThumpstenParams[p];
        if (isFader(p))
            return law(kLawDb, kLawPos, v);
        if (logarithmic(p))
            return std::log(std::fmax(v, q.min) / q.min) / std::log(q.max / q.min);
        if (p == kParamAttack)   // squared travel: the short attacks of a kick on most of it
            return std::sqrt(std::fmax(0.0f, (v - q.min) / (q.max - q.min)));
        if (p == kParamPunchShift)   // squared travel on both sides of 0: the first ms count
            return 0.5f + 0.5f * (v < 0.0f ? -std::sqrt(v / q.min) : std::sqrt(v / q.max));
        return (v - q.min) / (q.max - q.min);
    }

    static float fromNorm(const int p, float n)
    {
        const ThumpstenParamInfo& q = kThumpstenParams[p];
        n = std::fmin(std::fmax(n, 0.0f), 1.0f);
        if (isFader(p))
            return law(kLawPos, kLawDb, n);
        if (logarithmic(p))
            return q.min * std::pow(q.max / q.min, n);
        if (p == kParamAttack)
            n *= n;
        if (p == kParamPunchShift)
        {
            const float s = 2.0f * n - 1.0f;
            return s < 0.0f ? q.min * s * s : q.max * s * s;
        }
        const float v = q.min + n * (q.max - q.min);
        if (p == kParamTempo)
            return std::round(v * 10.0f) * 0.1f;
        return q.integer ? std::round(v) : v;
    }

    static float clampValue(const int p, const float v)
    {
        return thumpstenAccept(p, v);
    }

    static float segmentAt(const Rect& r, const float x, const int count)
    {
        const int i = static_cast<int>((x - r.x) / (r.w / count));
        return static_cast<float>(i < 0 ? 0 : i >= count ? count - 1 : i);
    }

    void changeValue(const int p, const float v)
    {
        if (fValues[p] == v)
            return;
        fValues[p] = v;
        setParameterValue(p, v);
        fKickDirty = fKickDirty || p < kParamCount;
        repaint();
    }

    void setOnce(const int p, const float v)
    {
        editParameter(p, true);
        changeValue(p, v);
        editParameter(p, false);
    }

    void sendListening()
    {
        fListenSend = false;
        setState(kStateKeys[kStateListen], ("!" + fListen.toString()).c_str());
        fKickDirty = true;
        repaint();
    }

    // PLAY; the plugin tells its state (output parameter), shown at once here
    bool looping() const { return fValues[kParamLooping] > 0.5f; }

    void setLooping(const bool on)
    {
        fValues[kParamLooping] = on ? 1.0f : 0.0f;
        setState(kStateKeys[kStateLoop], on ? ("!" + std::to_string(fNote)).c_str() : "!");
        repaint();
    }

    // buttons of the MIDI keyboard (Transport.hpp)
    void pressButtons(const unsigned pressed)
    {
        if ((pressed & (thumpsten::kButtonPrevious | thumpsten::kButtonNext)) != 0 && !fNaming)
            stepPreset((pressed & thumpsten::kButtonNext) != 0 ? 1 : -1);
        if ((pressed & thumpsten::kButtonStop) != 0)
        {
            if (looping())
                setLooping(false);
        }
        else if ((pressed & thumpsten::kButtonPlay) != 0 && !looping())
            setLooping(true);
    }

    // the host gives a tempo: PLAY follows it
    bool hostTempo() const { return fValues[kParamHostTempo] > 0.0f; }

    void toggle(const int p) { setOnce(p, fValues[p] > 0.5f ? 0.0f : 1.0f); }

    void setTheme(const int theme)
    {
        if (theme == fTheme)
            return;
        fTheme = theme;
        fT = &kThemes[theme];
#ifndef THUMPSTEN_UI_DEMO_THEME
        ThumpstenPrefs::saveTheme(theme);
#endif
        repaint();
    }

    // ---- on-screen keyboard

    float logicalH() const { return fKeysShown ? kH + kKeysH : kH; }

    // the window at the height of the layout, its width kept (aspect ratio of the layout)
    void applyKeys()
    {
        const float h = logicalH();
        const uint w = getWidth() > 0 ? getWidth() : static_cast<uint>(kW);
        setGeometryConstraints(static_cast<uint>(kW), static_cast<uint>(h), true, true, false);
        setSize(w, static_cast<uint>(std::lround(w * h / kW)));
    }

    void setKeysShown(const bool shown)
    {
        if (shown == fKeysShown)
            return;
        if (fKeyNote >= 0)
        {
            sendNote(0, static_cast<uint8_t>(fKeyNote), 0);
            fKeyNote = -1;
        }
        fKeysShown = shown;
#ifndef THUMPSTEN_UI_DEMO_KEYS
        ThumpstenPrefs::saveKeyboard(shown);
#endif
        fHover = -1;
        applyKeys();
        repaint();
    }

    static bool isBlack(const int n)
    {
        const int k = n % 12;
        return k == 1 || k == 3 || k == 6 || k == 8 || k == 10;
    }

    static float whiteW() { return kKeys.w / kWhiteKeys; }

    // left edge of a white key, or of the gap a black key sits on
    static float keyX(const int n)
    {
        static const int whiteIndex[12] = { 0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6 };
        const int octave = (n - kKeyLow) / 12;
        return kKeys.x + (octave * 7 + whiteIndex[n % 12]) * whiteW();
    }

    static Rect keyRect(const int n)
    {
        const float ww = whiteW();
        if (isBlack(n))
        {
            const float bw = ww * 0.62f;
            return { keyX(n) - bw * 0.5f, kKeys.y, bw, kKeys.h * kBlackH };
        }
        return { keyX(n), kKeys.y, ww, kKeys.h };
    }

    // note under the point (black keys first), -1 outside the keys
    static int keyAt(const float x, const float y)
    {
        if (!kKeys.contains(x, y))
            return -1;
        for (int n = kKeyLow; n <= kKeyHigh; ++n)
            if (isBlack(n) && keyRect(n).contains(x, y))
                return n;
        for (int n = kKeyLow; n <= kKeyHigh; ++n)
            if (!isBlack(n) && keyRect(n).contains(x, y))
                return n;
        return -1;
    }

    // velocity from the height of the click: 40 at the top of the key, 127 at the bottom
    static uint8_t keyVelocity(const int n, const float y)
    {
        const Rect r = keyRect(n);
        const float t = std::fmin(std::fmax((y - r.y) / r.h, 0.0f), 1.0f);
        return static_cast<uint8_t>(std::lround(40.0f + 87.0f * t));
    }

    void setNote(const int note)
    {
        const int n = std::min(127, std::max(0, note));
        if (n == fNote)
            return;
        fNote = n;
        setState(kStateKeys[kStateNote], std::to_string(n).c_str());
        if (looping())
            setLooping(true);   // the new note
        fKickDirty = true;
        repaint();
    }

    static void noteName(const int n, char* buf, const size_t size)
    {
        static const char* const names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        std::snprintf(buf, size, "%s%d", names[n % 12], n / 12 - 1);
    }

    // ---- volume envelope of the output, drawn on the kick (kWave: a gain, 1 near the top, 0 near
    // the bottom, like an automation lane; the length of the kick across)

    // the envelope edited: the one chosen by the selector (kEnvSel)
    // (MOD: nothing drawn)
    const thumpsten::UserEnvelope& cur() const { return fEnvSel == thumpsten::kEnvMod ? fNoEnvelope : fEnvs.e[fEnvSel]; }

    void setEnvelopes(thumpsten::KickEnvelopes e)
    {
        e.sanitize();
        if (e == fEnvs)
            return;
        fEnvs = e;
        setState(kStateKeys[kStateEnvelopes], fEnvs.toString().c_str());
        fKickDirty = true;
        repaint();
    }

    // the envelope edited replaced
    void setEnvelope(const thumpsten::UserEnvelope& e)
    {
        if (fEnvSel == thumpsten::kEnvMod)
            return;
        thumpsten::KickEnvelopes all = fEnvs;
        all.e[fEnvSel] = e;
        setEnvelopes(all);
    }

    // a curve that moves nothing, or only settings of a stage off, or the frequency or the Q of a bell without gain:
    // drawn dim
    bool envelopeActive(const int k) const
    {
        if (k == thumpsten::kEnvOutput)
            return true;
        if (k == thumpsten::kEnvBody)
            return !fListen.removed(thumpsten::kElementBody) || (!isOff(kParamSubDry) && !fListen.removed(thumpsten::kElementSub));
        for (int i = 0; i < kTargetSlots; ++i)
            if (fEnvs.link[i].curve == k && linkHeard(i))
                return true;
        return false;
    }

    bool linkHeard(const int slot) const
    {
        const int t = thumpstenTarget(slot);
        if (slot >= kStageSlots)
        {
            if (fListen.removed(elementOf(t)) && !(t == kParamTune && !isOff(kParamSubDry)))   // the body also makes the sub
                return false;
            return needsMet(t);
        }
        const int shape = kShapeParam[slot / kStageTargets];
        if (std::lround(fValues[shape]) == kShapeOff || fListen.removed(elementOf(shape)))
            return false;
        const int gain = gainOf(t);
        return gain < 0 || gain == t || attached(gain) || std::fabs(fValues[gain]) > 1e-3f;
    }

    // OUT, BODY: a volume, not a curve that moves settings
    static bool isVolume(const int k) { return k == thumpsten::kEnvOutput || k == thumpsten::kEnvBody; }

    // a volume drawn, or a curve attached
    bool curveOn(const int k) const { return isVolume(k) ? !fEnvs.e[k].flat() : fEnvs.linked(k); }

    bool subOn() const { return !isOff(kParamSubDry) || attached(kParamSubWet) || std::fabs(fValues[kParamSubWet]) > 1e-3f; }

    // the level or the gain without which a setting outside the stages does nothing is on
    bool needsMet(const int p) const
    {
        switch (p)
        {
        case kParamPunchTone: return !isOff(kParamPunchLevel);
        case kParamSweepEnd: case kParamSweepQ: return !isOff(kParamSweepGain);
        case kParamSubSplit: return subOn();
        case kParamModRate: return modulating() && !isOff(kParamModAmount);
        case kParamModAmount: return fEnvs.linked(thumpsten::kEnvMod);
        case kParamWidthAbove: return !isOff(kParamWidth);
        default: return true;
        }
    }

    // ---- MOD: a swing instead of a curve drawn; that of the projects made until 1.3.0 is played by the engine as it was

    bool oldModulation() const { return fValues[kParamModDepth] > 1e-3f; }
    bool modulating() const { return oldModulation() || fEnvs.linked(thumpsten::kEnvMod); }

    // the former one, attached to MOD: the same movement
    void bringOldModulation()
    {
        if (!oldModulation())
            return;
        float p[kParamCount];
        std::copy(fValues, fValues + kParamCount, p);
        thumpsten::KickEnvelopes all = fEnvs;
        thumpsten::convertOldModulation(p, all);
        setEnvelopes(all);
        setOnce(kParamModDepth, p[kParamModDepth]);
        setOnce(kParamModTarget, p[kParamModTarget]);
    }

    // position of MOD at the position u of the kick shown (KickVoice::oscillate)
    double modPosition(const double u) const
    {
        const double t = u * fEnvLength - fTailStart / sampleRate();
        if (t <= 0.0)
            return 0.5;
        double cycles = 0.0;
        const int steps = attached(kParamModRate) ? 48 : 1;
        for (int i = 0; i < steps; ++i)
            cycles += valueAt(kParamModRate, u - t / fEnvLength * (i + 0.5) / steps) * t / steps;
        return 0.5 + 0.005 * valueAt(kParamModAmount, u) * std::sin(2.0 * M_PI * cycles);
    }

    // position of a curve, or of MOD, at the position u of the kick
    double positionAt(const int k, const double u) const { return k == thumpsten::kEnvMod ? modPosition(u) : fEnvs.e[k].at(u); }

    static std::string sourceName(const int k) { return k == thumpsten::kEnvMod ? std::string("MOD") : "curve " + std::to_string(k); }

    // a setting that the curve edited can take: free, or its own
    bool canAttach(const int slot) const
    {
        const int owner = fEnvs.link[slot].curve;
        return (owner < 0 || owner == fEnvSel) && thumpsten::KickEnvelopes::attachable(slot, fEnvSel);
    }

    // gain of the bell a parameter belongs to, -1: not of a bell
    static int gainOf(const int p)
    {
        for (int s = 0; s < kStageCount; ++s)
        {
            const int peak = kShapeParam[s] + 3, bells = thumpstenBellParam(s, 0);
            if (p >= peak && p < peak + kBellParams)
                return peak + 1;
            if (p >= bells && p < bells + kExtraBells * kBellParams)
                return p - (p - bells) % kBellParams + 1;
        }
        return -1;
    }

    // OUT and BODY on the first rows, the free curves two by two, MOD on the last one
    static Rect envSelRow(const int k)
    {
        if (k == thumpsten::kEnvOutput)
            return { kEnvSel.x, kEnvSel.y, kEnvSel.w, 14.0f };
        if (k == thumpsten::kEnvMod)
            return { kEnvSel.x, kEnvSel.y + 75.0f, kEnvSel.w, 14.0f };
        if (k == thumpsten::kEnvBody)
            return { kEnvSel.x, kEnvSel.y + 15.0f, kEnvSel.w, 14.0f };
        const int i = k - thumpsten::kEnvCurve1;
        return { kEnvSel.x + 25.0f * (i % 2), kEnvSel.y + 15.0f * (2 + i / 2), 23.0f, 14.0f };
    }

    // ---- free curves: what they are attached to

    // a setting moved by a curve, not by its knob
    bool attached(const int p) const { return fEnvs.curveOf(p) >= 0; }

    // value of a setting at the position u of the kick (0 to 1)
    float valueAt(const int p, const double u) const
    {
        if (!attached(p))
            return fValues[p];
        const thumpsten::CurveLink& l = fEnvs.link[thumpstenTargetSlot(p)];
        return thumpstenCurveValue(p, positionAt(l.curve, u), l.low, l.high);
    }

    void showCurve(const int k)
    {
        fEnvSel = k;
        fTargetOpen = fTargetOpen && !isVolume(k);
        showEq(-1);
    }

    // top: the value of the knob, so that a curve still flat at the top changes nothing; bottom: the far end of the
    // knob (a gain: 0 dB, or its minimum from 0 dB)
    thumpsten::CurveLink defaultLink(const int slot) const
    {
        const int t = thumpstenTarget(slot);
        thumpsten::CurveLink l;
        l.curve = fEnvSel;
        if (thumpstenTargetIsWet(t))
            return l;
        const float lo = thumpstenTargetMin(t), hi = thumpstenTargetMax(t);
        if (fEnvSel == thumpsten::kEnvMod)
        {
            swingAround(t, l);
            return l;
        }
        l.high = fValues[t];
        if (gainOf(t) == t)
            l.low = std::fabs(l.high) > 1e-3f ? 0.0f : lo;
        else
            l.low = rangeToNorm(t, l.high) > 0.02f ? lo : hi;
        return l;
    }

    // MOD: as far each way from the value of the knob (an octave, or 15 % of the range), which stays the middle; a knob
    // too close to an end: from there inwards
    void swingAround(const int target, thumpsten::CurveLink& l) const
    {
        const double lo = thumpstenTargetMin(target), hi = thumpstenTargetMax(target), v = fValues[target];
        if (lo > 0.0 && hi / lo >= 20.0)   // in ratios, as thumpstenCurveValue
        {
            const double down = std::log2(v / lo), up = std::log2(hi / v), d = std::min(1.0, std::min(down, up));
            l.low = static_cast<float>(d < 0.2 && down < up ? v : v * std::exp2(-(d < 0.2 ? 1.0 : d)));
            l.high = static_cast<float>(d < 0.2 && down >= up ? v : v * std::exp2(d < 0.2 ? 1.0 : d));
            return;
        }
        const double most = 0.15 * (hi - lo), d = std::min(most, std::min(v - lo, hi - v));
        const bool end = d < 0.2 * most;
        l.low = static_cast<float>(end && v - lo < hi - v ? v : v - (end ? most : d));
        l.high = static_cast<float>(end && v - lo >= hi - v ? v : v + (end ? most : d));
    }

    // a setting attached to the curve edited, or given back to its knob
    void toggleLink(const int slot)
    {
        thumpsten::KickEnvelopes all = fEnvs;
        all.link[slot] = all.link[slot].curve == fEnvSel ? thumpsten::CurveLink() : defaultLink(slot);
        setEnvelopes(all);
    }

    void detachAll()
    {
        thumpsten::KickEnvelopes all = fEnvs;
        for (thumpsten::CurveLink& l : all.link)
            if (l.curve == fEnvSel)
                l = thumpsten::CurveLink();
        setEnvelopes(all);
    }

    // slots of the settings moved by the curve edited, or by MOD
    std::vector<int> links() const
    {
        std::vector<int> v;
        for (int i = 0; i < kTargetSlots; ++i)
            if (fEnvs.link[i].curve == fEnvSel)
                v.push_back(i);
        return v;
    }

    // bottom and top of a setting attached: range = 2 slot (bottom) or 2 slot + 1 (top); norm: 0 to 1 over the
    // travel of its knob
    float rangeValue(const int range) const
    {
        const thumpsten::CurveLink& l = fEnvs.link[range / 2];
        return range % 2 == 0 ? l.low : l.high;
    }
    void setRange(const int range, const float value)
    {
        thumpsten::KickEnvelopes all = fEnvs;
        (range % 2 == 0 ? all.link[range / 2].low : all.link[range / 2].high) = value;
        setEnvelopes(all);   // brought back within the range of the setting
    }
    static float rangeToNorm(const int target, const float v) { return thumpstenTargetIsWet(target) ? v : toNorm(target, v); }
    static float rangeFromNorm(const int target, const float n)
    {
        return thumpstenTargetIsWet(target) ? std::fmin(std::fmax(n, 0.0f), 1.0f) : fromNorm(target, n);
    }

    static const char* targetLabel(const int slot)
    {
        static const char* const others[kOtherTargetCount] = {
            "BODY WAVE", "BODY TUNE", "PUNCH LEVEL", "PUNCH TONE", "SWEEP GAIN", "SWEEP END", "SWEEP Q", "SUB DRY",
            "SUB WET", "SUB SPLIT", "MOD DEPTH", "MOD RATE", "OUT LOW CUT", "OUTPUT", "WIDTH", "WIDTH ABOVE" };
        if (slot >= kStageSlots)
            return others[slot - kStageSlots];
        static const char* const names[kStageTargets] = {
            "DRY / WET", "DRIVE", "LOW CUT", "BELL 1 FREQ", "BELL 1 GAIN", "BELL 1 Q", "BELL 2 FREQ", "BELL 2 GAIN", "BELL 2 Q",
            "BELL 3 FREQ", "BELL 3 GAIN", "BELL 3 Q", "BELL 4 FREQ", "BELL 4 GAIN", "BELL 4 Q", "HIGH CUT" };
        return names[slot % kStageTargets];
    }

    static std::string slotText(const int slot)
    {
        if (slot >= kStageSlots)
            return targetLabel(slot);
        return "S" + std::to_string(slot / kStageTargets + 1) + " " + targetLabel(slot);
    }

    static void targetValueText(const int target, const float v, char* const buf, const size_t size)
    {
        if (thumpstenTargetIsWet(target))
        {
            std::snprintf(buf, size, "wet %.0f %%", 100.0f * v);
            return;
        }
        const char* const unit = kThumpstenParams[target].unit;
        if (target == kParamWave)
        {
            static const char* const names[kWaveCount] = { "sine", "tri", "saw", "sqr" };
            const int a = std::min(2, static_cast<int>(v)), mix = static_cast<int>(std::lround(100.0f * (v - a)));
            if (mix % 100 == 0)
                std::snprintf(buf, size, "%s", names[a + mix / 100]);
            else
                std::snprintf(buf, size, "%s>%s %d%%", names[a], names[a + 1], mix);
        }
        else if ((target == kParamPunchLevel || target == kParamSubDry || target == kParamSubWet) && v <= kThumpstenParams[target].min + 1e-3f)
            std::snprintf(buf, size, "off");
        else if (target == kParamModRate || std::strcmp(unit, "oct") == 0 || std::strcmp(unit, "%") == 0)
            std::snprintf(buf, size, "%.*f %s", unit[0] == '%' ? 0 : target == kParamModRate ? 1 : 2, v, unit);
        else if (std::strcmp(unit, "st") == 0)
            std::snprintf(buf, size, "%+.1f st", v);
        else if (std::strcmp(unit, "Hz") == 0)
            frequencyText(v, buf, size);
        else
            std::snprintf(buf, size, std::strcmp(unit, "dB") != 0 ? "Q %.2f" : kThumpstenParams[target].min < 0.0f ? "%+.1f dB" : "%.1f dB", v);
    }

    bool targetBoxShown() const { return fEqStage < 0 && !isVolume(fEnvSel); }

    // panel, left: a row to detach all, then a column per stage and one for the rest of the kick; right: a row per setting attached, its bottom, its
    // top, a cross
    static Rect targetCell(const int column, const int i)
    {
        const float w = (kTargetGridW - 16.0f) / (kStageCount + 1);
        return { kTargetMenu.x + 8.0f + column * w, kTargetMenu.y + 30.0f + kTargetRowH * (1 + i), w, kTargetRowH };
    }
    static Rect detachCell() { return { kTargetMenu.x + 8.0f, kTargetMenu.y + 6.0f, kTargetGridW - 16.0f, kTargetRowH }; }
    static Rect linkRow(const int row)
    {
        return { kTargetMenu.x + kTargetGridW + 8.0f, kTargetMenu.y + 30.0f + kTargetRowH * (1 + row), kTargetMenu.w - kTargetGridW - 16.0f, kTargetRowH };
    }
    static Rect rangeCell(const int row, const int end)
    {
        const Rect r = linkRow(row);
        return { r.x + 126.0f + 100.0f * end, r.y + 1.0f, 94.0f, r.h - 2.0f };
    }

    // slot under (x, y) on the left; kDetachAll; kNoHover: none
    static int slotAt(const float x, const float y)
    {
        if (detachCell().contains(x, y))
            return kDetachAll;
        for (int i = 0; i < kTargetSlots; ++i)
            if (targetCell(i / kStageTargets, i % kStageTargets).contains(x, y))
                return i;
        return kNoHover;
    }

    // bottom or top under (x, y), -1: none
    int rangeAt(const float x, const float y) const
    {
        const std::vector<int> v = links();
        for (int row = 0; row < std::min(kLinkRows, static_cast<int>(v.size())); ++row)
            for (int end = 0; end < 2; ++end)
                if (rangeCell(row, end).contains(x, y))
                    return 2 * v[static_cast<size_t>(row)] + end;
        return -1;
    }

    void targetMotion(const float x, const float y)
    {
        const int hover = slotAt(x, y), range = rangeAt(x, y);
        if (hover == fTargetHover && range == fRangeHover)
            return;
        fTargetHover = hover;
        fRangeHover = range;
        repaint();
    }

    // a click while the panel is open: true if handled (the bottom of the window stays at hand)
    bool targetPanelMouse(const float x, const float y, const MouseEvent& ev)
    {
        if (!kTargetMenu.contains(x, y))
        {
            if (y >= kBottom.y)
                return false;
            fTargetOpen = false;
            repaint();
            return true;
        }
        const int range = rangeAt(x, y);
        if (range >= 0 && ev.button == kMouseButtonRight)
        {
            const int target = thumpstenTarget(range / 2);
            const bool wet = thumpstenTargetIsWet(target);
            const bool hz = !wet && target != kParamModRate && std::strcmp(kThumpstenParams[target].unit, "Hz") == 0;
            std::snprintf(fEditText, sizeof(fEditText), wet || hz ? "%.0f" : "%.2f", wet ? 100.0f * rangeValue(range) : rangeValue(range));
            fRangeEdit = range;
            fEditFresh = true;
            repaint();
            return true;
        }
        if (ev.button != kMouseButtonLeft)
            return true;
        if (range >= 0)
        {
            const bool doubleClick = range == fRangeClick && ev.time - fRangeClickTime < 350;
            fRangeClick = doubleClick ? -1 : range;
            fRangeClickTime = ev.time;
            if (doubleClick)
            {
                const thumpsten::CurveLink l = defaultLink(range / 2);
                setRange(range, range % 2 == 0 ? l.low : l.high);
                return true;
            }
            fRangeDrag = range;
            fRangeNorm = rangeToNorm(thumpstenTarget(range / 2), rangeValue(range));
            fLastY = y;
            repaint();
            return true;
        }
        const std::vector<int> v = links();
        for (int row = 0; row < std::min(kLinkRows, static_cast<int>(v.size())); ++row)
            if (crossRect(linkRow(row)).contains(x, y))
            {
                toggleLink(v[static_cast<size_t>(row)]);
                return true;
            }
        const int slot = slotAt(x, y);
        if (slot == kDetachAll)
            detachAll();
        else if (slot != kNoHover && canAttach(slot))
            toggleLink(slot);
        return true;
    }

    void drawTargetBox()
    {
        if (!targetBoxShown())
            return;
        const Rect& r = kTargetBox;
        const std::vector<int> v = links();
        const float cy = r.y + r.h * 0.5f;
        beginPath();
        roundedRect(r.x, r.y, r.w, r.h, 5);
        fillColor(fT->well);
        fill();
        strokeWidth(1.0f);
        strokeColor(fTargetOpen || v.empty() ? fT->gold : fHover == hoverOf(r) ? fT->hoverEdge : fT->panelEdge);
        stroke();
        const std::string text = (fEnvSel == thumpsten::kEnvMod ? std::string("MOD") : "CURVE " + std::to_string(fEnvSel)) + " MOVES   "
                               + (v.empty() ? std::string("nothing: choose") : v.size() == 1 ? slotText(v[0])
                                                                             : std::to_string(v.size()) + " settings");
        label(r.x + 10, cy, 8.5f, v.empty() ? fT->gold : fT->text, ALIGN_LEFT | ALIGN_MIDDLE, text.c_str(), 0.5f);
        const float ax = r.x + r.w - 12, d = fTargetOpen ? -1.0f : 1.0f;
        beginPath();
        moveTo(ax - 4, cy + 2 * d);
        lineTo(ax + 4, cy + 2 * d);
        lineTo(ax, cy - 3 * d);
        closePath();
        fillColor(fT->dim);
        fill();
        if (v.empty())
            return;
        std::string b;
        if (!envelopeActive(fEnvSel))
            b = "not heard: stage or bell off";
        else if (v.size() == 1)
        {
            char low[32], high[32];
            targetValueText(thumpstenTarget(v[0]), fEnvs.link[v[0]].low, low, sizeof(low));
            targetValueText(thumpstenTarget(v[0]), fEnvs.link[v[0]].high, high, sizeof(high));
            b = std::string("bottom ") + low + ", top " + high;
        }
        else
            for (size_t i = 0; i < v.size() && i < 3; ++i)
                b += (i ? ", " : "") + slotText(v[i]) + (i == 2 && v.size() > 3 ? "..." : "");
        label(r.x + r.w + 10, cy, 8.5f, fT->dim, ALIGN_LEFT | ALIGN_MIDDLE, b.c_str(), 0.3f);
    }

    void drawTargetMenu()
    {
        const Rect& r = kTargetMenu;
        beginPath();
        roundedRect(r.x, r.y, r.w, r.h, 6);
        fillColor(Color(fT->tipBg.red, fT->tipBg.green, fT->tipBg.blue, 1.0f));   // opaque: it covers the knobs
        fill();
        strokeWidth(1.0f);
        strokeColor(fT->tipEdge);
        stroke();
        beginPath();
        moveTo(r.x + kTargetGridW + 0.5f, r.y + 8);
        lineTo(r.x + kTargetGridW + 0.5f, r.y + r.h - 8);
        strokeColor(fT->divider);
        stroke();

        // left: what can be moved; a dot: by this curve
        const Rect all = detachCell();
        if (fTargetHover == kDetachAll)
            menuHighlight(all);
        const std::vector<int> v = links();
        label(all.x + 18, all.y + all.h * 0.5f, 9.5f, v.empty() ? fT->faint : fT->text, ALIGN_LEFT | ALIGN_MIDDLE,
              fEnvSel == thumpsten::kEnvMod ? "DETACH ALL" : "DETACH ALL (the shape of the curve is kept)", 0.5f);
        for (int s = 0; s <= kStageCount; ++s)
        {
            const Rect head = targetCell(s, -1);
            label(head.x + 18, head.y + head.h * 0.5f, 9, fT->dim, ALIGN_LEFT | ALIGN_MIDDLE,
                  s == kStageCount ? "REST OF THE KICK" : ("STAGE " + std::to_string(s + 1)).c_str(), 1.5f);
        }
        for (int i = 0; i < kTargetSlots; ++i)
        {
            const Rect c = targetCell(i / kStageTargets, i % kStageTargets);
            const int owner = fEnvs.link[i].curve;
            const bool mine = owner == fEnvSel, taken = !canAttach(i);
            if (i == fTargetHover && !taken)
                menuHighlight(c);
            const float cy = c.y + c.h * 0.5f;
            beginPath();
            circle(c.x + 9, cy, 3.0f);
            if (mine)
            {
                fillColor(fT->gold);
                fill();
            }
            else if (!taken)
            {
                strokeWidth(1.0f);
                strokeColor(fT->faint);
                stroke();
            }
            label(c.x + 18, cy, 9.5f, taken ? fT->faint : mine ? fT->gold : fT->text, ALIGN_LEFT | ALIGN_MIDDLE,
                  targetLabel(i), 0.5f);
            if (owner >= 0 && !mine)
                label(c.x + c.w - 10, cy, 8, fT->faint, ALIGN_RIGHT | ALIGN_MIDDLE, sourceName(owner).c_str(), 0.3f);
        }

        // right: what is moved, from what to what
        const Rect top = linkRow(-1);
        const float ty = top.y + top.h * 0.5f;
        label(top.x + 6, all.y + all.h * 0.5f, 9.5f, fT->text, ALIGN_LEFT | ALIGN_MIDDLE,
              fEnvSel == thumpsten::kEnvMod ? "MOVED BY MOD" : ("MOVED BY CURVE " + std::to_string(fEnvSel)).c_str(), 0.5f);
        if (v.empty())
        {
            label(top.x + 6, ty, 9, fT->dim, ALIGN_LEFT | ALIGN_MIDDLE, "Click settings on the left: as many as you like.", 0.3f);
            return;
        }
        for (int end = 0; end < 2; ++end)
            label(rangeCell(0, end).x + 47, ty, 9, fT->dim, ALIGN_CENTER | ALIGN_MIDDLE, end == 0 ? "BOTTOM" : "TOP", 1.5f);
        for (int row = 0; row < std::min(kLinkRows, static_cast<int>(v.size())); ++row)
        {
            const Rect c = linkRow(row);
            const int slot = v[static_cast<size_t>(row)];
            const float cy = c.y + c.h * 0.5f;
            label(c.x + 6, cy, 9.5f, linkHeard(slot) ? fT->text : fT->faint, ALIGN_LEFT | ALIGN_MIDDLE, slotText(slot).c_str(), 0.3f);
            for (int end = 0; end < 2; ++end)
            {
                const Rect b = rangeCell(row, end);
                const int range = 2 * slot + end;
                const bool on = range == fRangeHover || range == fRangeDrag || range == fRangeEdit;
                beginPath();
                roundedRect(b.x, b.y, b.w, b.h, 3);
                fillColor(fT->deepWell);
                fill();
                strokeWidth(1.0f);
                strokeColor(on ? fT->gold : fT->panelEdge);
                stroke();
                char t[40];
                if (range == fRangeEdit)
                    std::snprintf(t, sizeof(t), "%s_", fEditText);
                else
                    targetValueText(thumpstenTarget(slot), rangeValue(range), t, sizeof(t));
                label(b.x + b.w * 0.5f, cy, 9.5f, on ? fT->gold : fT->text, ALIGN_CENTER | ALIGN_MIDDLE, t);
            }
            const Rect x = crossRect(c);
            beginPath();
            for (const float d : { -3.0f, 3.0f })
            {
                moveTo(x.x + x.w * 0.5f - 3.0f, cy - d);
                lineTo(x.x + x.w * 0.5f + 3.0f, cy + d);
            }
            strokeWidth(1.4f);
            strokeColor(fT->dim);
            stroke();
        }
        if (static_cast<int>(v.size()) > kLinkRows)
            label(top.x + top.w - 6, all.y + all.h * 0.5f, 9, fT->dim, ALIGN_RIGHT | ALIGN_MIDDLE,
                  ("and " + std::to_string(v.size() - kLinkRows) + " more").c_str(), 0.3f);
    }

    bool envelopeShown() const { return fKick.size() >= 2 && fEnvLength > 0.0; }
    float envSpan() const   // width of the envelope, logical pixels
    {
        return kWave.w * static_cast<float>(fEnvLength / (fKick.size() / sampleRate()));
    }
    float envBottom() const { return kWave.y + kWave.h - 6.0f; }
    float envAmp() const { return kWave.h - 12.0f; }
    float envX(const double u) const { return kWave.x + envSpan() * static_cast<float>(u); }
    float envY(const double g) const { return envBottom() - envAmp() * static_cast<float>(g); }

    // the handle under (x, y): a point (kEnvPoint) or the tension diamond of a segment (kEnvTension,
    // only where the two ends differ: elsewhere the tension does nothing)
    int envelopeHit(const float x, const float y, int& index) const
    {
        index = -1;
        if (!envelopeShown() || fEnvSel == thumpsten::kEnvMod)
            return kEnvNone;
        float best = 8.0f * 8.0f;
        int kind = kEnvNone;
        for (int i = 0; i < cur().count; ++i)
        {
            const float dx = x - envX(cur().u[i]), dy = y - envY(cur().g[i]);
            if (dx * dx + dy * dy <= best)
            {
                best = dx * dx + dy * dy;
                kind = kEnvPoint;
                index = i;
            }
        }
        if (kind != kEnvNone)
            return kind;
        for (int i = 0; i + 1 < cur().count; ++i)
        {
            if (!tensionShown(i))
                continue;
            const double um = 0.5 * (cur().u[i] + cur().u[i + 1]);
            const float dx = x - envX(um), dy = y - envY(cur().at(um));
            if (dx * dx + dy * dy <= 7.0f * 7.0f)
            {
                index = i;
                return kEnvTension;
            }
        }
        return kEnvNone;
    }

    bool tensionShown(const int i) const
    {
        return cur().g[i] != cur().g[i + 1] && envSpan() * (cur().u[i + 1] - cur().u[i]) > 18.0f;
    }

    // a click on the view of the kick: true if handled
    bool envelopeMouse(const float x, const float y, const MouseEvent& ev)
    {
        if (!envelopeShown() || fEnvSel == thumpsten::kEnvMod)
            return false;
        int index;
        const int kind = envelopeHit(x, y, index);
        thumpsten::UserEnvelope e = cur();
        if (ev.button == kMouseButtonRight)
        {
            if (kind != kEnvPoint)
                return false;
            e.erase(index);
            setEnvelope(e);
            fEnvHoverKind = kEnvNone;
            return true;
        }
        if (ev.button != kMouseButtonLeft)
            return false;
        const bool doubleClick = kind == fEnvClickKind && index == fEnvClickIndex && ev.time - fEnvClickTime < 350;
        fEnvClickKind = kind;
        fEnvClickIndex = index;
        fEnvClickTime = ev.time;
        if (doubleClick)
        {
            fEnvClickKind = kEnvNone - 1;   // a third click is a new first one
            if (kind == kEnvPoint && (index == 0 || index == e.count - 1))
                e = thumpsten::UserEnvelope();   // an end: flat, at the top
            else if (kind == kEnvPoint)
                e.erase(index);
            else if (kind == kEnvTension)
                e.t[index] = 0.0f;
            else
            {
                const float u = (x - kWave.x) / envSpan();
                const float g = (envBottom() - y) / envAmp();
                if (u <= 0.0f || u >= 1.0f || e.insert(u, g) < 0)
                    return true;
            }
            setEnvelope(e);
            fEnvHoverKind = kEnvNone;
            return true;
        }
        if (kind == kEnvNone)
            return true;
        fEnvDragKind = kind;
        fEnvDragIndex = index;
        fEnvLastX = x;
        fEnvLastY = y;
        repaint();
        return true;
    }

    // dragging a handle (Shift: fine)
    void envelopeDrag(const float x, const float y, const bool fine)
    {
        const float k = fine ? 0.2f : 1.0f;
        const float dx = (x - fEnvLastX) * k, dy = (y - fEnvLastY) * k;
        fEnvLastX = x;
        fEnvLastY = y;
        thumpsten::UserEnvelope e = cur();
        const int i = fEnvDragIndex;
        if (fEnvDragKind == kEnvPoint)
        {
            if (i > 0 && i < e.count - 1)
                e.u[i] = std::fmin(std::fmax(e.u[i] + dx / envSpan(), e.u[i - 1] + 2.0f * e.kMinGap),
                                   e.u[i + 1] - 2.0f * e.kMinGap);
            e.g[i] = std::fmin(std::fmax(e.g[i] - dy / envAmp(), 0.0f), 1.0f);
        }
        else
        {
            // up: the segment bows up, whatever its direction
            e.t[i] = std::fmin(std::fmax(e.t[i] - dy / 60.0f, -1.0f), 1.0f);
        }
        setEnvelope(e);
    }

    // amplitude of the body made by ATTACK, HOLD and DECAY at u (0 to 1), as in KickVoice::internalSample
    double bodyAmplitude(const double u) const
    {
        const double t = u * fEnvLength, attack = 1e-3 * fValues[kParamAttack];
        if (t < attack)
            return 0.5 - 0.5 * std::cos(M_PI * t / attack);
        return t <= fHoldEnd ? 1.0 : std::pow(10.0, -3.0 * (t - fHoldEnd) / (1e-3 * fValues[kParamDecay]));
    }

    // behind the curve of the body: that amplitude, dashed (it is not edited here), and its product with the curve, the
    // volume the body really has, filled
    void drawBodyAmplitude()
    {
        const float x0 = envX(0.0), x1 = envX(1.0), bottom = envY(0.0);
        const auto at = [&](const float x) { return static_cast<double>(std::fmin(1.0f, (x - x0) / (x1 - x0))); };
        beginPath();
        moveTo(x0, bottom);
        for (float x = x0; x <= x1; x += 1.0f)
            lineTo(x, envY(bodyAmplitude(at(x)) * cur().at(at(x))));
        lineTo(x1, bottom);
        closePath();
        fillColor(Color(fT->gold, transparent(fT->gold), 0.78f));
        fill();

        beginPath();
        float px = x0, py = envY(bodyAmplitude(0.0)), along = 0.0f;
        moveTo(px, py);
        for (float x = x0 + 0.5f; x <= x1; x += 0.5f)
        {
            const float y = envY(bodyAmplitude(at(x)));
            along += std::sqrt((x - px) * (x - px) + (y - py) * (y - py));
            if (std::fmod(along, 10.0f) < 6.0f)
                lineTo(x, y);
            else
                moveTo(x, y);
            px = x;
            py = y;
        }
        strokeWidth(1.5f);
        strokeColor(fT->text);
        stroke();
        // its name, where it has lost half
        const double u = (fHoldEnd + 1e-4 * fValues[kParamDecay]) / fEnvLength;
        if (u < 0.85)
        {
            const float x = envX(u) + 8.0f, y = envY(0.5);
            beginPath();
            roundedRect(x - 5.0f, y - 8.0f, 116.0f, 16.0f, 3);
            fillColor(fT->tipBg);
            fill();
            label(x, y, 8.5f, fT->text, ALIGN_LEFT | ALIGN_MIDDLE, "ATTACK, HOLD, DECAY", 0.5f);
        }
    }

    void drawEnvelope()
    {
        if (!envelopeShown())
            return;
        const Rect& r = kWave;
        const float x0 = envX(0.0), x1 = envX(1.0);
        save();
        scissor(r.x - 8, r.y - 8, r.w + 16, r.h + 16);
        const auto curve = [&](const int k) {
            std::vector<float> c;
            for (float x = x0; x <= x1 + 0.5f; x += 1.0f)
                c.push_back(envY(positionAt(k, std::fmin(1.0, (x - x0) / (x1 - x0)))));
            return c;
        };
        // the other envelopes that do something, thin and faint
        for (int k = 0; k <= thumpsten::kEnvMod; ++k)
        {
            if (k == fEnvSel || !curveOn(k))
                continue;
            const std::vector<float> c = curve(k);
            beginPath();
            moveTo(x0, c[0]);
            for (size_t i = 1; i < c.size(); ++i)
                lineTo(x0 + i, c[i]);
            strokeWidth(1.0f);
            strokeColor(Color(fT->gold, transparent(fT->gold), envelopeActive(k) ? 0.6f : 0.8f));
            stroke();
        }
        if (fEnvSel == thumpsten::kEnvBody)
            drawBodyAmplitude();
        // the envelope edited; above it, what it takes off (shaded); dim on a stage that is off
        const Color line = envelopeActive(fEnvSel) ? fT->gold : fT->faint;
        const float top = envY(1.0);
        const std::vector<float> ys = curve(fEnvSel);
        if (!cur().flat() && fEnvSel == thumpsten::kEnvOutput)
        {
            beginPath();
            moveTo(x0, top);
            for (size_t c = 0; c < ys.size(); ++c)
                lineTo(x0 + c, ys[c]);
            lineTo(x0 + ys.size() - 1, top);
            closePath();
            fillColor(Color(fT->bg0.red, fT->bg0.green, fT->bg0.blue, 0.4f));   // dimmed towards the background
            fill();
        }
        beginPath();
        for (size_t c = 0; c < ys.size(); ++c)
            if (c == 0)
                moveTo(x0, ys[c]);
            else
                lineTo(x0 + c, ys[c]);
        lineJoin(ROUND);
        strokeWidth(1.8f);
        strokeColor(line);
        stroke();
        // tension diamonds, then the points
        for (int i = 0; i + 1 < cur().count; ++i)
        {
            if (!tensionShown(i))
                continue;
            const double um = 0.5 * (cur().u[i] + cur().u[i + 1]);
            const float cx = envX(um), cy = envY(cur().at(um));
            const bool on = (fEnvDragKind == kEnvTension && fEnvDragIndex == i)
                         || (fEnvDragKind == kEnvNone && fEnvHoverKind == kEnvTension && fEnvHoverIndex == i);
            const float d = on ? 5.0f : 3.5f;
            beginPath();
            moveTo(cx, cy - d); lineTo(cx + d, cy); lineTo(cx, cy + d); lineTo(cx - d, cy); closePath();
            fillColor(fT->well);
            fill();
            strokeWidth(1.2f);
            strokeColor(line);
            stroke();
        }
        for (int i = 0; i < cur().count && fEnvSel != thumpsten::kEnvMod; ++i)
        {
            const bool on = (fEnvDragKind == kEnvPoint && fEnvDragIndex == i)
                         || (fEnvDragKind == kEnvNone && fEnvHoverKind == kEnvPoint && fEnvHoverIndex == i);
            beginPath();
            circle(envX(cur().u[i]), envY(cur().g[i]), on ? 5.5f : 4.0f);
            fillColor(on ? fT->hot : line);
            fill();
            strokeWidth(1.0f);
            strokeColor(fT->well);
            stroke();
        }
        if (fEnvDragKind == kEnvPoint || (fEnvDragKind == kEnvNone && fEnvHoverKind == kEnvPoint))
        {
            const int i = fEnvDragKind == kEnvPoint ? fEnvDragIndex : fEnvHoverIndex;
            char b[160];
            const double g = cur().g[i];
            const double ms = cur().u[i] * fEnvLength * 1000.0;
            if (!isVolume(fEnvSel))
            {
                // the values there of the settings moved, three at most
                const std::vector<int> moved = links();
                std::string text;
                for (size_t j = 0; j < moved.size() && j < 3; ++j)
                {
                    char v[32];
                    const thumpsten::CurveLink& l = fEnvs.link[moved[j]];
                    targetValueText(thumpstenTarget(moved[j]), thumpstenCurveValue(thumpstenTarget(moved[j]), g, l.low, l.high), v, sizeof(v));
                    text += std::string("   ") + (moved.size() > 1 ? slotText(moved[j]) + " " : std::string()) + v;
                }
                std::snprintf(b, sizeof(b), "%.0f ms%s%s", ms, text.empty() ? "" : text.c_str(), moved.size() > 3 ? " ..." : "");
            }
            else if (g > 0.0)
                std::snprintf(b, sizeof(b), "%.0f ms  %.1f dB", ms, 20.0 * std::log10(g));
            else
                std::snprintf(b, sizeof(b), "%.0f ms  -inf dB", ms);
            const float lx = std::fmin(envX(cur().u[i]) + 8.0f, r.x + r.w - 80.0f);
            label(lx, std::fmax(envY(g) - 10.0f, r.y + 8.0f), 9, line, ALIGN_LEFT | ALIGN_MIDDLE, b);
        }
        restore();
    }

    // ---- equalizer of a stage, in the place of the kick (kWave): 10 Hz to 20 kHz across, +-27 dB; bands:
    // the low cut, the bells (the first: kParamPeakFreq1...), the high cut

    enum { kEqLowCut = 0, kEqBell1, kEqHighCut = kEqBell1 + 1 + kExtraBells, kEqBands };

    static bool eqIsBell(const int band) { return band > kEqLowCut && band < kEqHighCut; }

    // parameter of the frequency of a band; bell: its gain, then its Q follow
    int eqParam(const int band) const
    {
        const int shape = kShapeParam[fEqStage];   // then drive, low cut, peak freq, gain, Q, high cut
        return band == kEqLowCut ? shape + 2 : band == kEqHighCut ? shape + 6
             : band == kEqBell1 ? shape + 3 : thumpstenBellParam(fEqStage, band - kEqBell1 - 1);
    }

    bool eqBandOn(const int band) const
    {
        const int p = eqParam(band);
        return eqIsBell(band) ? attached(p + 1) || std::fabs(fValues[p + 1]) > 1e-3f : attached(p) || !isOff(p);
    }

    // a filter of stage s is on
    bool eqOn(const int s) const
    {
        const int shape = kShapeParam[s];
        bool on = false;
        for (const int p : { shape + 2, shape + 4, shape + 6 })
            on = on || attached(p) || !isOff(p);
        for (int b = 0; b < kExtraBells; ++b)
            on = on || attached(thumpstenBellParam(s, b) + 1) || std::fabs(fValues[thumpstenBellParam(s, b) + 1]) > 1e-3f;
        return on;
    }

    // heard: the stage is not off nor bypassed
    bool eqHeard(const int stage) const
    {
        return fValues[kShapeParam[stage]] > 0.5f && !fListen.removed(elementOf(kShapeParam[stage]));
    }

    static constexpr float eqOctaves() { return 10.965784f; }   // log2(20000 / 10)
    static float eqX(const float hz) { return kWave.x + kWave.w * std::log2(hz / 10.0f) / eqOctaves(); }
    static float eqY(const float db) { return kWave.y + kWave.h * (0.5f - db / 54.0f); }

    // where the kick starts, for the settings moved by a curve
    void eqHandle(const int band, float& x, float& y) const
    {
        const int p = eqParam(band);
        x = eqX(valueAt(p, 0.0));
        y = eqY(eqIsBell(band) ? valueAt(p + 1, 0.0) : 0.0f);
    }

    // band whose handle is under (x, y), -1: none
    int eqHit(const float x, const float y) const
    {
        int hit = -1;
        float best = 10.0f * 10.0f;
        for (int b = 0; b < kEqBands; ++b)
        {
            float hx, hy;
            eqHandle(b, hx, hy);
            const float d = (x - hx) * (x - hx) + (y - hy) * (y - hy);
            if (d < best)
            {
                best = d;
                hit = b;
            }
        }
        return hit;
    }

    // stage: 0 to 2; -1: the kick again
    void showEq(const int stage)
    {
        fKickDirty = fKickDirty || (stage >= 0 && stage != fEqStage);   // its spectrum
        fEqStage = stage;
        fTargetOpen = fTargetOpen && stage < 0;
        fEqHover = -1;
        fEqClickBand = -2;
        fEnvHoverKind = kEnvNone;
        fHover = -1;
        repaint();
    }

    // start or end of a drag, for the host
    void eqGesture(const int band, const bool start)
    {
        const int p = eqParam(band);
        for (int j = 0; j < (eqIsBell(band) ? 2 : 1); ++j)
            if (!attached(p + j))
                editParameter(p + j, start);
    }

    // a click on the equalizer: true if handled
    bool eqMouse(const float x, const float y, const MouseEvent& ev)
    {
        const int band = eqHit(x, y);
        if (ev.button == kMouseButtonRight)
        {
            if (band < 0)
                return false;
            const int p = eqParam(band);
            if (attached(eqIsBell(band) ? p + 1 : p))
                return true;
            if (eqIsBell(band))
                setOnce(p + 1, 0.0f);
            else
                setOnce(p, band == kEqLowCut ? kThumpstenParams[p].min : kThumpstenParams[p].max);
            return true;
        }
        if (ev.button != kMouseButtonLeft)
            return false;
        const bool doubleClick = band == fEqClickBand && ev.time - fEqClickTime < 350;
        fEqClickBand = doubleClick ? -2 : band;   // a third click is a new first one
        fEqClickTime = ev.time;
        if (doubleClick || (band >= 0 && (ev.mod & kModifierControl)))
        {
            if (band < 0)
                eqPlaceBell(x, y);
            for (int j = 0; band >= 0 && j < (eqIsBell(band) ? kBellParams : 1); ++j)
                if (!attached(eqParam(band) + j))
                    setOnce(eqParam(band) + j, thumpstenStartValue(eqParam(band) + j));
            return true;
        }
        if (band < 0)
            return true;
        fEqDrag = band;
        fEqLastX = x;
        fEqLastY = y;
        eqHandle(band, fEqDragX, fEqDragY);
        eqGesture(band, true);
        repaint();
        return true;
    }

    // the first bell that is off comes at the point
    void eqPlaceBell(const float x, const float y)
    {
        for (int b = kEqBell1; b < kEqHighCut; ++b)
            if (!eqBandOn(b) && !attached(eqParam(b)))
            {
                const int p = eqParam(b);
                setOnce(p, eqFrequency(p, x));
                setOnce(p + 1, eqGain(p + 1, y));
                fEqHover = eqHit(x, y);
                return;
            }
    }

    static float eqFrequency(const int p, const float x)
    {
        return clampValue(p, 10.0f * std::exp2((x - kWave.x) / kWave.w * eqOctaves()));
    }
    static float eqGain(const int p, const float y)
    {
        const float db = clampValue(p, 54.0f * (0.5f - (y - kWave.y) / kWave.h));
        return std::fabs(db) < 0.2f ? 0.0f : db;   // half a pixel: 0 dB, off
    }

    // dragging a handle; its unrounded position is followed: slow (Shift) moves add up
    void eqDrag(const float x, const float y, const bool fine)
    {
        const float k = fine ? 0.2f : 1.0f;
        fEqDragX = std::fmin(std::fmax(fEqDragX + (x - fEqLastX) * k, kWave.x), kWave.x + kWave.w);
        fEqDragY = std::fmin(std::fmax(fEqDragY + (y - fEqLastY) * k, eqY(24.0f)), eqY(-24.0f));
        fEqLastX = x;
        fEqLastY = y;
        const int p = eqParam(fEqDrag);
        if (!attached(p))
            changeValue(p, eqFrequency(p, fEqDragX));
        if (eqIsBell(fEqDrag) && !attached(p + 1))
            changeValue(p + 1, eqGain(p + 1, fEqDragY));
    }

    // a dot in the corner of a button: something is on behind it
    void cornerDot(const Rect& r, const bool selected)
    {
        beginPath();
        circle(r.x + r.w - 5, r.y + r.h * 0.5f, 1.8f);
        fillColor(selected ? fT->onAccent : fT->gold);
        fill();
    }

    // response of the filters of a stage, by those of the engine, over the ranges of the EQ view; step: pixels per point
    void drawResponse(const Rect& r, const int stage, const int step, const float width)
    {
        const int cols = static_cast<int>(r.w) / step + 1;
        const float dx = r.w / (cols - 1);
        std::vector<double> hz(cols), db(cols);
        for (int c = 0; c < cols; ++c)
            hz[c] = 10.0 * std::exp2(c / static_cast<double>(cols - 1) * eqOctaves());
        const auto responseAt = [&](const double u) {
            float p[kParamCount];
            for (int i = 0; i < kParamCount; ++i)
                p[i] = valueAt(i, u);
            thumpsten::KickVoice::stageResponse(p, stage, sampleRate(), hz.data(), db.data(), cols);
        };
        const auto curve = [&]() {
            for (int c = 0; c < cols; ++c)
            {
                const float y = r.y + r.h * (0.5f - static_cast<float>(std::fmax(db[c], -60.0)) / 54.0f);
                if (c == 0)
                    moveTo(r.x, y);
                else
                    lineTo(r.x + c * dx, y);
            }
        };
        const bool heard = eqHeard(stage);
        const Color line = heard ? fT->gold : fT->faint;
        save();
        scissor(r.x, r.y, r.w, r.h);
        // moved by free curves: the response later in the kick, fainter and fainter; then the one at its start
        bool moves = false;
        for (int i = 2; i < kStageTargets; ++i)   // after the dry/wet and the drive
            moves = moves || fEnvs.link[stage * kStageTargets + i].curve >= 0;
        for (int k = moves ? 4 : 0; k > 0; --k)
        {
            responseAt(0.25 * k);
            beginPath();
            curve();
            strokeWidth(width * 0.67f);
            strokeColor(Color(line, transparent(line), 0.35f + 0.13f * k));
            stroke();
        }
        responseAt(0.0);
        beginPath();
        curve();
        lineTo(r.x + r.w, r.y + 0.5f * r.h);
        lineTo(r.x, r.y + 0.5f * r.h);
        closePath();
        if (heard)
        {
            fillColor(fT->waveFill);
            fill();
        }
        beginPath();
        curve();
        lineJoin(ROUND);
        strokeWidth(width);
        strokeColor(line);
        stroke();
        restore();
    }

    // in the frame of a stage: its equalizer, small; a click opens it
    void drawEqButton(const int stage)
    {
        const Rect r = eqRect(stage);
        const bool open = stage == fEqStage;
        plotFrame(r);
        beginPath();
        for (const float hz : { 100.0f, 1000.0f, 10000.0f })
        {
            const float x = r.x + r.w * std::log2(hz / 10.0f) / eqOctaves();
            moveTo(x, r.y);
            lineTo(x, r.y + r.h);
        }
        moveTo(r.x, r.y + 0.5f * r.h);
        lineTo(r.x + r.w, r.y + 0.5f * r.h);
        strokeWidth(1.0f);
        strokeColor(fT->grid);
        stroke();
        drawResponse(r, stage, 2, 1.5f);
        beginPath();
        roundedRect(r.x, r.y, r.w, r.h, 3);
        strokeWidth(open ? 1.6f : 1.0f);
        strokeColor(open ? fT->hot : fHover == hoverOf(r) ? fT->hoverEdge : fT->panelEdge);
        stroke();
        label(r.x + 7, r.y + 10, 9, open ? fT->hot : fT->dim, ALIGN_LEFT | ALIGN_MIDDLE, "EQ", 1);
    }

    void drawEq()
    {
        const Rect& r = kWave;
        plotFrame(r);
        static const float decades[] = { 20.0f, 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f };
        beginPath();
        for (const float hz : decades)
        {
            moveTo(eqX(hz) + 0.5f, r.y);
            lineTo(eqX(hz) + 0.5f, r.y + r.h);
        }
        for (const float hz : decades)
        {
            char b[16];
            std::snprintf(b, sizeof(b), hz >= 1000.0f ? "%gk" : "%g", hz >= 1000.0f ? hz / 1000.0f : hz);
            label(eqX(hz), r.y + r.h + 9, 8, fT->faint, ALIGN_CENTER | ALIGN_MIDDLE, b);
        }
        label(r.x + r.w + 5, r.y + r.h + 9, 8, fT->faint, ALIGN_LEFT | ALIGN_MIDDLE, "Hz");
        for (const float db : { -24.0f, -12.0f, 0.0f, 12.0f, 24.0f })
        {
            moveTo(r.x, eqY(db) + 0.5f);
            lineTo(r.x + r.w, eqY(db) + 0.5f);
        }
        strokeWidth(1.0f);
        strokeColor(fT->grid);
        stroke();
        for (const float db : { -24.0f, -12.0f, 0.0f, 12.0f, 24.0f })
        {
            char b[16];
            std::snprintf(b, sizeof(b), db == 0.0f ? "0 dB" : "%+.0f", db);
            label(r.x + r.w + 13, eqY(db), 8, fT->faint, ALIGN_LEFT | ALIGN_MIDDLE, b);
        }

        drawStageSpectrum();
        const bool heard = eqHeard(fEqStage);
        const Color line = heard ? fT->gold : fT->faint;
        drawResponse(r, fEqStage, 1, 1.8f);

        const int shown = fEqDrag >= 0 ? fEqDrag : fEqHover;
        static const char* const names[kEqBands] = { "L", "1", "2", "3", "4", "H" };
        for (int b = 0; b < kEqBands; ++b)
        {
            float x, y;
            eqHandle(b, x, y);
            const bool on = eqBandOn(b) && heard;
            beginPath();
            circle(x, y, b == shown ? 8.5f : 7.0f);
            fillColor(b == shown ? fT->hot : on ? line : fT->well);
            fill();
            strokeWidth(1.2f);
            strokeColor(on || b == shown ? fT->well : fT->dim);
            stroke();
            label(x, y + 0.5f, 9, b == shown || on ? fT->plot : fT->dim, ALIGN_CENTER | ALIGN_MIDDLE, names[b]);
        }
        char t[160], f[24];
        if (shown >= 0)
        {
            const int p = eqParam(shown);
            frequencyText(valueAt(p, 0.0), f, sizeof(f));
            if (eqIsBell(shown))
                std::snprintf(t, sizeof(t), "BELL %s   %s   %+.1f dB   Q %.2f", names[shown], f, valueAt(p + 1, 0.0), valueAt(p + 2, 0.0));
            else
                std::snprintf(t, sizeof(t), "%s CUT   %s", shown == kEqLowCut ? "LOW" : "HIGH", eqBandOn(shown) ? f : "off");
            for (int j = 0; j < (eqIsBell(shown) ? kBellParams : 1); ++j)
                if (attached(p + j))
                {
                    const size_t n = std::strlen(t);
                    std::snprintf(t + n, sizeof(t) - n, "%s %s", j > 0 && std::strstr(t, "moved") ? "," : "   (start of the kick) moved by", sourceName(fEnvs.curveOf(p + j)).c_str());
                }
        }
        else
            std::snprintf(t, sizeof(t), "%s", heard ? "" : fValues[kShapeParam[fEqStage]] > 0.5f
                          ? "stage bypassed: its equalizer is not heard" : "stage OFF: its equalizer is not heard");
        label(r.x + r.w * 0.5f, r.y + 9, 9.5f, shown >= 0 ? fT->text : fT->dim, ALIGN_CENTER | ALIGN_MIDDLE, t, 0.3f);
    }

    // ---- A / B: the active set is the live parameters, the other one is kept here

    void storeSlot(const int slot)
    {
        Slot& s = fSlots[slot];
        for (int i = 0; i < kParamCount; ++i)
        {
            s.values[i] = fValues[i];
            s.presetValues[i] = fPresetValues[i];
        }
        s.punch = fPunch;
        s.presetPunch = fPresetPunch;
        s.envs = fEnvs;
        s.presetEnvs = fPresetEnvs;
        s.preset = fPreset;
        s.user = fPresetUser;
        s.name = fPresetName;
        s.set = true;
    }

    void switchSlot(const int slot)
    {
        if (slot == fSlot)
            return;
        storeSlot(fSlot);
        fSlot = slot;
        if (!fSlots[slot].set)
            storeSlot(slot);
        const Slot s = fSlots[slot];
        loadValues(s.values);
        for (int i = 0; i < kParamCount; ++i)
            fPresetValues[i] = s.presetValues[i];
        setEnvelopes(s.envs);
        fPresetEnvs = s.presetEnvs;
        takePunch(s.punch);
        fPresetPunch = s.presetPunch;
        fPreset = s.preset;
        fPresetUser = s.user;
        fPresetName = s.name;
        writeABState();
        repaint();
    }

    void copySlot()
    {
        storeSlot(1 - fSlot);
        writeABState();
        repaint();
    }

    void writeABState()
    {
        const Slot& other = fSlots[1 - fSlot];
        std::string text = "slot=" + std::to_string(fSlot) + ";env=" + (other.set ? other.envs : fEnvs).toString()
                         + ";other=";
        bool first = true;
        for (int i = 0; i < kParamCount; ++i)
        {
            if (!thumpstenIsPresetParam(i))
                continue;
            text += std::string(first ? "" : ",") + kThumpstenParams[i].symbol + ":"
                  + ThumpstenUserPresets::number(other.set ? other.values[i] : fValues[i]);
            first = false;
        }
        // last: the name of a file may hold anything
        const float source = other.set ? other.values[kParamPunchSource] : fValues[kParamPunchSource];
        const thumpsten::PunchSamplePtr punch = other.set ? other.punch : fPunch;
        if (std::lround(source) == kPunchSample && punch)
            text += ";punch=" + punch->text;
        setState(kStateKeys[kStateAB], text.c_str());
    }

    // "slot=<0|1>;env=<envelope>;other=<symbol>:<value>,...[;punch=<sample>]" (symbols: the set
    // survives parameters added later; no env: flat)
    void readABState(const char* const value)
    {
        const char* const slot = std::strstr(value, "slot=");
        const char* const other = std::strstr(value, "other=");
        if (slot == nullptr || other == nullptr || (slot[5] != '0' && slot[5] != '1'))
            return;
        float values[kParamCount];
        for (int i = 0; i < kParamCount; ++i)
            values[i] = kThumpstenParams[i].def;
        std::string item;
        bool sourceRead = false;
        std::istringstream list(std::string(other + 6, std::strcspn(other + 6, ";")));
        while (std::getline(list, item, ','))
        {
            const size_t colon = item.find(':');
            if (colon == std::string::npos)
                continue;
            const int i = thumpstenFindParam(item.substr(0, colon).c_str());
            if (i < 0 || !thumpstenIsPresetParam(i))
                continue;
            std::istringstream in(item.substr(colon + 1));
            in.imbue(std::locale::classic());
            float v;
            if (in >> v && std::isfinite(v))
            {
                values[i] = clampValue(i, v);
                sourceRead = sourceRead || i == kParamPunchSource;
            }
        }
        if (!sourceRead && std::lround(values[kParamPunchWave]) == 2)   // before 1.2.0: punch_wave 2 was the sample
        {
            values[kParamPunchSource] = static_cast<float>(kPunchSample);
            values[kParamPunchWave] = static_cast<float>(kWaveSine);
        }
        thumpsten::KickEnvelopes env;
        if (const char* const e = std::strstr(value, "env="))
            env.fromString(std::string(e + 4, std::strcspn(e + 4, ";")).c_str());
        thumpsten::convertOldModulation(values, env);
        fSlot = slot[5] - '0';
        Slot& s = fSlots[1 - fSlot];
        for (int i = 0; i < kParamCount; ++i)
            s.values[i] = s.presetValues[i] = values[i];
        s.envs = s.presetEnvs = env;
        const char* const punch = std::strstr(other, ";punch=");
        s.punch = s.presetPunch = punch != nullptr ? thumpsten::PunchSample::decode(punch + 7) : nullptr;
        s.preset = -1;
        s.user = false;
        s.name = fSlot == 0 ? "Set B" : "Set A";
        s.set = true;
        repaint();
    }

    // loads the settings of the sound: one edit gesture each, remembered to show the "*"
    void loadValues(const float values[kParamCount])
    {
        for (int i = 0; i < kParamCount; ++i)
        {
            if (!thumpstenIsPresetParam(i))
                continue;
            setOnce(i, values[i]);
            fPresetValues[i] = values[i];
        }
        repaint();
    }

    void randomize()
    {
        float values[kParamCount];
        for (int i = 0; i < kParamCount; ++i)
        {
            const ThumpstenParamInfo& q = kThumpstenParams[i];
            if (!thumpstenIsPresetParam(i) || i == kParamClipper)
                values[i] = fValues[i];
            else if (i == kParamOutput || i == kParamModTarget || i == kParamModDepth)
                values[i] = thumpstenStartValue(i);   // the level is not drawn; no former modulation (it has no knob)
            else if (q.integer)
            {
                // no sample loaded: the punch is not the sample
                const int most = i == kParamPunchSource && !fPunch ? kPunchOscillator : static_cast<int>(q.max);
                std::uniform_int_distribution<int> pick(static_cast<int>(q.min), most);
                values[i] = static_cast<float>(pick(fRandom));
            }
            else
            {
                std::uniform_real_distribution<float> draw(0.0f, 1.0f);
                values[i] = clampValue(i, fromNorm(i, draw(fRandom)));
            }
        }
        loadValues(values);
        fPresetEnvs = fEnvs;   // the envelopes and the sample of the punch are kept
        fPresetPunch = fPunch;
        fPreset = -1;
        fPresetUser = false;
        fPresetName = "Random";
    }

    void applyPreset(const int index)
    {
        float p[kParamCount];
        thumpstenApplyPreset(index, p);
        loadValues(p);
        thumpsten::KickEnvelopes e;   // factory presets: their envelopes, or flat
        e.fromString(thumpstenPresetEnvelopes(index));
        setEnvelopes(e);
        fPresetEnvs = fEnvs;
        fPresetPunch = fPunch;   // kept, not used (wave: sine)
        fPreset = index;
        fPresetUser = false;
        fPresetName = kThumpstenPresets[index].name;
    }

    void applyUserPreset(const std::string& name)
    {
        float values[kParamCount];
        thumpsten::KickEnvelopes env;
        std::string punch;
        if (!ThumpstenUserPresets::load(name, values, &env, &punch))
            return;
        loadValues(values);
        takePunch(thumpsten::PunchSample::decode(punch.c_str()));
        fPresetPunch = fPunch;
        setEnvelopes(env);
        fPresetEnvs = env;
        fPreset = -1;
        fPresetUser = true;
        fPresetName = name;
    }

    void stepPreset(const int step)
    {
        fUserNames = ThumpstenUserPresets::list();
        const int n = kThumpstenPresetCount + static_cast<int>(fUserNames.size());
        int pos = fPreset;
        if (fPresetUser)
        {
            pos = kThumpstenPresetCount - 1;
            for (size_t j = 0; j < fUserNames.size(); ++j)
                if (ThumpstenUserPresets::sameName(fUserNames[j], fPresetName))
                    pos = kThumpstenPresetCount + static_cast<int>(j);
        }
        pos = (pos + step + n) % n;
        if (pos < kThumpstenPresetCount)
            applyPreset(pos);
        else
            applyUserPreset(fUserNames[pos - kThumpstenPresetCount]);
    }

    bool isCurrentRow(const MenuRow& m) const
    {
        if (m.kind == kRowFactory)
            return !fPresetUser && fPreset == m.index;
        return m.kind == kRowUser && fPresetUser && ThumpstenUserPresets::sameName(fUserNames[m.index], fPresetName);
    }

    // ---- preset list

    void buildRows()
    {
        fUserNames = ThumpstenUserPresets::list();
        fRows.clear();
        float y = 4.0f;
        const auto add = [&](const int kind, const int index, const float h) {
            fRows.push_back({ kind, index, y, h });
            y += h;
        };
        add(kRowHeader, 0, kMenuHeaderH);
        for (int i = 0; i < kThumpstenPresetCount; ++i)
            add(kRowFactory, i, kMenuItemH);
        add(kRowHeader, 1, kMenuHeaderH + 10.0f);
        if (fUserNames.empty())
            add(kRowNone, 0, kMenuItemH);
        for (size_t j = 0; j < fUserNames.size(); ++j)
            add(kRowUser, static_cast<int>(j), kMenuItemH);
        add(kRowDivider, 0, kMenuDividerH);
        add(kRowSave, 0, kMenuItemH);
        fMenuContentH = y + 4.0f;
        fMenuScroll = std::fmin(fMenuScroll, std::fmax(fMenuContentH - menuVisibleH(), 0.0f));
    }

    static float menuTop() { return kPreset.y + kPreset.h + 4.0f; }

    float menuVisibleH() const { return std::fmin(fMenuContentH, kH - menuTop() - 8.0f); }

    Rect rowRect(const int i) const
    {
        return { kPreset.x, menuTop() + fRows[i].y - fMenuScroll, kPreset.w, fRows[i].h };
    }

    static Rect crossRect(const Rect& r) { return { r.x + r.w - 26.0f, r.y, 26.0f, r.h }; }

    int rowAt(const float x, const float y) const
    {
        const Rect list = { kPreset.x, menuTop(), kPreset.w, menuVisibleH() };
        if (!list.contains(x, y))
            return -1;
        for (int i = 0; i < static_cast<int>(fRows.size()); ++i)
            if (rowRect(i).contains(x, y))
                return i;
        return -1;
    }

    void openMenu()
    {
        fMenuScroll = 0.0f;
        buildRows();
        fMenuOpen = true;
        fMenuHover = fDeleteArmed = -1;
        fMenuOnCross = false;
        repaint();
    }

    void closeMenu()
    {
        fMenuOpen = false;
        fMenuHover = fDeleteArmed = -1;
        repaint();
    }

    void menuClick(const float x, const float y, const bool left)
    {
        const int row = rowAt(x, y);
        if (row < 0)
        {
            closeMenu();
            return;
        }
        if (!left)
            return;
        const MenuRow m = fRows[row];
        if (m.kind == kRowUser && crossRect(rowRect(row)).contains(x, y))
        {
            if (fDeleteArmed == row)
            {
                ThumpstenUserPresets::erase(fUserNames[m.index]);
                buildRows();
                fDeleteArmed = fMenuHover = -1;
            }
            else
                fDeleteArmed = row;
            repaint();
            return;
        }
        if (m.kind == kRowFactory)
        {
            closeMenu();
            applyPreset(m.index);
        }
        else if (m.kind == kRowUser)
        {
            const std::string name = fUserNames[m.index];
            closeMenu();
            applyUserPreset(name);
        }
        else if (m.kind == kRowSave)
        {
            closeMenu();
            startNaming();
        }
    }

    // ---- saving: the name is typed in the preset box

    void startNaming()
    {
        fUserNames = ThumpstenUserPresets::list();
        fNaming = true;
        fNameText = fPresetUser ? fPresetName : std::string();
        fNameError = false;
        repaint();
    }

    void cancelNaming()
    {
        fNaming = false;
        repaint();
    }

    static std::string trimmed(const std::string& s)
    {
        const size_t a = s.find_first_not_of(' ');
        if (a == std::string::npos)
            return std::string();
        return s.substr(a, s.find_last_not_of(' ') - a + 1);
    }

    void commitNaming()
    {
        const std::string name = trimmed(fNameText);
        if (!ThumpstenUserPresets::validName(name) || ThumpstenUserPresets::isFactoryName(name))
            return;
        float values[kParamCount];
        for (int i = 0; i < kParamCount; ++i)
            values[i] = fValues[i];
        if (!ThumpstenUserPresets::save(name, values, fEnvs, punchIsSample() ? punchText(fPunch) : std::string()))
        {
            fNameError = true;
            repaint();
            return;
        }
        for (int i = 0; i < kParamCount; ++i)
            fPresetValues[i] = values[i];
        fPresetEnvs = fEnvs;
        fPresetPunch = fPunch;
        fNaming = false;
        fPreset = -1;
        fPresetUser = true;
        fPresetName = name;
        repaint();
    }

    const char* namingHint(bool& error) const
    {
        const std::string name = trimmed(fNameText);
        error = true;
        if (fNameError)
            return "Could not write the preset file (folder not writable).";
        if (!name.empty() && ThumpstenUserPresets::isFactoryName(name))
            return "This is the name of a factory preset: choose another one.";
        if (!name.empty() && !ThumpstenUserPresets::validName(name))
            return "Invalid name: no dot at the end, not CON, PRN, AUX, NUL, COM1 or LPT1.";
        error = false;
        if (name.empty())
            return "Type a name. Enter: save. Esc: cancel.";
        for (const std::string& other : fUserNames)
            if (ThumpstenUserPresets::sameName(other, name))
                return "Enter: replace your preset of this name. Esc: cancel.";
        return "Enter: save (kept for all projects on this computer). Esc: cancel.";
    }

    bool presetModified() const
    {
        for (int i = 0; i < kParamCount; ++i)
            if (thumpstenIsPresetParam(i) && std::fabs(fValues[i] - fPresetValues[i]) > 1e-4f)
                return true;
        if (punchIsSample() && punchText(fPunch) != punchText(fPresetPunch))
            return true;
        return fEnvs != fPresetEnvs;
    }

    bool editing() const { return fEdit >= 0 || fRangeEdit >= 0; }

    void commitEdit(const bool apply)
    {
        if (fRangeEdit >= 0)
        {
            char* end = nullptr;
            const float v = std::strtof(fEditText, &end);
            if (apply && end != fEditText && std::isfinite(v))
                setRange(fRangeEdit, thumpstenTargetIsWet(thumpstenTarget(fRangeEdit / 2)) ? 0.01f * v : v);   // typed in %
            fRangeEdit = -1;
            repaint();
        }
        if (fEdit < 0)
            return;
        if (apply && fEditText[0] != '\0')
        {
            char* end = nullptr;
            const float v = std::strtof(fEditText, &end);
            if (end != fEditText && std::isfinite(v))
                setOnce(kKnobs[fEdit].param, clampValue(kKnobs[fEdit].param, v));
        }
        fEdit = -1;
        repaint();
    }

    int knobAt(const float x, const float y) const
    {
        for (int i = 0; i < kNumKnobs; ++i)
        {
            const KnobDef& k = kKnobs[i];
            const float dx = x - k.cx, dy = y - k.cy, r = k.r + 8.0f;
            if (knobHidden(i))
                continue;
            if (k.param == kParamTempo)
            {
                if (kTempoBox.contains(x, y))
                    return i;
                continue;
            }
            if (isFader(k.param) ? std::fabs(dx) <= 18.0f && std::fabs(dy) <= r : dx * dx + dy * dy <= r * r)
                return i;
        }
        return -1;
    }

    // value typed with the keyboard: the number in the unit of the parameter
    void formatNumber(const int p, char* buf, const size_t size) const
    {
        const float v = fValues[p];
        const char* const unit = kThumpstenParams[p].unit;
        const char* fmt = "%.2f";
        if (std::strcmp(unit, "Hz") == 0 || std::strcmp(unit, "%") == 0)
            fmt = "%.0f";
        else if (std::strcmp(unit, "ms") == 0)
            fmt = v < 10.0f ? "%.2f" : "%.0f";
        else if (std::strcmp(unit, "dB") == 0 || std::strcmp(unit, "st") == 0 || std::strcmp(unit, "BPM") == 0)
            fmt = "%.1f";
        std::snprintf(buf, size, fmt, v);
    }

    static void frequencyText(const double hz, char* buf, const size_t size)
    {
        if (hz >= 1000.0)
            std::snprintf(buf, size, "%.1f kHz", hz / 1000.0);
        else
            std::snprintf(buf, size, "%.0f Hz", hz);
    }

    static void msText(const double ms, char* buf, const size_t size)
    {
        if (ms < 10.0)
            std::snprintf(buf, size, "%.1f ms", ms);
        else if (ms < 1000.0)
            std::snprintf(buf, size, "%.0f ms", ms);
        else
            std::snprintf(buf, size, "%.2f s", ms / 1000.0);
    }

    // the setting does nothing at this value (moved by a curve: it may do something)
    bool isOff(const int p) const
    {
        if (attached(p))
            return false;
        const float v = fValues[p];
        switch (p)
        {
        case kParamClickLevel: case kParamPunchLevel: case kParamSubDry: case kParamSubWet: return v <= kThumpstenParams[p].min + 1e-3f;
        case kParamPunchTone: return v >= kThumpstenParams[p].max - 1e-3f;
        case kParamPunchDecay: return punchIsSample() && v >= kThumpstenParams[p].max - 1e-3f;
        case kParamLowCut1: case kParamLowCut2: case kParamLowCut3:
            return v <= kThumpstenParams[p].min + 1e-3f;
        case kParamHighCut1: case kParamHighCut2: case kParamHighCut3:
            return v >= kThumpstenParams[p].max - 1e-3f;
        case kParamPeakGain1: case kParamPeakGain2: case kParamPeakGain3: return std::fabs(v) <= 1e-3f;
        case kParamSweepGain: case kParamModAmount: case kParamWidth: return v <= 1e-3f;
        default: return false;
        }
    }

    // short text under a knob; detail: the longer form of the tooltip title
    void valueText(const int p, char* buf, const size_t size, const bool detail) const
    {
        const float v = fValues[p];
        const char* const unit = kThumpstenParams[p].unit;
        if (attached(p))
        {
            std::snprintf(buf, size, detail ? "moved by %s" : "%s", sourceName(fEnvs.curveOf(p)).c_str());
            return;
        }
        if (isOff(p))
        {
            std::snprintf(buf, size, "off");
            return;
        }
        if (p == kParamRelease && v <= kThumpstenParams[p].min + 1e-3f)
        {
            std::snprintf(buf, size, detail ? "as Decay" : "= decay");
            return;
        }
        if (p == kParamWave)
        {
            static const char* const shortName[kWaveCount] = { "sine", "tri", "saw", "square" };
            static const char* const longName[kWaveCount] = { "sine", "triangle", "saw", "square" };
            const int a = std::min(kWaveCount - 2, static_cast<int>(v));
            const float mix = v - a;
            if (mix < 0.005f || mix > 0.995f)
                std::snprintf(buf, size, "%s", (detail ? longName : shortName)[mix < 0.5f ? a : a + 1]);
            else if (detail)
                std::snprintf(buf, size, "%.0f %% %s, %.0f %% %s", 100.0f * (1.0f - mix), longName[a],
                              100.0f * mix, longName[a + 1]);
            else
                std::snprintf(buf, size, "%s>%s %.0f%%", shortName[a], shortName[a + 1], 100.0f * mix);
            return;
        }
        if (p == kParamTune)
        {
            if (detail)
            {
                char n[16];
                noteName(fNote, n, sizeof(n));
                std::snprintf(buf, size, "%+.1f st (%s: %.2f Hz)", v, n, thumpsten::midiToHz(fNote) * std::pow(2.0, v / 12.0));
            }
            else
                std::snprintf(buf, size, "%+.1f st", v);
            return;
        }
        if (p == kParamPunchShift || p == kParamModRate)
        {
            std::snprintf(buf, size, p == kParamPunchShift ? "%+.1f ms" : "%.1f Hz", v);
            return;
        }
        if (p == kParamPitchCurve && detail)
        {
            std::snprintf(buf, size, "%.0f %% (%s)", v, v < 33.0f ? "fast in Hz" : v > 67.0f ? "even in octaves" : "between");
            return;
        }
        if (p == kParamDrive1 || p == kParamDrive2 || p == kParamDrive3)
        {
            std::snprintf(buf, size, "%.1f dB", v);
            return;
        }
        if (std::strcmp(unit, "Hz") == 0)
            frequencyText(v, buf, size);
        else if (std::strcmp(unit, "BPM") == 0)
            std::snprintf(buf, size, "%.1f BPM", v);
        else if (std::strcmp(unit, "ms") == 0)
            msText(v, buf, size);
        else if (std::strcmp(unit, "dB") == 0)
            std::snprintf(buf, size, "%+.1f dB", v);
        else if (std::strcmp(unit, "st") == 0)
            std::snprintf(buf, size, detail ? "%+.2f semitones" : "%+.1f st", v);
        else if (std::strcmp(unit, "%") == 0)
            std::snprintf(buf, size, "%.0f %%", v);
        else
            std::snprintf(buf, size, "%.2f", v);
    }

    bool liveMode() const { return fValues[kParamMode] > 0.5f; }

    // element of the kick a setting belongs to; -1: none (the settings of the whole kick)
    static int elementOf(const int p)
    {
        if (p >= kParamWave && p <= kParamDecay)
            return thumpsten::kElementBody;
        if ((p >= kParamPunchLevel && p <= kParamPunchTone) || p == kParamPunchShift || p == kParamPunchTrack)
            return thumpsten::kElementPunch;
        if ((p >= kParamClickLevel && p <= kParamClickTone) || p == kParamClickRoute
            || p == kParamClickStereo)
            return thumpsten::kElementClick;
        if (p == kParamSubDry)
            return thumpsten::kElementSub;
        if (p >= kParamSweepGain && p <= kParamSweepQ)
            return thumpsten::kElementSweep;
        static const int stages[3] = { thumpsten::kElementStage1, thumpsten::kElementStage2, thumpsten::kElementStage3 };
        for (int s = 0; s < 3; ++s)
            if ((p >= kShapeParam[s] && p < kShapeParam[s] + kStageParamCount)
                || (p >= thumpstenBellParam(s, 0) && p < thumpstenBellParam(s, kExtraBells)) || p == kParamEqPre1 + s)
                return stages[s];
        return -1;
    }

    // knobs without effect with the other settings: drawn faint
    bool knobActive(const int k) const
    {
        const int p = kKnobs[k].param;
        // the body also makes the sub
        const bool sub = elementOf(p) == thumpsten::kElementBody && !isOff(kParamSubDry)
                      && !fListen.removed(thumpsten::kElementSub);
        if (fListen.removed(elementOf(p)) && !sub)
            return false;
        const bool live = liveMode();
        const bool sustain = live && fValues[kParamSustain] > 0.5f;
        for (int st = 0; st < 3; ++st)
        {
            const int shape = kShapeParam[st];
            if (p <= shape || p >= shape + kStageParamCount)
                continue;
            if (fValues[shape] < 0.5f)
                return false;   // stage off
            return true;
        }
        switch (p)
        {
        case kParamClickDecay:
        case kParamClickTone: return !isOff(kParamClickLevel);
        case kParamPunchStart:
        case kParamPunchEnd:
        case kParamPunchTime: return !punchIsSample() && !punchIsNoise() && !isOff(kParamPunchLevel);
        case kParamPunchDecay:
        case kParamPunchShift: return !isOff(kParamPunchLevel);
        case kParamSweepStart:
        case kParamSweepTime: return !isOff(kParamSweepGain);
        case kParamGlide:
        case kParamRelease: return sustain;
        case kParamGlideTime: return sustain && fValues[kParamGlide] != 0.0f;
        case kParamPortamento: return live && fValues[kParamLegato] > 0.5f;
        case kParamBend: return live;
        default: return needsMet(p);
        }
    }

    void label(const float x, const float y, const float size, const Color& c, const int align,
               const char* str, const float spacing = 0.0f)
    {
        if (str == nullptr || str[0] == '\0')
            return;   // empty note or name: nothing to draw (NanoVG::text asserts on it)
        fontFaceId(fFont);
        fontSize(size);
        textLetterSpacing(spacing);
        fillColor(c);
        textAlign(align);
        text(x, y, str, nullptr);
    }

    void panel(const Rect& r)
    {
        beginPath();
        rect(r.x - 10, r.y - 10, r.w + 20, r.h + 24);
        roundedRect(r.x, r.y, r.w, r.h, 8);
        pathWinding(CW);
        fillPaint(boxGradient(r.x, r.y + 3, r.w, r.h, 10, 14, fT->panelShadow, transparent(fT->panelShadow)));
        fill();
        beginPath();
        roundedRect(r.x, r.y, r.w, r.h, 8);
        fillPaint(linearGradient(r.x, r.y, r.x, r.y + r.h, fT->panel0, fT->panel1));
        fill();
        strokeWidth(1.0f);
        strokeColor(fT->panelEdge);
        stroke();
    }

    void sectionTitle(const Rect& r, const char* number, const char* title, const char* subtitle, const int element = -1)
    {
        const float cx = r.x + 18, cy = r.y + 17;
        beginPath();
        circle(cx, cy, 8.5f);
        fillPaint(linearGradient(0, cy - 8, 0, cy + 8, fT->hot, fT->deep));
        fill();
        label(cx, cy + 0.5f, 10, fT->onAccent, ALIGN_CENTER | ALIGN_MIDDLE, number);
        label(cx + 15, cy, 11, fT->text, ALIGN_LEFT | ALIGN_MIDDLE, title, 2);
        label(element < 0 ? r.x + r.w - 12 : listenRect(element).x - 8, cy, 9, fT->faint,
              ALIGN_RIGHT | ALIGN_MIDDLE, subtitle, 0.5f);
        if (element < 0)
            return;
        const Rect b = listenRect(element);
        const int state = fListen.state[element];
        if (element >= thumpsten::kSourceCount)
        {
            button(b, state != thumpsten::Listening::kOn, "BYP", 8.5f);
            return;
        }
        button({ b.x, b.y, 19, b.h }, state == thumpsten::Listening::kMuted, "M", 8.5f);
        button({ b.x + 21, b.y, 19, b.h }, state == thumpsten::Listening::kSolo, "S", 8.5f);
    }

    void divider(const float x0, const float x1, const float y)
    {
        beginPath();
        moveTo(x0, y + 0.5f);
        lineTo(x1, y + 0.5f);
        strokeWidth(1.0f);
        strokeColor(fT->divider);
        stroke();
    }

    // arrow in the gap between two sections: the signal goes from left to right
    void flowArrow(const float x, const float y)
    {
        beginPath();
        moveTo(x - 3, y - 7);
        lineTo(x + 4, y);
        lineTo(x - 3, y + 7);
        closePath();
        fillColor(fT->arrow);
        fill();
    }

    int hoverOf(const Rect& r) const
    {
        for (int z = 0; z < kNumZones; ++z)
            if (kZones[z].r.x == r.x && kZones[z].r.y == r.y)
                return kHoverZoneBase + z;
        return -2;
    }

    void button(const Rect& r, const bool on, const char* str, const float size = 11.0f)
    {
        beginPath();
        roundedRect(r.x, r.y, r.w, r.h, 5);
        fillPaint(linearGradient(r.x, r.y, r.x, r.y + r.h, on ? fT->btnOn0 : fT->btnOff0, on ? fT->btnOn1 : fT->btnOff1));
        fill();
        strokeWidth(1.0f);
        strokeColor(on ? fT->btnOnEdge : fHover == hoverOf(r) ? fT->hoverEdge : fT->panelEdge);
        stroke();
        if (str)
            label(r.x + r.w * 0.5f, r.y + r.h * 0.5f, size, on ? fT->onAccent : fT->dim, ALIGN_CENTER | ALIGN_MIDDLE, str, 1);
    }

    // a toggle: LED on the left
    void toggleButton(const Rect& r, const bool on, const char* str, const float size = 10.0f)
    {
        button(r, false, nullptr);
        led(r.x + 13, r.y + r.h * 0.5f, on);
        label(r.x + r.w * 0.5f + 8, r.y + r.h * 0.5f, size, on ? fT->text : fT->dim, ALIGN_CENTER | ALIGN_MIDDLE, str, 1);
    }

    void led(const float x, const float y, const bool on)
    {
        if (on)
        {
            beginPath();
            circle(x, y, 9);
            fillPaint(radialGradient(x, y, 2, 9, fT->ledGlow, fT->ledGlowEnd));
            fill();
        }
        beginPath();
        circle(x, y, 3.5f);
        fillColor(on ? fT->ledOn : fT->ledOff);
        fill();
    }

    void segmented(const Rect& r, const char* const* labels, const int count, const int selected, const float size)
    {
        const float sw = r.w / count;
        beginPath();
        roundedRect(r.x, r.y, r.w, r.h, 5);
        fillColor(fT->well);
        fill();
        strokeWidth(1.0f);
        strokeColor(fHover == hoverOf(r) ? fT->hoverEdge : fT->panelEdge);
        stroke();
        for (int i = 0; i < count; ++i)
        {
            if (i == selected)
            {
                beginPath();
                roundedRect(r.x + i * sw + 1.5f, r.y + 1.5f, sw - 3.0f, r.h - 3.0f, 4);
                fillPaint(linearGradient(0, r.y, 0, r.y + r.h, fT->sel0, fT->sel1));
                fill();
            }
            label(r.x + (i + 0.5f) * sw, r.y + r.h * 0.5f, size, i == selected ? fT->onAccent : fT->dim,
                  ALIGN_CENTER | ALIGN_MIDDLE, labels[i], 0.5f);
        }
    }

    // ------------------------------------------------------------------ parts

    void drawBackground()
    {
        const float h = logicalH();
        beginPath();
        rect(0, 0, kW, h);
        fillPaint(linearGradient(0, 0, 0, h, fT->bg1, fT->bg0));
        fill();
        beginPath();
        rect(0, 0, kW, h);
        fillPaint(radialGradient(kW * 0.5f, h + 80, 40, 600, fT->bgGlow, transparent(fT->bgGlow)));
        fill();

        const Rect* const top[7] = { &kSecBody, &kSecPunch, &kSecClick, &kSecSub, &kSecMod, &kSecPlay, &kSecOut };
        for (const Rect* r : top)
            panel(*r);
        const Rect* const chain[4] = { &kSecStage[0], &kSecSweep, &kSecStage[1], &kSecStage[2] };
        for (int i = 0; i < 4; ++i)
        {
            panel(*chain[i]);
            if (i < 3)
                flowArrow(chain[i]->x + chain[i]->w + 5, chain[i]->y + chain[i]->h * 0.5f);
        }
        flowArrow(kSecOut.x - 5, kSecOut.y + kSecOut.h * 0.5f);   // -> 9
        panel(kBottom);
        if (fKeysShown)
            panel(kKeysPanel);
    }

    void drawHeader()
    {
        beginPath();
        rect(0, 0, kW, 56);
        fillPaint(linearGradient(0, 0, 0, 56, fT->header0, fT->header1));
        fill();
        beginPath();
        moveTo(0, 56.5f);
        lineTo(kW, 56.5f);
        strokeColor(fT->headerLine);
        strokeWidth(1.0f);
        stroke();

        fontFaceId(fFont);
        fontSize(30);
        textLetterSpacing(5);
        textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
        fontBlur(10);
        fillColor(fT->brandGlow);
        text(26, 29, "THUMPSTEN", nullptr);
        fontBlur(0);
        fillPaint(linearGradient(0, 14, 0, 44, fT->ledOn, fT->hot));
        text(26, 29, "THUMPSTEN", nullptr);
        label(262, 31, 10, fT->dim, ALIGN_LEFT | ALIGN_MIDDLE, "KICK GENERATOR", 3);

        // preset drop-down box
        beginPath();
        roundedRect(kPreset.x, kPreset.y, kPreset.w, kPreset.h, 5);
        fillColor(fT->well);
        fill();
        strokeWidth(1.0f);
        strokeColor(fMenuOpen || fNaming ? fT->gold : fHover == hoverOf(kPreset) ? fT->hoverEdge : fT->panelEdge);
        stroke();
        char name[64];
        if (fNaming)
        {
            std::snprintf(name, sizeof(name), "%s_", fNameText.c_str());
            label(kPreset.x + 12, kPreset.y + kPreset.h * 0.5f, 12, fT->gold, ALIGN_LEFT | ALIGN_MIDDLE, name, 0.5f);
        }
        else
        {
            std::snprintf(name, sizeof(name), "%s%s", fPresetName.c_str(), presetModified() ? " *" : "");
            label(kPreset.x + 12, kPreset.y + kPreset.h * 0.5f, 12, fT->text, ALIGN_LEFT | ALIGN_MIDDLE, name, 0.5f);
        }
        const float ax = kPreset.x + kPreset.w - 14, ay = kPreset.y + kPreset.h * 0.5f, d = fMenuOpen ? -1.0f : 1.0f;
        beginPath();
        moveTo(ax - 5, ay - 2.5f * d);
        lineTo(ax + 5, ay - 2.5f * d);
        lineTo(ax, ay + 3.5f * d);
        closePath();
        fillColor(fMenuOpen ? fT->gold : fT->dim);
        fill();

        const char* const ab[2] = { "A", "B" };
        segmented(kAB, ab, 2, fSlot, 11);
        button(kCopy, false, fSlot == 0 ? "A>B" : "B>A", 9);
        segmented(kTheme, kThemeNames, ThumpstenPrefs::kThemeCount, fTheme, 9);
        button(kRandom, false, "RANDOM", 9);
        button(kKeysBtn, fKeysShown, "KEYS", 9);
        if (fListen.any())
            button(kAllOn, true, "ALL ON", 9);
    }

    void drawKeyboard()
    {
        // white keys, then the black ones over them; piano colours, a little darker in FORGE
        const bool forge = fTheme == ThumpstenPrefs::kThemeForge;
        for (int pass = 0; pass < 2; ++pass)
            for (int n = kKeyLow; n <= kKeyHigh; ++n)
            {
                const bool black = isBlack(n);
                if (black != (pass == 1))
                    continue;
                const Rect r = keyRect(n);
                const bool down = n == fKeyNote;
                beginPath();
                if (black)
                    roundedRect(r.x, r.y, r.w, r.h, 3);
                else
                    roundedRect(r.x + 1, r.y, r.w - 2, r.h, 4);
                if (down)
                    fillPaint(linearGradient(r.x, r.y, r.x, r.y + r.h, fT->btnOn0, fT->btnOn1));
                else if (black)
                    fillPaint(linearGradient(r.x, r.y, r.x, r.y + r.h, forge ? Color(44, 44, 50) : Color(70, 72, 80),
                                             forge ? Color(14, 14, 16) : Color(34, 35, 40)));
                else
                    fillPaint(linearGradient(r.x, r.y, r.x, r.y + r.h, forge ? Color(206, 206, 212) : Color(253, 253, 254),
                                             forge ? Color(170, 170, 178) : Color(228, 229, 234)));
                fill();
                strokeWidth(1.0f);
                strokeColor(down ? fT->btnOnEdge : fT->panelEdge);
                stroke();
                if (n == fNote)   // NOTE: a dot near the bottom of the key
                {
                    beginPath();
                    circle(r.x + r.w * 0.5f, r.y + r.h - (black ? 8 : 10), 3);
                    fillColor(down ? fT->onAccent : fT->hot);
                    fill();
                }
                if (n % 12 == 0)   // octave names on the C keys
                {
                    char b[8];
                    noteName(n, b, sizeof(b));
                    label(r.x + r.w * 0.5f, r.y + r.h - 22, 9, down ? fT->onAccent : Color(96, 96, 104), ALIGN_CENTER | ALIGN_MIDDLE, b);
                }
            }
    }

    void drawKnobs(const int param0, const int param1)
    {
        for (int k = 0; k < kNumKnobs; ++k)
            if (kKnobs[k].param >= param0 && kKnobs[k].param <= param1 && !knobHidden(k))
                drawKnob(k);
    }

    // zones drawn now (some share their place)
    bool zoneShown(const int z) const
    {
        switch (z)
        {
        case kZonePunchFile: return punchIsSample();
        case kZonePunchWave: case kZonePunchTrack: return !punchIsSample();
        case kZoneAllOn: return fListen.any();
        case kZoneWave: case kZoneEnvSel: return fEqStage < 0;
        case kZoneEqPlot: return fEqStage >= 0;
        case kZoneTarget: return targetBoxShown();
        case kZoneAudition: case kZoneTempo: return fStandalone;
        default: return true;
        }
    }

    // wave WAV: the sample is drawn in the place of START and END, SHIFT in that of TIME
    bool knobHidden(const int k) const
    {
        const int p = kKnobs[k].param;
        if (p == kParamPunchShift)
            return !punchIsSample();
        if (p == kParamTempo)
            return !fStandalone || hostTempo();   // of the host: shown, not set
        return punchIsSample() && (p == kParamPunchStart || p == kParamPunchEnd || p == kParamPunchTime);
    }

    // number box of the tempo: that of the host (greyed, not set here) or that of the user
    void drawTempo()
    {
        int k = 0;
        while (kKnobs[k].param != kParamTempo)
            ++k;
        const bool host = hostTempo(), active = k == fDrag || k == fEdit;
        const Rect& r = kTempoBox;
        if (host)
            globalAlpha(0.5f);
        beginPath();
        roundedRect(r.x, r.y, r.w, r.h, 5);
        fillColor(fT->well);
        fill();
        strokeWidth(1.0f);
        strokeColor(active ? fT->gold : k == fHover || fHover == hoverOf(r) ? fT->hoverEdge : fT->panelEdge);
        stroke();
        char b[32];
        if (k == fEdit)
            std::snprintf(b, sizeof(b), "%s_", fEditText);
        else
            std::snprintf(b, sizeof(b), "%.5g BPM", 0.1 * std::round(10.0 * fValues[host ? kParamHostTempo : kParamTempo]));
        label(r.x + r.w * 0.5f, r.y + r.h * 0.5f, 11, active ? fT->gold : fT->text,
              ALIGN_CENTER | ALIGN_MIDDLE, b);
        if (host)
            globalAlpha(1.0f);
    }

    void drawPunchFile()
    {
        const Rect& r = kPunchFile;
        const bool hover = fHover == hoverOf(r);
        beginPath();
        roundedRect(r.x, r.y, r.w, r.h, 5);
        fillColor(fT->plot);
        fill();
        strokeWidth(1.0f);
        strokeColor(hover ? fT->hoverEdge : fT->panelEdge);
        stroke();
        if (!fPunch)
        {
            label(r.x + r.w * 0.5f, r.y + r.h * 0.5f, 10, fT->text, ALIGN_CENTER | ALIGN_MIDDLE, "click: load a WAV file");
            return;
        }
        // waveform: min and max of each column
        const int columns = static_cast<int>(r.w) - 12, channels = fPunch->stereo() ? 2 : 1;   // left above right
        beginPath();
        for (int k = 0; k < channels * columns; ++k)
        {
            const int c = k % columns, right = k / columns;
            const std::vector<float>& w = fPunch->channel(right ? 1 : -1)->wave;
            const float cy = r.y + (channels == 1 ? 29.0f : right ? 42.0f : 16.0f), half = channels == 1 ? 24.0f : 12.0f;
            const size_t a = w.size() * static_cast<size_t>(c) / static_cast<size_t>(columns);
            const size_t b = std::max(a + 1, w.size() * static_cast<size_t>(c + 1) / static_cast<size_t>(columns));
            float lo = w[a], hi = w[a];
            for (size_t i = a; i < b && i < w.size(); ++i)
            {
                lo = std::fmin(lo, w[i]);
                hi = std::fmax(hi, w[i]);
            }
            moveTo(r.x + 6.5f + c, cy - half * hi - 0.5f);
            lineTo(r.x + 6.5f + c, cy - half * lo + 0.5f);
        }
        strokeWidth(1.0f);
        strokeColor(fT->waveLine);
        stroke();
        // the start cut by SHIFT, dimmed
        const float cut = std::fmin(1.0f, static_cast<float>(-fValues[kParamPunchShift] * 1e-3 / fPunch->seconds()));
        if (cut > 0.0f)
        {
            Color veil(fT->plot);
            veil.alpha = 0.75f;
            beginPath();
            rect(r.x + 6, r.y + 3, columns * cut, 52);
            fillColor(veil);
            fill();
            beginPath();
            moveTo(r.x + 6 + columns * cut, r.y + 4);
            lineTo(r.x + 6 + columns * cut, r.y + 54);
            strokeColor(fT->gold);
            stroke();
        }
        char ms[24];
        std::snprintf(ms, sizeof(ms), "%.0f ms", 1000.0 * fPunch->seconds());
        label(r.x + r.w - 6, r.y + r.h - 9, 9, fT->dim, ALIGN_RIGHT | ALIGN_MIDDLE, ms);
        save();
        intersectScissor(r.x + 6, r.y, r.w - 54, r.h);
        label(r.x + 6, r.y + r.h - 9, 9, fT->text, ALIGN_LEFT | ALIGN_MIDDLE, fPunch->name.c_str());
        restore();
    }

    void routeSelector(const Rect& r, const int param)
    {
        int route = 0;
        while (route < kRouteCount - 1 && kRouteOrder[route] != std::lround(fValues[param]))
            ++route;
        segmented(r, kRouteLabels, kRouteCount, route, 8.5f);
    }

    void drawTopSections()
    {
        sectionTitle(kSecBody, "1", "BODY", "main oscillator", thumpsten::kElementBody);
        drawKnobs(kParamWave, kParamPitchCurve);
        drawKnobs(kParamAttack, kParamFade);
        sectionTitle(kSecPunch, "2", "PUNCH",
                     punchIsSample() ? "from a WAV file" : punchIsNoise() ? "white noise" : "own oscillator",
                     thumpsten::kElementPunch);
        const bool punchOn = !isOff(kParamPunchLevel);
        if (!punchOn)
            globalAlpha(0.35f);
        segmented(kPunchSource, kPunchSourceLabels, kPunchSourceCount,
                  static_cast<int>(std::lround(fValues[kParamPunchSource])), 9);
        if (!punchIsSample())
        {
            segmented(kPunchWave, kWaveLabels, kPunchWaveCount, static_cast<int>(std::lround(fValues[kParamPunchWave])), 8.5f);
            if (punchIsNoise() && punchOn)
                globalAlpha(0.35f);   // no pitch
            toggleButton(kPunchTrack, fValues[kParamPunchTrack] > 0.5f, "NOTE", 8.5f);
            globalAlpha(punchOn ? 1.0f : 0.35f);
        }
        routeSelector(kPunchRoute, kParamPunchRoute);
        if (!punchOn)
            globalAlpha(1.0f);
        drawKnobs(kParamPunchLevel, kParamPunchTone);
        drawKnobs(kParamPunchShift, kParamPunchShift);
        if (punchIsSample())
            drawPunchFile();
        sectionTitle(kSecClick, "3", "CLICK", "", thumpsten::kElementClick);
        const bool clickOn = !isOff(kParamClickLevel) && !fListen.removed(thumpsten::kElementClick);
        if (!clickOn)
            globalAlpha(0.35f);
        routeSelector(kClickRoute, kParamClickRoute);
        toggleButton(kClickStereo, fValues[kParamClickStereo] > 0.5f, "STEREO", 9);
        if (!clickOn)
            globalAlpha(1.0f);
        drawKnobs(kParamClickLevel, kParamClickTone);
        sectionTitle(kSecSub, "4", "SUB", "", thumpsten::kElementSub);
        drawKnobs(kParamSubDry, kParamSubSplit);
        drawKnobs(kParamSubWet, kParamSubWet);
        drawModulation();
    }

    void drawMeter()
    {
        const float db = fValues[kParamLevel];
        const float y = kMeterY - kMeterH * 0.5f;
        label(kMeterX, kMeterY - 12, 9, fT->dim, ALIGN_LEFT | ALIGN_MIDDLE, "LEVEL", 1.5f);
        beginPath();
        roundedRect(kMeterX, y, kMeterW, kMeterH, 2);
        fillColor(fT->deepWell);
        fill();
        strokeWidth(1.0f);
        strokeColor(fT->meterEdge);
        stroke();
        const float f = std::fmin(std::fmax((db + 60.0f) / 66.0f, 0.0f), 1.0f);
        if (f > 0.002f)
        {
            beginPath();
            roundedRect(kMeterX + 1.5f, y + 1.5f, (kMeterW - 3.0f) * f, kMeterH - 3.0f, 1.5f);
            fillPaint(linearGradient(kMeterX, 0, kMeterX + kMeterW, 0, fT->deep, db > 0.0f ? fT->ledOn : fT->hot));
            fill();
        }
        const float x0 = kMeterX + 1.5f + (kMeterW - 3.0f) * (60.0f / 66.0f);
        beginPath();
        moveTo(x0 + 0.5f, y - 2);
        lineTo(x0 + 0.5f, y + kMeterH + 2);
        strokeColor(fT->gridZero);
        stroke();
        char b[16];
        std::snprintf(b, sizeof(b), db <= -59.9f ? "-inf" : "%.1f", db);
        label(kMeterX + kMeterW + 6, kMeterY, 9.5f, db > 0.0f ? fT->gold : fT->dim, ALIGN_LEFT | ALIGN_MIDDLE, b);
    }

    void drawModulation()
    {
        const bool on = modulating();
        sectionTitle(kSecMod, "~", "MOD", "tail");
        // what it moves: a click opens the panel
        std::vector<int> v;
        for (int i = 0; i < kTargetSlots; ++i)
            if (fEnvs.link[i].curve == thumpsten::kEnvMod)
                v.push_back(i);
        std::string text = v.empty() ? "MOVES..." : v.size() == 1 ? slotText(v[0]) : std::to_string(v.size()) + " SETTINGS";
        if (oldModulation())
            text = "S" + std::to_string(std::lround(fValues[kParamModTarget]) + 1) + " BELL 1 FREQ";
        button(kModBox, fEqStage < 0 && fEnvSel == thumpsten::kEnvMod, text.c_str(), 8.5f);
        drawKnobs(kParamModRate, kParamModRate);
        drawKnobs(kParamModAmount, kParamModAmount);
        // why nothing is heard
        const char* const why = oldModulation() ? "former MOD: click" : !on ? "moves nothing yet"
                              : envelopeActive(thumpsten::kEnvMod) ? "" : "stage or bell off";
        label(kSecMod.x + kSecMod.w * 0.5f, kModBox.y + kModBox.h + 11, 9.5f, fT->gold, ALIGN_CENTER | ALIGN_MIDDLE, why, 0.3f);
    }

    void drawPlaySection()
    {
        const Rect& r = kSecPlay;
        const float cx = r.x + 17, cy = r.y + 17;
        beginPath();   // a "play" triangle instead of a number: not part of the signal
        circle(cx, cy, 8.5f);
        fillPaint(linearGradient(0, cy - 8, 0, cy + 8, fT->hot, fT->deep));
        fill();
        beginPath();
        moveTo(cx - 2.5f, cy - 4.5f);
        lineTo(cx + 4.5f, cy);
        lineTo(cx - 2.5f, cy + 4.5f);
        closePath();
        fillColor(fT->onAccent);
        fill();
        label(cx + 15, cy, 11, fT->text, ALIGN_LEFT | ALIGN_MIDDLE, "PLAY", 2);
        label(r.x + r.w - 12, cy, 9, fT->faint, ALIGN_RIGHT | ALIGN_MIDDLE, "glide, release: in the presets", 0.5f);

        static const char* const modes[2] = { "RENDERED", "LIVE" };
        const bool live = liveMode();
        segmented(kMode, modes, 2, live ? 1 : 0, 10);
        if (!live)
            globalAlpha(0.35f);
        toggleButton(kSustain, fValues[kParamSustain] > 0.5f, "SUSTAIN", 9.5f);
        toggleButton(kLegato, fValues[kParamLegato] > 0.5f, "LEGATO", 9.5f);
        if (!live)
            globalAlpha(1.0f);
        drawKnobs(kParamGlide, kParamBend);

        char b[160];
        if (!live)
            std::snprintf(b, sizeof(b), "each kick replayed from a buffer computed in advance");
        else
        {
            char t[24];
            msText(1000.0 * fTailStart / sampleRate(), t, sizeof(t));
            std::snprintf(b, sizeof(b), "head replayed, tail live from %s (at %s)", t, noteText().c_str());
        }
        label(r.x + r.w * 0.5f, r.y + r.h - 16, 9.5f, fT->dim, ALIGN_CENTER | ALIGN_MIDDLE, b, 0.3f);
    }

    std::string noteText() const
    {
        char n[16];
        noteName(fNote, n, sizeof(n));
        return n;
    }

    void drawChain()
    {
        static const char* const numbers[3] = { "5", "7", "8" };
        static const char* const titles[3] = { "STAGE 1", "STAGE 2", "STAGE 3" };
        static const char* const subs[3] = { "shaper, filters", "after the sweep", "last stage" };
        static const int first[3] = { kParamDrive1, kParamDrive2, kParamDrive3 };
        static const int stages[3] = { thumpsten::kElementStage1, thumpsten::kElementStage2, thumpsten::kElementStage3 };
        for (int s = 0; s < 3; ++s)
        {
            sectionTitle(kSecStage[s], numbers[s], titles[s], subs[s], stages[s]);
            drawEqButton(s);
            segmented(shapeRect(s), kShapeLabels, kShapeCount,
                      static_cast<int>(std::lround(fValues[kShapeParam[s]])), 9);
            drawKnobs(first[s], first[s]);
            segmented(eqPreRect(s), kEqPreLabels, 2, fValues[kParamEqPre1 + s] > 0.5f ? 0 : 1, 8.5f);
        }
        sectionTitle(kSecSweep, "6", "SWEEP", "resonant peak", thumpsten::kElementSweep);
        drawKnobs(kParamSweepGain, kParamSweepQ);
        sectionTitle(kSecOut, "9", "OUTPUT", "");
        drawKnobs(kParamOutLowCut, kParamOutput);
        drawKnobs(kParamWidth, kParamWidthAbove);
        label(kSecOut.x + 14, kClipper.y + kClipper.h * 0.5f, 9, fT->dim, ALIGN_LEFT | ALIGN_MIDDLE, "CLIP", 1.5f);
        segmented(kClipper, kClipperLabels, kClipperCount - kClipperSoft, static_cast<int>(std::lround(fValues[kParamClipper])) - kClipperSoft, 9);
        drawMeter();
    }

    void drawKnob(const int i)
    {
        const bool active = knobActive(i);
        if (!active)
            globalAlpha(0.35f);
        if (isFader(kKnobs[i].param))
            drawFader(i);
        else
            drawKnobBody(i);
        drawKnobText(i);
        if (!active)
            globalAlpha(1.0f);
    }

    void drawKnobBody(const int i)
    {
        const KnobDef& k = kKnobs[i];
        const int p = k.param;
        const bool active = i == fHover || i == fDrag || i == fEdit;
        const float n = toNorm(p, fValues[p]);
        const float a = kArcStart + n * kArcSweep;
        const float track = k.r + 6.0f, tw = 3.5f;

        beginPath();
        arc(k.cx, k.cy, track, kArcStart, kArcStart + kArcSweep, CW);
        lineCap(ROUND);
        strokeWidth(tw);
        strokeColor(fT->deepWell);
        stroke();

        // bipolar settings (tune, gains, bend, glide): the arc starts at their zero
        const ThumpstenParamInfo& q = kThumpstenParams[p];
        const float n0 = q.min < 0.0f && q.max > 0.0f ? toNorm(p, 0.0f) : 0.0f;
        if (std::fabs(n - n0) > 0.001f)
        {
            const float a0 = kArcStart + n0 * kArcSweep;
            const float from = std::fmin(a0, a), to = std::fmax(a0, a);
            beginPath();
            arc(k.cx, k.cy, track, from, to, CW);
            strokeWidth(tw * 3.2f);
            strokeColor(active ? fT->arcGlowActive : fT->arcGlow);
            stroke();
            beginPath();
            arc(k.cx, k.cy, track, from, to, CW);
            strokeWidth(tw);
            strokePaint(linearGradient(k.cx - track, k.cy + track, k.cx + track, k.cy - track, fT->deep,
                                       active ? fT->gold : fT->hot));
            stroke();
        }

        beginPath();
        circle(k.cx, k.cy + 4, k.r + 2);
        fillPaint(radialGradient(k.cx, k.cy + 4, k.r - 4, k.r + 8, fT->knobShadow, transparent(fT->knobShadow)));
        fill();
        beginPath();
        circle(k.cx, k.cy, k.r);
        fillPaint(linearGradient(k.cx, k.cy - k.r, k.cx, k.cy + k.r, fT->knob0, fT->knob1));
        fill();
        beginPath();
        circle(k.cx, k.cy, k.r * 0.84f);
        fillPaint(radialGradient(k.cx - k.r * 0.3f, k.cy - k.r * 0.4f, 2, k.r * 1.1f, fT->knobIn0, fT->knobIn1));
        fill();
        strokeWidth(1.0f);
        strokeColor(fT->knobEdge);
        stroke();

        const float ca = std::cos(a), sa = std::sin(a);
        beginPath();
        moveTo(k.cx + ca * k.r * 0.30f, k.cy + sa * k.r * 0.30f);
        lineTo(k.cx + ca * k.r * 0.78f, k.cy + sa * k.r * 0.78f);
        lineCap(ROUND);
        strokeWidth(3.0f);
        strokeColor(fT->pointerGlow);
        stroke();
        strokeWidth(1.8f);
        strokeColor(active ? fT->gold : fT->pointer);
        stroke();
    }

    // vertical fader: track, fill from the bottom to the cap, ticks (0 dB: the long one)
    void drawFader(const int i)
    {
        const KnobDef& k = kKnobs[i];
        const bool active = i == fHover || i == fDrag || i == fEdit;
        const float n = toNorm(k.param, fValues[k.param]);
        const float top = k.cy - k.r, bottom = k.cy + k.r, y = bottom - 2.0f * k.r * n;

        beginPath();
        roundedRect(k.cx - 3.0f, top - 3.0f, 6.0f, 2.0f * k.r + 6.0f, 3.0f);
        fillColor(fT->deepWell);
        fill();
        if (n > 0.001f)
        {
            beginPath();
            roundedRect(k.cx - 3.0f, y, 6.0f, bottom + 3.0f - y, 3.0f);
            fillPaint(linearGradient(0, bottom, 0, top, fT->deep, active ? fT->gold : fT->hot));
            fill();
        }
        beginPath();
        for (int m = 1; m < kLawPoints; ++m)
        {
            const float ty = bottom - 2.0f * k.r * kLawPos[m], len = kLawDb[m] == 0.0f ? 20.0f : 16.0f;
            moveTo(k.cx - len, ty);
            lineTo(k.cx - 7.0f, ty);
        }
        strokeWidth(1.0f);
        strokeColor(fT->grid);
        stroke();

        beginPath();
        roundedRect(k.cx - 13.0f, y - 4.0f, 26.0f, 12.0f, 3.0f);
        fillColor(fT->knobShadow);
        fill();
        beginPath();
        roundedRect(k.cx - 13.0f, y - 6.0f, 26.0f, 12.0f, 3.0f);
        fillPaint(linearGradient(0, y - 6.0f, 0, y + 6.0f, fT->knob0, fT->knob1));
        fill();
        strokeWidth(1.0f);
        strokeColor(fT->knobEdge);
        stroke();
        beginPath();
        moveTo(k.cx - 9.0f, y);
        lineTo(k.cx + 9.0f, y);
        strokeWidth(1.6f);
        strokeColor(active ? fT->gold : fT->pointer);
        stroke();
    }

    // label and value (or the text being typed) under a knob or a fader
    void drawKnobText(const int i)
    {
        const KnobDef& k = kKnobs[i];
        const int p = k.param;
        const bool active = i == fHover || i == fDrag || i == fEdit;
        char buf[64];
        valueText(p, buf, sizeof(buf), false);
        const float gap = 17.0f;
        label(k.cx, k.cy + k.r + gap, 10.5f, fT->text, ALIGN_CENTER | ALIGN_MIDDLE, k.label, 1.2f);
        const float vy = k.cy + k.r + gap + 14.0f;
        if (i == fEdit)
        {
            const float bw = 76.0f, bx = k.cx - bw * 0.5f;
            beginPath();
            roundedRect(bx, vy - 10, bw, 20, 4);
            fillColor(fT->deepWell);
            fill();
            strokeWidth(1.0f);
            strokeColor(fT->gold);
            stroke();
            char e[40];
            std::snprintf(e, sizeof(e), "%s_", fEditText);
            label(k.cx, vy, 12, fT->gold, ALIGN_CENTER | ALIGN_MIDDLE, e);
        }
        else
            label(k.cx, vy, 10.5f, active || attached(p) ? fT->gold : fT->dim, ALIGN_CENTER | ALIGN_MIDDLE, buf);
    }

    // ------------------------------------------------------------------ the kick

    // rendered here, by the engine of the plugin (the same samples), at NOTE and the host's rate
    void renderKick()
    {
        const double fs = sampleRate();
        float p[kParamCount];
        for (int i = 0; i < kParamCount; ++i)
            p[i] = fValues[i];
        thumpsten::renderKick(p, thumpsten::midiToHz(fNote), fs, fKick, true, 0, &fEnvs, fPunch.get(), fListen.mask());
        fTailStart = std::min(thumpsten::KickVoice::tailStartSamples(p, thumpsten::midiToHz(fNote), fs),
                              static_cast<long>(fKick.size()));   // Length shorter than the head
        const unsigned factor = thumpsten::KickVoice::oversamplingFor(fs);
        fHoldEnd = (std::lround(p[kParamAttack] * 1e-3 * fs * factor)
                    + thumpsten::KickVoice::holdSamples(p, fs, factor)) / (fs * factor);
        fEnvLength = thumpsten::KickVoice::lengthSamples(p, fs, factor) / fs;
        fPeak = 0.0f;
        for (const float v : fKick)
            fPeak = std::fmax(fPeak, std::fabs(v));
        spectrum(fKick, fTailStart, fs, false, fSpecDb, fSpecBin);
        computeStageSpectrum();
        fKickDirty = false;
        fKickValid = true;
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
            const double ang = -2.0 * M_PI / static_cast<double>(len);
            const std::complex<double> wl(std::cos(ang), std::sin(ang));
            for (size_t i = 0; i < n; i += len)
            {
                std::complex<double> w(1.0, 0.0);
                for (size_t j = 0; j < len / 2; ++j)
                {
                    const std::complex<double> u = a[i + j], v = a[i + j + len / 2] * w;
                    a[i + j] = u + v;
                    a[i + j + len / 2] = u - v;
                    w *= wl;
                }
            }
        }
    }

    // spectrum of 200 ms (Hann) from the sample a on, in dB: below its highest point, or (fullScale) 0 dB for a sine at
    // full scale; empty if too short
    static void spectrum(const std::vector<float>& s, const long a, const double fs, const bool fullScale, std::vector<float>& db,
                         double& bin)
    {
        db.clear();
        const long n = std::min<long>(static_cast<long>(0.2 * fs), static_cast<long>(s.size()) - a);
        if (n < 256)
            return;
        size_t size = 1;
        while (size < static_cast<size_t>(n))
            size <<= 1;
        std::vector<std::complex<double>> x(size);
        for (long i = 0; i < n; ++i)
            x[i] = s[a + i] * (0.5 - 0.5 * std::cos(2.0 * M_PI * i / (n - 1)));
        fft(x);
        bin = fs / size;
        db.resize(size / 2);
        double top = fullScale ? std::pow(0.25 * n, 2.0) : 1e-30;
        for (size_t k = 0; k < size / 2 && !fullScale; ++k)
            top = std::fmax(top, std::norm(x[k]));
        for (size_t k = 0; k < size / 2; ++k)
            db[k] = static_cast<float>(10.0 * std::log10(std::fmax(std::norm(x[k]) / top, 1e-12)));
    }

    // highest value between two frequencies (the harmonics stay visible); less than a bin apart: interpolated
    static float spectrumAt(const std::vector<float>& db, const double bin, const double f0, const double f1)
    {
        const size_t k0 = static_cast<size_t>(std::ceil(f0 / bin)), k1 = static_cast<size_t>(std::ceil(f1 / bin));
        if (k1 <= k0)
        {
            const double u = 0.5 * (f0 + f1) / bin;
            const size_t k = static_cast<size_t>(u);
            return k + 1 < db.size() ? db[k] + static_cast<float>(u - k) * (db[k + 1] - db[k]) : -120.0f;
        }
        float top = -120.0f;
        for (size_t k = k0; k < k1 && k < db.size(); ++k)
            top = std::fmax(top, db[k]);
        return top;
    }

    // tail of the kick as it leaves the stage shown in the view of the equalizers, its equalizer included: without what
    // comes after it (sweep, stages, sub, punch and click added later, output)
    void computeStageSpectrum()
    {
        fStageDb.clear();
        if (fEqStage < 0)
            return;
        const double fs = sampleRate();
        float p[kParamCount];
        std::copy(fValues, fValues + kParamCount, p);
        thumpsten::KickEnvelopes env = fEnvs;
        unsigned muted = fListen.mask();
        const auto fix = [&](const int param, const float value) {
            p[param] = value;
            const int slot = thumpstenTargetSlot(param);
            if (slot >= 0)
                env.link[slot] = thumpsten::CurveLink();
        };
        const auto stageOf = [&](const int route) {   // the one a punch or a click enters; 3: after them
            const long r = std::lround(fValues[route]);
            return r == kIntoStage1 ? 0 : r == kIntoStage2 ? 1 : r == kIntoStage3 ? 2 : 3;
        };
        for (int s = fEqStage + 1; s < kStageCount; ++s)
            p[kShapeParam[s]] = kShapeOff;
        if (fEqStage == 0)
            muted |= 1u << thumpsten::kElementSweep;
        if (stageOf(kParamPunchRoute) > fEqStage)
            fix(kParamPunchLevel, kThumpstenParams[kParamPunchLevel].min);
        if (stageOf(kParamClickRoute) > fEqStage)
            fix(kParamClickLevel, kThumpstenParams[kParamClickLevel].min);
        fix(kParamSubDry, kThumpstenParams[kParamSubDry].min);
        fix(kParamSubWet, 0.0f);
        fix(kParamOutLowCut, kThumpstenParams[kParamOutLowCut].min);
        fix(kParamOutput, 0.0f);
        fix(kParamWidth, 0.0f);
        env.e[thumpsten::kEnvOutput] = thumpsten::UserEnvelope();
        p[kParamClipper] = kClipperOff;
        p[kParamMode] = kModeRendered;
        thumpsten::KickVoice v;
        v.setPunchSample(fPunch.get());
        v.setMuted(muted);
        v.setEnvelopes(env);
        const double hz = thumpsten::midiToHz(fNote);
        v.start(p, hz, fs);
        const long tail = thumpsten::KickVoice::tailStartSamples(p, hz, fs) + v.latency();
        const long end = std::min(thumpsten::KickVoice::lengthSamples(p, fs, v.factor()) + v.latency(), tail + static_cast<long>(0.2 * fs) + 1);
        std::vector<float> x(static_cast<size_t>(std::max(0L, end)));
        v.process(x.data(), static_cast<long>(x.size()));
        spectrum(x, tail, fs, true, fStageDb, fStageBin);
    }

    // behind the response: that spectrum, on the same frequencies, from -84 dBFS (bottom) to +24 dBFS (top)
    void drawStageSpectrum()
    {
        if (fStageDb.empty())
            return;
        const Rect& r = kWave;
        const double most = 0.5 * sampleRate();
        std::vector<float> ys;
        for (float x = 0.0f; x < r.w; x += 1.0f)
        {
            const double f0 = 10.0 * std::exp2(x / r.w * eqOctaves()), f1 = 10.0 * std::exp2((x + 1.0f) / r.w * eqOctaves());
            if (f1 >= most)
                break;
            const float db = spectrumAt(fStageDb, fStageBin, f0, f1);
            ys.push_back(r.y + r.h * std::fmin(std::fmax((24.0f - db) / 108.0f, 0.0f), 1.0f));
        }
        if (ys.size() < 2)
            return;
        save();
        scissor(r.x, r.y, r.w, r.h);
        beginPath();
        moveTo(r.x, r.y + r.h);
        for (size_t i = 0; i < ys.size(); ++i)
            lineTo(r.x + i, ys[i]);
        lineTo(r.x + ys.size() - 1, r.y + r.h);
        closePath();
        fillColor(Color(fT->pitch, transparent(fT->pitch), 0.82f));
        fill();
        beginPath();
        moveTo(r.x, ys[0]);
        for (size_t i = 1; i < ys.size(); ++i)
            lineTo(r.x + i, ys[i]);
        lineJoin(ROUND);
        strokeWidth(1.0f);
        strokeColor(Color(fT->pitch, transparent(fT->pitch), 0.45f));
        stroke();
        restore();
    }

    // left column and plot: the equalizer of a stage
    void drawEqView()
    {
        static const char* const stages[3] = { "STAGE 1", "STAGE 2", "STAGE 3" };
        label(kBottom.x + 12, kBottom.y + 18, 10, fT->text, ALIGN_LEFT | ALIGN_MIDDLE, "EQ", 1);
        label(kBottom.x + 6, kBottom.y + 34, 9, fT->gold, ALIGN_LEFT | ALIGN_MIDDLE, stages[fEqStage], 0.3f);
        label(kBottom.x + 6, kBottom.y + 50, 9, fT->dim, ALIGN_LEFT | ALIGN_MIDDLE, fValues[kParamEqPre1 + fEqStage] > 0.5f ? "PRE" : "POST", 0.3f);
        legend(kBottom.y + 80, fT->gold, "EQ");
        legend(kBottom.y + 96, fT->pitch, "sound");
        drawEq();
    }

    // left column and plot: the kick and its envelopes
    void drawKickView()
    {
        label(kBottom.x + 12, kBottom.y + 18, 10, fT->text, ALIGN_LEFT | ALIGN_MIDDLE, "KICK", 1);
        char b[160];
        std::snprintf(b, sizeof(b), "%s", noteText().c_str());
        label(kBottom.x + 12, kBottom.y + 34, 12, fT->gold, ALIGN_LEFT | ALIGN_MIDDLE, b, 0.5f);
        std::snprintf(b, sizeof(b), "%.1f Hz", thumpsten::midiToHz(fNote) * std::pow(2.0, valueAt(kParamTune, 1.0) / 12.0));   // at the end of the kick
        label(kBottom.x + 12, kBottom.y + 50, 9, fT->dim, ALIGN_LEFT | ALIGN_MIDDLE, b);
        legend(kBottom.y + 80, fT->waveLine, "wave");
        legend(kBottom.y + 96, fT->pitch, "pitch");
        legend(kBottom.y + 112, fT->gold, "curve");
        static const char* const names[thumpsten::kEnvMod + 1] = { "OUT", "1", "2", "3", "4", "5", "6", "BODY", "MOD" };
        for (int k = 0; k <= thumpsten::kEnvMod; ++k)
        {
            button(envSelRow(k), k == fEnvSel, names[k], 8.5f);
            if (curveOn(k))   // this curve does something
                cornerDot(envSelRow(k), k == fEnvSel);
        }
        drawWave();
        drawTargetBox();
    }

    // the tabs above the plot, the same in both views
    void drawViewTabs()
    {
        static const char* const names[1 + kStageCount] = { "CURVES", "EQ STAGE 1", "EQ STAGE 2", "EQ STAGE 3" };
        segmented(kViewTabs, names, 1 + kStageCount, fEqStage + 1, 8.5f);
        const float w = kViewTabs.w / (1 + kStageCount);
        for (int s = 0; s < kStageCount; ++s)
            if (eqOn(s))
                cornerDot({ kViewTabs.x + (s + 1) * w, kViewTabs.y, w - 4, kViewTabs.h }, s == fEqStage);
    }

    void drawBottom()
    {
        drawViewTabs();
        if (fEqStage >= 0)
            drawEqView();
        else
            drawKickView();
        drawSpectrum();
        char b[160];

        // NOTE, EXPORT; standalone program: TEMPO, PLAY
        beginPath();
        roundedRect(kNoteBox.x, kNoteBox.y, kNoteBox.w, kNoteBox.h, 5);
        fillColor(fT->well);
        fill();
        strokeWidth(1.0f);
        strokeColor(fHover == hoverOf(kNoteBox) ? fT->hoverEdge : fT->panelEdge);
        stroke();
        const float my = kNoteBox.y + kNoteBox.h * 0.5f;
        for (const float s : { -1.0f, 1.0f })
        {
            const float ax = s < 0.0f ? kNoteBox.x + 12 : kNoteBox.x + kNoteBox.w - 12;
            beginPath();
            moveTo(ax + 3 * s, my);
            lineTo(ax - 3 * s, my - 4.5f);
            lineTo(ax - 3 * s, my + 4.5f);
            closePath();
            fillColor(fT->dim);
            fill();
        }
        std::snprintf(b, sizeof(b), "NOTE  %s", noteText().c_str());
        label(kNoteBox.x + kNoteBox.w * 0.5f, my, 11, fT->text, ALIGN_CENTER | ALIGN_MIDDLE, b, 1);
        button(kExport, false, "EXPORT WAV", 10);
        if (fStandalone)
        {
            drawTempo();
            button(kAudition, looping(), looping() ? "STOP" : "PLAY", 10.5f);
        }
        if (!fStatus.empty())
        {
            save();
            scissor(kSpec.x, kSpec.y + kSpec.h + 22, kExport.x + kExport.w - kSpec.x, 16);
            label(kExport.x + kExport.w, kSpec.y + kSpec.h + 30, 9, fStatusError ? fT->hot : fT->gold,
                  ALIGN_RIGHT | ALIGN_MIDDLE, fStatus.c_str());
            restore();
        }
        else
        {
            char t[24];
            msText(1000.0 * fKick.size() / sampleRate(), t, sizeof(t));
            std::snprintf(b, sizeof(b), "%s  |  peak %.1f dBFS  |  latency %d samples", t,
                          fPeak > 0.0f ? 20.0f * std::log10(fPeak) : -99.0f,
                          thumpsten::KickVoice::latencyFor(sampleRate()));
            label(kExport.x + kExport.w, kSpec.y + kSpec.h + 30, 9, fT->faint, ALIGN_RIGHT | ALIGN_MIDDLE, b, 0.3f);
        }
    }

    void legend(const float y, const Color& c, const char* text)
    {
        beginPath();
        moveTo(kBottom.x + 12, y + 0.5f);
        lineTo(kBottom.x + 24, y + 0.5f);
        lineCap(ROUND);
        strokeWidth(2.0f);
        strokeColor(c);
        stroke();
        label(kBottom.x + 29, y, 9, fT->dim, ALIGN_LEFT | ALIGN_MIDDLE, text, 0.3f);
    }

    void plotFrame(const Rect& r)
    {
        beginPath();
        rect(r.x, r.y, r.w, r.h);
        fillColor(fT->plot);
        fill();
    }

    // waveform (min / max per column) and pitch of the oscillator (log scale, right)
    void drawWave()
    {
        const Rect& r = kWave;
        plotFrame(r);
        const double fs = sampleRate();
        const long n = static_cast<long>(fKick.size());
        if (n < 2)
            return;
        const double total = n / fs;   // s
        const float mid = r.y + r.h * 0.5f, amp = r.h * 0.46f;

        // time grid
        double step = 0.05;
        for (const double c : { 0.025, 0.05, 0.1, 0.2, 0.25, 0.5, 1.0 })
            if (total / c <= 10.0)
            {
                step = c;
                break;
            }
        strokeWidth(1.0f);
        beginPath();
        for (double t = step; t < total; t += step)
        {
            const float x = r.x + r.w * static_cast<float>(t / total);
            moveTo(x + 0.5f, r.y);
            lineTo(x + 0.5f, r.y + r.h);
        }
        moveTo(r.x, mid + 0.5f);
        lineTo(r.x + r.w, mid + 0.5f);
        strokeColor(fT->grid);
        stroke();
        for (double t = 0.0; t < total - 0.4 * step; t += step)
        {
            char b[16];
            std::snprintf(b, sizeof(b), "%g", std::round(t * 1000.0));
            label(r.x + r.w * static_cast<float>(t / total), r.y + r.h + 9, 8, fT->faint,
                  t == 0.0 ? ALIGN_LEFT | ALIGN_MIDDLE : ALIGN_CENTER | ALIGN_MIDDLE, b);
        }
        label(r.x + r.w + 5, r.y + r.h + 9, 8, fT->faint, ALIGN_LEFT | ALIGN_MIDDLE, "ms");

        // waveform: min / max of each column, filled, its two edges drawn
        const int cols = static_cast<int>(r.w);
        std::vector<float> lo(cols), hi(cols);
        for (int c = 0; c < cols; ++c)
        {
            const long a = static_cast<long>(static_cast<double>(c) / cols * n);
            const long b = std::max(a + 1, static_cast<long>(static_cast<double>(c + 1) / cols * n));
            float l = 0.0f, h = 0.0f;
            for (long i = a; i < b && i < n; ++i)
            {
                l = std::fmin(l, fKick[i]);
                h = std::fmax(h, fKick[i]);
            }
            lo[c] = mid - l * amp;
            hi[c] = mid - h * amp;
        }
        beginPath();
        moveTo(r.x, hi[0]);
        for (int c = 1; c < cols; ++c)
            lineTo(r.x + c, hi[c]);
        for (int c = cols - 1; c >= 0; --c)
            lineTo(r.x + c, lo[c]);
        closePath();
        fillColor(fT->waveFill);
        fill();
        for (const std::vector<float>* edge : { &hi, &lo })
        {
            beginPath();
            moveTo(r.x, (*edge)[0]);
            for (int c = 1; c < cols; ++c)
                lineTo(r.x + c, (*edge)[c]);
            lineJoin(ROUND);
            strokeWidth(1.2f);
            strokeColor(fT->waveLine);
            stroke();
        }

        // end of Hold (dotted); in Live, the start of the tail and, there, where Sustain holds the sound
        const float hx = r.x + r.w * static_cast<float>(fHoldEnd / total);   // Hold shortened if Length ends before (holdSamples)
        const bool held = liveMode() && fValues[kParamSustain] > 0.5f;
        if (!held)
            dashedLine(hx, r, 2.0f, 4.0f);
        if (liveMode())
        {
            const float tx = r.x + r.w * static_cast<float>(fTailStart / fs / total);
            if (held)
                marker(hx, r, "sustain", 46.0f, std::fabs(hx - tx) < 52.0f ? 1 : 0);   // names too close: one under the other
            marker(tx, r, "tail", 28.0f, 0);
        }

        // pitch: 20 Hz .. 10 kHz, log
        const auto py = [&](const double hz) {
            return r.y + r.h * (1.0f - static_cast<float>(std::log(std::fmax(hz, 20.0) / 20.0) / std::log(500.0)));
        };
        float p[kParamCount];
        for (int i = 0; i < kParamCount; ++i)
            p[i] = fValues[i];
        const double hz = thumpsten::midiToHz(fNote);
        save();
        scissor(r.x, r.y, r.w, r.h);
        beginPath();
        for (int c = 0; c <= cols; c += 2)
        {
            const double t = static_cast<double>(c) / cols * total;
            p[kParamTune] = valueAt(kParamTune, std::min(1.0, t / fEnvLength));
            const float y = py(thumpsten::KickVoice::oscillatorFrequency(p, hz, t));
            if (c == 0)
                moveTo(r.x, y);
            else
                lineTo(r.x + c, y);
        }
        lineCap(ROUND);
        lineJoin(ROUND);
        strokeWidth(1.8f);
        strokeColor(fT->pitch);
        stroke();
        restore();
        for (const double f : { 50.0, 200.0, 1000.0, 5000.0 })
        {
            char b[16];
            std::snprintf(b, sizeof(b), f >= 1000.0 ? "%gk" : "%g", f >= 1000.0 ? f / 1000.0 : f);
            label(r.x + r.w + 5, py(f), 8, Color(fT->pitch, fT->faint, 0.4f), ALIGN_LEFT | ALIGN_MIDDLE, b);
        }
        label(r.x + r.w + 5, r.y + 4, 8, Color(fT->pitch, fT->faint, 0.4f), ALIGN_LEFT | ALIGN_MIDDLE, "Hz");
        drawEnvelope();
    }

    // a moment of the kick: a line and its name on a plate w wide, to be read over the waveform
    void marker(const float x, const Rect& r, const char* const name, const float w, const int row)
    {
        dashedLine(x, r, 4.0f, 3.0f, true);
        const float px = x > r.x + r.w - w - 6.0f ? x - w - 2 : x + 3, py = r.y + 16 + 15 * row;
        Color plate(fT->plot);
        plate.alpha = 0.85f;
        beginPath();
        roundedRect(px, py, w, 14, 3);
        fillColor(plate);
        fill();
        label(px + w * 0.5f, py + 7, 9, fT->gold, ALIGN_CENTER | ALIGN_MIDDLE, name, 0.5f);
    }

    void dashedLine(const float x, const Rect& r, const float dash, const float gap, const bool marked = false)
    {
        beginPath();
        for (float y = r.y; y < r.y + r.h; y += dash + gap)
        {
            moveTo(x + 0.5f, y);
            lineTo(x + 0.5f, std::fmin(y + dash, r.y + r.h));
        }
        strokeWidth(marked ? 1.5f : 1.0f);
        strokeColor(marked ? fT->gold : Color(fT->text, transparent(fT->text), 0.45f));
        stroke();
    }

    void drawSpectrum()
    {
        const Rect& r = kSpec;
        plotFrame(r);
        const double fmax = std::fmin(20000.0, 0.5 * sampleRate());
        const auto fx = [&](const double hz) { return r.x + r.w * static_cast<float>(std::log(hz / 20.0) / std::log(1000.0)); };
        const auto dy = [&](const double db) { return r.y + r.h * static_cast<float>(std::fmin(std::fmax(-db / 60.0, 0.0), 1.0)); };
        strokeWidth(1.0f);
        beginPath();
        for (const double hz : { 100.0, 1000.0, 10000.0 })
        {
            moveTo(fx(hz) + 0.5f, r.y);
            lineTo(fx(hz) + 0.5f, r.y + r.h);
        }
        for (int d = 20; d < 60; d += 20)
        {
            moveTo(r.x, dy(-d) + 0.5f);
            lineTo(r.x + r.w, dy(-d) + 0.5f);
        }
        strokeColor(fT->grid);
        stroke();
        const char* const names[3] = { "100", "1k", "10k" };
        const double grid[3] = { 100.0, 1000.0, 10000.0 };
        for (int j = 0; j < 3; ++j)
            label(fx(grid[j]), r.y + r.h + 8, 8, fT->faint, ALIGN_CENTER | ALIGN_MIDDLE, names[j]);
        label(r.x + r.w, r.y + r.h + 8, 8, fT->faint, ALIGN_RIGHT | ALIGN_MIDDLE, "Hz");
        for (int d = 0; d <= 60; d += 20)
        {
            char b[8];
            std::snprintf(b, sizeof(b), "%d", -d);
            label(r.x - 4, dy(-d), 8, fT->faint, ALIGN_RIGHT | ALIGN_MIDDLE, b);
        }
        label(r.x, r.y - 8, 9, fT->dim, ALIGN_LEFT | ALIGN_MIDDLE, "TAIL SPECTRUM", 1);
        if (fSpecDb.empty())
            return;
        // the highest bin of each column (harmonics stay visible)
        save();
        scissor(r.x, r.y, r.w, r.h);
        beginPath();
        const int cols = static_cast<int>(r.w);
        bool started = false;
        for (int c = 0; c < cols; ++c)
        {
            const double f0 = 20.0 * std::pow(1000.0, static_cast<double>(c) / cols);
            const double f1 = 20.0 * std::pow(1000.0, static_cast<double>(c + 1) / cols);
            if (f0 > fmax)
                break;
            const float db = spectrumAt(fSpecDb, fSpecBin, f0, f1);
            if (!started)
            {
                moveTo(r.x + c, dy(db));
                started = true;
            }
            else
                lineTo(r.x + c, dy(db));
        }
        lineJoin(ROUND);
        strokeWidth(1.2f);
        strokeColor(fT->waveLine);
        stroke();
        restore();
    }

    // ---- EXPORT WAV

    // the sources heard, for the name of the file, when one is left out: " punch", " body click"...
    std::string heardSources() const
    {
        static const char* const names[thumpsten::kSourceCount] = { " body", " punch", " click", " sub" };
        std::string s;
        bool all = true;
        for (int e = 0; e < thumpsten::kSourceCount; ++e)
            if (fListen.removed(e))
                all = false;
            else
                s += names[e];
        return all ? std::string() : s;
    }

    void browseExport()
    {
        fExportName = "Thumpsten " + std::string(fPresetName == "Random" ? "kick" : fPresetName) + " " + noteText() + heardSources() + ".wav";
        for (char& c : fExportName)
            if (std::strchr("<>:\"/\\|?*", c) != nullptr)
                c = '_';
        FileBrowserOptions opts;
        opts.title = "Thumpsten: export the kick as WAV";
        opts.saving = true;
        opts.defaultName = fExportName.c_str();
        fBrowsePunch = false;
        openFileBrowser(opts);
    }

#ifdef _WIN32
    // UTF-8 -> UTF-16 (the file browser of DPF gives UTF-8 names)
    static std::wstring widen(const char* s)
    {
        std::wstring w;
        const unsigned char* p = reinterpret_cast<const unsigned char*>(s);
        while (*p)
        {
            uint32_t c = *p++;
            int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
            if (extra)
                c &= 0x3F >> extra;
            for (; extra > 0 && (*p & 0xC0) == 0x80; --extra)
                c = (c << 6) | (*p++ & 0x3F);
            if (c >= 0x10000)
            {
                c -= 0x10000;
                w.push_back(static_cast<wchar_t>(0xD800 + (c >> 10)));
                w.push_back(static_cast<wchar_t>(0xDC00 + (c & 0x3FF)));
            }
            else
                w.push_back(static_cast<wchar_t>(c));
        }
        return w;
    }
#endif

    // ---- sample of the punch

    bool punchIsSample() const { return std::lround(fValues[kParamPunchSource]) == kPunchSample; }
    bool punchIsNoise() const { return !punchIsSample() && std::lround(fValues[kParamPunchWave]) == kPunchNoise; }
    static std::string punchText(const thumpsten::PunchSamplePtr& s) { return s ? s->text : std::string(); }

    void browsePunch()
    {
        FileBrowserOptions opts;
        opts.title = "Thumpsten: WAV file of the punch";
        fBrowsePunch = true;
        openFileBrowser(opts);
    }

    // the file chosen: its start goes to the plugin (and the host, with the project); the source becomes
    // WAV, the level -6 dB if the punch was off
    void loadPunch(const char* const path)
    {
        std::vector<uint8_t> data;
        std::string error;
#ifdef _WIN32
        std::FILE* const f = _wfopen(widen(path).c_str(), L"rb");
#else
        std::FILE* const f = std::fopen(path, "rb");
#endif
        if (f == nullptr)
            error = "cannot open the file";
        else
        {
            const size_t most = 64u << 20;   // far more than needed
            std::vector<uint8_t> block(1u << 16);
            size_t n;
            while (data.size() < most && (n = std::fread(block.data(), 1, block.size(), f)) > 0)
                data.insert(data.end(), block.begin(), block.begin() + static_cast<long>(n));
            std::fclose(f);
        }
        thumpsten::PunchSamplePtr s;
        if (error.empty())
            s = thumpsten::PunchSample::decode(
                thumpsten::PunchSample::encodeWav(data.data(), data.size(), path, error).c_str());
        if (!s)
        {
            fStatus = "punch: " + (error.empty() ? std::string("cannot read the file") : error);
            fStatusError = true;
            fStatusTime = std::chrono::steady_clock::now();
            repaint();
            return;
        }
        setPunch(s);
        setOnce(kParamPunchSource, static_cast<float>(kPunchSample));
        if (isOff(kParamPunchLevel))
            setOnce(kParamPunchLevel, -6.0f);
        repaint();
    }

    void setPunch(const thumpsten::PunchSamplePtr& s)
    {
        if (punchText(s) == punchText(fPunch))
            return;
        fPunch = s;
        setState(kStateKeys[kStatePunch], punchText(s).c_str());
        fKickDirty = true;
        repaint();
    }

    // sample of a preset or of an A / B set just loaded: one whose wave is not WAV keeps the current
    // sample (not heard)
    void takePunch(const thumpsten::PunchSamplePtr& s)
    {
        if (punchIsSample())
            setPunch(s);
    }

    void exportWav(const char* const chosen)
    {
        std::string path = chosen;
        if (path.size() < 4 || (path.compare(path.size() - 4, 4, ".wav") != 0 && path.compare(path.size() - 4, 4, ".WAV") != 0))
            path += ".wav";
        const double fs = sampleRate();
        float p[kParamCount];
        for (int i = 0; i < kParamCount; ++i)
            p[i] = fValues[i];
        const unsigned channels = thumpsten::KickVoice::stereo(p, fPunch.get(), fListen.mask(), &fEnvs) ? 2 : 1;
        std::vector<float> x;   // left and right interleaved
        for (unsigned c = 0; c < channels; ++c)
        {
            std::vector<float> y;
            thumpsten::renderKick(p, thumpsten::midiToHz(fNote), fs, y, true, 0, &fEnvs, fPunch.get(), fListen.mask(),
                                  channels == 1 ? 0 : c == 0 ? -1 : 1);
            x.resize(channels * y.size());
            for (size_t i = 0; i < y.size(); ++i)
                x[channels * i + c] = y[i];
        }
#ifdef _WIN32
        std::FILE* const f = _wfopen(widen(path.c_str()).c_str(), L"wb");
#else
        std::FILE* const f = std::fopen(path.c_str(), "wb");
#endif
        bool ok = f != nullptr;
        if (ok)
        {
            const uint32_t rate = static_cast<uint32_t>(std::lround(fs)), data = static_cast<uint32_t>(x.size() * 4);
            unsigned char h[44];
            const auto u32 = [&h](const int at, const uint32_t v) {
                for (int i = 0; i < 4; ++i)
                    h[at + i] = static_cast<unsigned char>(v >> (8 * i));
            };
            const auto u16 = [&h](const int at, const unsigned v) {
                h[at] = static_cast<unsigned char>(v);
                h[at + 1] = static_cast<unsigned char>(v >> 8);
            };
            std::memcpy(h, "RIFF", 4); u32(4, 36 + data); std::memcpy(h + 8, "WAVEfmt ", 8);
            u32(16, 16); u16(20, 3); u16(22, channels); u32(24, rate);
            u32(28, rate * 4 * channels); u16(32, 4 * channels); u16(34, 32);
            std::memcpy(h + 36, "data", 4); u32(40, data);
            ok = std::fwrite(h, 1, 44, f) == 44;
            for (const float v : x)
            {
                uint32_t b;
                std::memcpy(&b, &v, 4);
                unsigned char s[4] = { static_cast<unsigned char>(b), static_cast<unsigned char>(b >> 8),
                                       static_cast<unsigned char>(b >> 16), static_cast<unsigned char>(b >> 24) };
                ok = ok && std::fwrite(s, 1, 4, f) == 4;
            }
            ok = std::fclose(f) == 0 && ok;
        }
        const size_t slash = path.find_last_of("/\\");
        const std::string base = slash == std::string::npos ? path : path.substr(slash + 1);
        fStatus = ok ? "written: " + base : "could not write " + base;
        fStatusError = !ok;
        fStatusTime = std::chrono::steady_clock::now();
        repaint();
    }

    // ---- preset list and tooltips

    void drawPresetMenu()
    {
        const float x = kPreset.x, w = kPreset.w, top = menuTop(), h = menuVisibleH();
        beginPath();
        rect(x - 10, top - 6, w + 20, h + 22);
        roundedRect(x, top, w, h, 6);
        pathWinding(CW);
        fillPaint(boxGradient(x, top + 3, w, h, 8, 12, fT->panelShadow, transparent(fT->panelShadow)));
        fill();
        beginPath();
        roundedRect(x, top, w, h, 6);
        fillColor(fT->tipBg);
        fill();
        strokeWidth(1.0f);
        strokeColor(fT->tipEdge);
        stroke();

        save();
        scissor(x, top + 1, w, h - 2);
        for (int i = 0; i < static_cast<int>(fRows.size()); ++i)
        {
            const MenuRow& m = fRows[i];
            const Rect r = rowRect(i);
            if (r.y + r.h < top || r.y > top + h)
                continue;
            const float cy = r.y + r.h * 0.5f;
            const bool hover = i == fMenuHover;
            switch (m.kind)
            {
            case kRowHeader:
                if (m.index == 1)
                    menuLine(x, w, r.y + 5.0f);
                label(x + 12, r.y + r.h - 9.0f, 8.5f, fT->faint, ALIGN_LEFT | ALIGN_MIDDLE, m.index == 0 ? "FACTORY" : "USER", 1.5f);
                break;
            case kRowDivider:
                menuLine(x, w, cy);
                break;
            case kRowNone:
                label(x + 22, cy, 11, fT->faint, ALIGN_LEFT | ALIGN_MIDDLE, "none saved yet", 0.3f);
                break;
            case kRowSave:
                if (hover)
                    menuHighlight(r);
                label(x + 12, cy, 12, hover ? fT->onAccent : fT->dim, ALIGN_LEFT | ALIGN_MIDDLE, "+", 0.0f);
                label(x + 22, cy, 12, hover ? fT->onAccent : fT->dim, ALIGN_LEFT | ALIGN_MIDDLE, "Save current settings...", 0.3f);
                break;
            default:
            {
                const bool user = m.kind == kRowUser;
                const bool armed = user && i == fDeleteArmed;
                if (hover)
                    menuHighlight(r);
                const Color c = hover ? fT->onAccent : isCurrentRow(m) ? fT->gold : fT->text;
                if (isCurrentRow(m))
                {
                    beginPath();
                    circle(x + 12, cy, 2.5f);
                    fillColor(c);
                    fill();
                }
                save();
                intersectScissor(x, r.y, w - (armed ? 70.0f : user && hover ? 28.0f : 6.0f), r.h);
                label(x + 22, cy, 12, c, ALIGN_LEFT | ALIGN_MIDDLE,
                      user ? fUserNames[m.index].c_str() : kThumpstenPresets[m.index].name, 0.5f);
                restore();
                if (user && (hover || armed))
                {
                    const Rect cr = crossRect(r);
                    const float ccx = cr.x + cr.w * 0.5f;
                    const Color xc = armed ? fT->ledOn : fMenuOnCross ? fT->onAccent : Color(fT->onAccent, fT->sel0, 0.45f);
                    if (armed)
                    {
                        beginPath();
                        roundedRect(cr.x + 3, r.y + 3, cr.w - 6, r.h - 6, 3);
                        fillColor(fT->deep);
                        fill();
                        label(cr.x - 4, cy, 10, hover ? fT->onAccent : fT->hot, ALIGN_RIGHT | ALIGN_MIDDLE, "delete?", 0.5f);
                    }
                    beginPath();
                    moveTo(ccx - 3.5f, cy - 3.5f);
                    lineTo(ccx + 3.5f, cy + 3.5f);
                    moveTo(ccx + 3.5f, cy - 3.5f);
                    lineTo(ccx - 3.5f, cy + 3.5f);
                    lineCap(ROUND);
                    strokeWidth(1.6f);
                    strokeColor(xc);
                    stroke();
                }
                break;
            }
            }
        }
        restore();

        if (fMenuContentH > h)
        {
            const float most = fMenuContentH - h;
            const float bh = h * h / fMenuContentH;
            beginPath();
            roundedRect(x + w - 4, top + 2 + (h - 4 - bh) * (fMenuScroll / most), 2.5f, bh, 1.2f);
            fillColor(fT->dim);
            fill();
        }
    }

    void menuLine(const float x, const float w, const float y)
    {
        beginPath();
        moveTo(x + 8, y + 0.5f);
        lineTo(x + w - 8, y + 0.5f);
        strokeWidth(1.0f);
        strokeColor(fT->tipEdge);
        stroke();
    }

    void menuHighlight(const Rect& r)
    {
        beginPath();
        roundedRect(r.x + 2, r.y + 1, r.w - 4, r.h - 2, 4);
        fillPaint(linearGradient(0, r.y, 0, r.y + r.h, fT->sel0, fT->sel1));
        fill();
    }

    void drawNamingHint()
    {
        bool error = false;
        const char* const hint = namingHint(error);
        const float w = 260.0f, pad = 10.0f, x = kPreset.x, y = kPreset.y + kPreset.h + 6.0f;
        fontFaceId(fFont);
        fontSize(10);
        textLetterSpacing(0);
        textAlign(ALIGN_LEFT | ALIGN_TOP);
        float bounds[4];
        textBoxBounds(0, 0, w - 2 * pad, hint, nullptr, bounds);
        const float h = 26.0f + (bounds[3] - bounds[1]) + 6.0f;
        beginPath();
        roundedRect(x, y, w, h, 6);
        fillColor(fT->tipBg);
        fill();
        strokeWidth(1.0f);
        strokeColor(error ? fT->hot : fT->tipEdge);
        stroke();
        label(x + pad, y + 13, 11, fT->gold, ALIGN_LEFT | ALIGN_MIDDLE, "SAVE PRESET", 0.5f);
        fontSize(10);
        textLetterSpacing(0);
        fillColor(error ? fT->hot : fT->text);
        textAlign(ALIGN_LEFT | ALIGN_TOP);
        textBox(x + pad, y + 24, w - 2 * pad, hint, nullptr);
    }

    void drawTooltip(const int hover)
    {
        char title[128];
        const char* help;
        Rect anchor;
        if (hover < kHoverZoneBase)
        {
            const KnobDef& d = kKnobs[hover];
            char v[80];
            valueText(d.param, v, sizeof(v), true);
            std::snprintf(title, sizeof(title), "%s  %s", d.label, v);
            help = d.help;
            const float r = d.r + 10;
            anchor = { d.cx - r, d.cy - r, 2 * r, 2 * r + (isFader(d.param) ? 30.0f : 0.0f) };
        }
        else
        {
            const Zone& z = kZones[hover - kHoverZoneBase];
            std::snprintf(title, sizeof(title), "%s", z.title);
            help = z.help;
            anchor = z.r;
        }

        const float w = 290.0f, pad = 10.0f;
        fontFaceId(fFont);
        fontSize(10);
        textLetterSpacing(0);
        textAlign(ALIGN_LEFT | ALIGN_TOP);
        float bounds[4];
        textBoxBounds(0, 0, w - 2 * pad, help, nullptr, bounds);
        const float h = 26.0f + (bounds[3] - bounds[1]) + 6.0f;
        float x = anchor.x + anchor.w * 0.5f - w * 0.5f;
        x = std::fmin(std::fmax(x, 6.0f), kW - w - 6.0f);
        float y = anchor.y + anchor.h + 6.0f;
        if (y + h > logicalH() - 4.0f)
            y = anchor.y - h - 6.0f;

        beginPath();
        roundedRect(x, y, w, h, 6);
        fillColor(fT->tipBg);
        fill();
        strokeWidth(1.0f);
        strokeColor(fT->tipEdge);
        stroke();
        label(x + pad, y + 13, 11, fT->gold, ALIGN_LEFT | ALIGN_MIDDLE, title, 0.5f);
        fontSize(10);
        textLetterSpacing(0);
        fillColor(fT->text);
        textAlign(ALIGN_LEFT | ALIGN_TOP);
        textBox(x + pad, y + 24, w - 2 * pad, help, nullptr);
    }

    // ------------------------------------------------------------------ state

    float fValues[kParamTotal];
    int fTheme = ThumpstenPrefs::kThemeForge;
    const Theme* fT = &kThemes[ThumpstenPrefs::kThemeForge];
    FontId fFont = 0;
    int fDrag = -1, fHover = -1, fEdit = -1;
    int fLastClickTarget = -1;
    uint fLastClickTime = 0;
    float fLastY = 0.0f;
    // the kick shown: NOTE, samples, start of the live tail, peak, spectrum of the tail
    int fNote = 29;   // F1
    std::vector<float> fKick;
    long fTailStart = 0;
    double fHoldEnd = 0.0;   // end of Attack + Hold as played, s
    double fEnvLength = 0.0; // length of the kick, s: the span of the volume envelope
    // volume envelope of the output, its value when the preset was loaded (for the "*"), editing
    thumpsten::KickEnvelopes fEnvs, fPresetEnvs;
    int fEnvSel = thumpsten::kEnvOutput;   // the envelope edited
    const thumpsten::UserEnvelope fNoEnvelope;   // that of MOD
    // sample of the punch (none: nullptr), its value when the preset was loaded
    thumpsten::PunchSamplePtr fPunch, fPresetPunch;
    thumpsten::Listening fListen;   // elements muted, solo or bypassed
    bool fListenSend = false;       // to be told to the plugin
    bool fBrowsePunch = false;   // the file browser open is that of the punch, not of EXPORT WAV
    enum { kEnvNone, kEnvPoint, kEnvTension };
    int fEnvDragKind = kEnvNone, fEnvDragIndex = -1;
    int fEnvHoverKind = kEnvNone, fEnvHoverIndex = -1;
    int fEnvClickKind = kEnvNone, fEnvClickIndex = -1;
    uint fEnvClickTime = 0;
    float fEnvLastX = 0.0f, fEnvLastY = 0.0f;
    // panel of the settings moved by a free curve
    enum { kNoHover = -2, kDetachAll = -1 };
    bool fTargetOpen = false;
    int fTargetHover = kNoHover;
    int fRangeHover = -1, fRangeDrag = -1, fRangeEdit = -1, fRangeClick = -1;   // bottom or top of a setting (rangeValue)
    uint fRangeClickTime = 0;
    float fRangeNorm = 0.0f;
    // equalizer shown (stage 0 to 2; -1: the kick), its bands dragged, under the mouse, clicked
    int fEqStage = -1, fEqDrag = -1, fEqHover = -1, fEqClickBand = -2;
    uint fEqClickTime = 0;
    float fEqLastX = 0.0f, fEqLastY = 0.0f, fEqDragX = 0.0f, fEqDragY = 0.0f;
    float fPeak = 0.0f;
    std::vector<float> fSpecDb;
    double fSpecBin = 1.0;
    std::vector<float> fStageDb;   // of the stage shown in the view of the equalizers
    double fStageBin = 1.0;
#ifdef THUMPSTEN_UI_DEMO_PLUGIN
    const bool fStandalone = false;   // screenshots: as in a host
#else
    const bool fStandalone = getApp().isStandalone();   // TEMPO and PLAY are shown
#endif
    bool fKickDirty = true, fKickValid = false;
    std::chrono::steady_clock::time_point fLastRender;
    bool fKeysShown = false;  // on-screen keyboard (a preference of the user)
    int fKeyNote = -1;        // note held on the on-screen keyboard
    std::string fExportName, fStatus;
    bool fStatusError = false;
    std::chrono::steady_clock::time_point fStatusTime;
    // current preset and its values when loaded (for the "*")
    int fPreset = 0;
    bool fPresetUser = false;
    std::string fPresetName = kThumpstenPresets[0].name;
    float fPresetValues[kParamCount];
    // preset list
    bool fMenuOpen = false;
    std::vector<MenuRow> fRows;
    std::vector<std::string> fUserNames;
    int fMenuHover = -1;
    bool fMenuOnCross = false;
    int fDeleteArmed = -1;
    float fMenuScroll = 0.0f, fMenuContentH = 0.0f;
    // A / B sets
    struct Slot {
        float values[kParamCount];
        float presetValues[kParamCount];
        thumpsten::KickEnvelopes envs, presetEnvs;
        thumpsten::PunchSamplePtr punch, presetPunch;
        int preset = 0;
        bool user = false;
        std::string name;
        bool set = false;
    };
    Slot fSlots[2];
    int fSlot = 0;
    bool fNaming = false, fNameError = false;
    std::string fNameText;
    char fEditText[16] = { 0 };
    bool fEditFresh = false;
    bool fMeterChanged = false;
    std::chrono::steady_clock::time_point fLastPaint;
    std::mt19937 fRandom { std::random_device{}() };
#ifdef THUMPSTEN_UI_DEMO_PRESET
    bool fDemoPresetDone = false;
#endif
#ifdef THUMPSTEN_UI_DEMO_LIVE
    bool fDemoLiveDone = false;
#endif
#ifdef THUMPSTEN_UI_DEMO_EXPORT
    bool fDemoExportDone = false;
#endif
#ifdef THUMPSTEN_UI_DEMO_EQ
    bool fDemoEqDone = false;
#endif
#ifdef THUMPSTEN_UI_DEMO_ENVELOPE
    bool fDemoEnvelopeDone = false;
#endif

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ThumpstenUI)
};

UI* createUI()
{
    return new ThumpstenUI();
}

END_NAMESPACE_DISTRHO
