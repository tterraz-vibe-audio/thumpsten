/*
 * Thumpsten - DSP of the plugin: MIDI in, kicks out (KickPlayer.hpp).
 *
 * Copyright (C) 2026 Thumpsten authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * This program is free software; you can redistribute it and/or modify it under the terms of
 * the GNU General Public License as published by the Free Software Foundation; either
 * version 3 of the License, or (at your option) any later version.  See COPYING.
 *
 * Parameters: those of ThumpstenParams.hpp (same order, same symbols), then the output level
 * (output parameter, dBFS, peak with a 250 ms fall) and those of PLAY (KickLoop.hpp: NOTE in a loop,
 * at the tempo of the host, or of the user if it gives none; started by the state "loop", never saved).  A thread of the plugin renders the kicks of
 * the notes played (KickPlayer::serviceWorker every 5 ms).  Factory presets set the sound, not
 * the way of playing (Mode, Sustain, Legato, Portamento, Bend kept) and flatten the envelopes.
 * States: those of the interface (A / B set, note of the display), kept for the host only; the
 * envelopes drawn by the user (state "envelopes": output volume, wet of the stages) and the
 * sample of the punch (state "punch", PunchSample.hpp; kept by the factory presets), handed to
 * the audio thread; the elements muted or solo (state "listen", Listening.hpp), from the interface
 * only: not restored with the project.
 */

#include "DistrhoPlugin.hpp"
#include "DistrhoPluginUtils.hpp"
#include "KickLoop.hpp"
#include "KickPlayer.hpp"
#include "Transport.hpp"

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

START_NAMESPACE_DISTRHO

using namespace thumpsten;

static const char* const kModeNames[2] = { "Rendered", "Live" };

class ThumpstenPlugin : public Plugin
{
public:
    ThumpstenPlugin()
        : Plugin(kParamTotal, kThumpstenPresetCount, kStateCount)
    {
        setLatency(static_cast<uint32_t>(KickVoice::latencyFor(getSampleRate())));
        if (isDummyInstance())
            return;   // asked for its description only: no thread
        fPlayer.setRate(getSampleRate());
        fWorker = std::thread([this] { workerLoop(); });
    }

    ~ThumpstenPlugin() override
    {
        if (fWorker.joinable())
        {
            {
                std::lock_guard<std::mutex> lock(fWakeMutex);
                fQuit = true;
            }
            fWake.notify_all();
            fWorker.join();
        }
    }

protected:
    const char* getLabel() const override { return "Thumpsten"; }
    const char* getDescription() const override
    {
        return "Kick generator (hardstyle and more): pitch drop, punch, three distortion stages, resonant sweep, click.";
    }
    const char* getMaker() const override { return "Thumpsten"; }
    const char* getLicense() const override { return "GPL-3.0-or-later"; }
    uint32_t getVersion() const override { return d_version(1, 5, 0); }

    void initParameter(const uint32_t index, Parameter& p) override
    {
        const ThumpstenParamInfo& q = kThumpstenParams[index];
        p.name = q.name;
        p.symbol = q.symbol;
        p.unit = q.unit;
        p.ranges.min = q.min;
        p.ranges.max = q.max;
        p.ranges.def = thumpstenStartValue(static_cast<int>(index));   // the first preset (Kick)
        p.hints = thumpstenIsOutputParam(static_cast<int>(index)) ? kParameterIsOutput : kParameterIsAutomatable;
        if (q.integer)
            p.hints |= kParameterIsInteger;
        else if (q.min > 0.0f && q.max / q.min >= 20.0f)
            p.hints |= kParameterIsLogarithmic;   // frequencies, Q, long times
        switch (index)
        {
        case kParamShape1:
        case kParamShape2:
        case kParamShape3:
            enumeration(p, kShapeNames, kShapeCount);
            break;
        case kParamMode:
            enumeration(p, kModeNames, 2);
            break;
        case kParamPunchSource:
            enumeration(p, kPunchSourceNames, kPunchSourceCount);
            break;
        case kParamPunchWave:
            enumeration(p, kPunchWaveNames, kPunchWaveCount);
            break;
        case kParamPunchRoute:
        case kParamClickRoute:
            enumeration(p, kRouteNames, kRouteCount);
            break;
        case kParamEqPre1:
        case kParamEqPre2:
        case kParamEqPre3:
            enumeration(p, kEqPreNames, 2);
            break;
        case kParamModTarget:
            enumeration(p, kModTargetNames, 3);
            break;
        case kParamClipper:
            enumeration(p, kClipperNames, kClipperCount - kClipperSoft, kClipperSoft);
            break;
        case kParamSustain:
        case kParamLegato:
        case kParamClickStereo:
        case kParamPunchTrack:
        case kParamLooping:
            p.hints |= kParameterIsBoolean;
            break;
        }
    }

    void initProgramName(const uint32_t index, String& name) override
    {
        name = kThumpstenPresets[index].name;
    }

    // states: those of the interface (A / B set, note of the display), kept for the host; the
    // envelopes drawn by the user
    void initState(const uint32_t index, State& state) override
    {
        if (index >= static_cast<uint32_t>(kStateCount))
            return;
        state.key = kStateKeys[index];
        state.defaultValue = "";
        state.label = index == kStateAB ? "A/B comparison" : index == kStateNote ? "Note of the display"
                    : index == kStateEnvelopes ? "Envelopes"
                    : index == kStatePunch ? "Punch sample"
                    : index == kStateListen ? "Elements muted" : "Loop";
        state.hints = index == kStateAB || index == kStateNote ? kStateIsOnlyForUI : 0;
    }

    void setState(const char* const key, const char* const value) override
    {
        if (std::strcmp(key, kStateKeys[kStateListen]) == 0)
        {
            if (value[0] != '!')
                return;   // from a project
            Listening l;
            l.fromString(value + 1);
            fStates[kStateListen] = l.toString().c_str();
            fMuted.store(l.mask(), std::memory_order_relaxed);
            return;
        }
        if (std::strcmp(key, kStateKeys[kStateLoop]) == 0)
        {
            if (value[0] == '!')   // from the interface, not from a project
                fLoopNote.store(value[1] == '\0' ? -1 : std::min(127, std::max(0, std::atoi(value + 1))),
                                std::memory_order_relaxed);
            return;
        }
        for (int i = 0; i < kStateCount; ++i)
            if (std::strcmp(key, kStateKeys[i]) == 0)
                fStates[i] = value;
        if (std::strcmp(key, kStateKeys[kStateEnvelopes]) == 0)
        {
            KickEnvelopes e;
            e.fromString(value);
            setPendingEnvelopes(e);
        }
        else if (std::strcmp(key, kStateKeys[kStatePunch]) == 0)
            setPendingPunch(value);
    }

    String getState(const char* const key) const override
    {
        for (int i = 0; i < kStateCount; ++i)
            if (std::strcmp(key, kStateKeys[i]) == 0)
                return fStates[i];
        return String();
    }

    void loadProgram(const uint32_t index) override
    {
        if (index >= static_cast<uint32_t>(kThumpstenPresetCount))
            return;
        float p[kParamCount];
        thumpstenApplyPreset(static_cast<int>(index), p);
        for (int i = 0; i < kParamCount; ++i)
            if (thumpstenIsPresetParam(i))
                fPlayer.setParam(i, p[i]);
        KickEnvelopes e;
        e.fromString(thumpstenPresetEnvelopes(static_cast<int>(index)));
        fStates[kStateEnvelopes] = e.toString().c_str();
        setPendingEnvelopes(e);
    }

    float getParameterValue(const uint32_t index) const override
    {
        switch (index)
        {
        case kParamLevel: return fLevelDb;
        case kParamTempo: return fTempo;
        case kParamHostTempo: return fHostTempo;
        case kParamLooping: return fLoopNote.load(std::memory_order_relaxed) >= 0 ? 1.0f : 0.0f;
        }
        return fPlayer.param(static_cast<int>(index));
    }

    void setParameterValue(const uint32_t index, const float value) override
    {
        if (index < static_cast<uint32_t>(kParamCount))
            fPlayer.setParam(static_cast<int>(index), index == kParamClipper ? thumpstenAccept(kParamClipper, value) : value);
        else if (index == kParamTempo)
            fTempo = value;
    }

    void activate() override
    {
        if (isDummyInstance())
            return;
        std::lock_guard<std::mutex> lock(fWorkerMutex);   // the worker is not inside the player
        fPlayer.setRate(getSampleRate());
        fLoop.reset();
        fPlayer.setWheel(0.0f);
        fLevel = 0.0f;
        // standalone program: a note played before it started waits in the keyboard, sent as soon as its port is opened
        fNotesIgnored = std::strstr(getPluginFormatName(), "Standalone") != nullptr ? std::lround(0.3 * getSampleRate()) : 0;
        // nothing plays and the cache is empty: the former samples of the punch can go
        std::lock_guard<std::mutex> next(fEnvMutex);
        const PunchSample* const used = fPunchPending ? fPunchNext : fPlayer.punchSample();
        fPlayer.setPunchSample(used);
        fPunchPending = false;
        for (size_t i = fPunches.size(); i-- > 0;)
            if (fPunches[i].get() != used)
                fPunches.erase(fPunches.begin() + static_cast<long>(i));
    }

    void sampleRateChanged(const double rate) override
    {
        setLatency(static_cast<uint32_t>(KickVoice::latencyFor(rate)));
    }

    void run(const float**, float** outputs, const uint32_t frames,
             const MidiEvent* midiEvents, const uint32_t midiEventCount) override
    {
        // the envelopes and the punch set by setState (another thread): taken if not being written
        if (fEnvMutex.try_lock())
        {
            if (fEnvPending)
            {
                fPlayer.setEnvelopes(fEnvNext);
                fEnvPending = false;
            }
            if (fPunchPending)
            {
                fPlayer.setPunchSample(fPunchNext);
                fPunchPending = false;
            }
            fEnvMutex.unlock();
        }
        fPlayer.setMuted(fMuted.load(std::memory_order_relaxed));
        uint32_t n = 0;
        for (uint32_t i = 0; i < midiEventCount && n < kMaxEvents; ++i)
        {
            const MidiEvent& m = midiEvents[i];
            if (m.size < 1 || m.size > MidiEvent::kDataSize)
                continue;
            if (m.data[0] == kButtonStatus)   // standalone program: buttons of the keyboard, for the interface
            {
                if (m.size > 2 && m.data[2] > 0 && fNotesIgnored == 0)
                    buttonsPressed().fetch_or(buttonOf(m.data[1]), std::memory_order_relaxed);
                continue;
            }
            const uint8_t status = m.data[0] & 0xF0;
            if (status == 0xE0 && m.size > 2)   // 14 bits, 8192 at rest
            {
                const int w = (m.data[1] & 0x7F) + 128 * (m.data[2] & 0x7F) - 8192;
                fPlayer.setWheel(kWheelRange * static_cast<float>(w) / (w > 0 ? 8191.0f : 8192.0f));
                continue;
            }
            if (status == 0xB0 && m.size > 1 && m.data[1] == 121)   // reset of the controllers
                fPlayer.setWheel(0.0f);
            KickPlayer::Event& e = fEvents[n];
            e.frame = std::min(m.frame, frames);
            e.note = m.size > 1 ? m.data[1] & 0x7F : 0;
            e.velocity = m.size > 2 ? m.data[2] & 0x7F : 0;
            if (status == 0x90 && e.velocity > 0 && fNotesIgnored > 0)
                continue;
            if (status == 0x90 && e.velocity > 0)
                e.type = KickPlayer::kNoteOn;
            else if (status == 0x80 || status == 0x90)
                e.type = KickPlayer::kNoteOff;
            else if (status == 0xB0 && e.note == 123)
                e.type = KickPlayer::kAllNotesOff;
            else if (status == 0xB0 && e.note == 120)
                e.type = KickPlayer::kAllSoundOff;
            else
                continue;
            ++n;
        }
        fNotesIgnored = std::max(0L, fNotesIgnored - static_cast<long>(frames));
        fPlayer.process(fEvents, loopEvents(static_cast<int>(n), frames), outputs[0], frames, outputs[1]);

        const float fall = std::exp(-static_cast<float>(frames) / (0.25f * static_cast<float>(getSampleRate())));
        fLevel = std::max(fPlayer.peak(), fLevel * fall);
        fLevelDb = fLevel > 0.0f ? std::max(20.0f * std::log10(fLevel), -60.0f) : -60.0f;
    }

private:
    static const uint32_t kMaxEvents = 1024;
    static constexpr float kWheelRange = 12.0f;   // pitch wheel: semitones at its ends
    static const uint32_t kMaxLoopEvents = 64;   // room kept for PLAY

    // the notes of PLAY added to the n events of the block; returns their number
    int loopEvents(const int n, const uint32_t frames)
    {
        const TimePosition& t = getTimePosition();
        const bool host = t.bbt.valid && t.bbt.beatsPerMinute > 0.0;
        fHostTempo = host ? static_cast<float>(t.bbt.beatsPerMinute) : 0.0f;
        double phase = -1.0;
        if (host && t.playing && t.bbt.ticksPerBeat > 0.0 && t.bbt.beatType > 0.0f)
        {
            phase = (t.bbt.beat - 1 + t.bbt.tick / t.bbt.ticksPerBeat) * 4.0 / t.bbt.beatType;   // quarter notes
            phase -= std::floor(phase);
        }
        return fLoop.run(fLoopNote.load(std::memory_order_relaxed), host ? t.bbt.beatsPerMinute : fTempo,
                         getSampleRate(), frames, phase, fEvents, n, kMaxEvents + kMaxLoopEvents);
    }

    static void enumeration(Parameter& p, const char* const* names, const int count, const int first = 0)
    {
        p.hints |= kParameterIsInteger;
        ParameterEnumerationValue* const v = new ParameterEnumerationValue[count];
        for (int i = 0; i < count; ++i)
        {
            v[i].value = static_cast<float>(first + i);
            v[i].label = names[i];
        }
        p.enumValues.count = static_cast<uint8_t>(count);
        p.enumValues.restrictedMode = true;
        p.enumValues.values = v;
    }

    void setPendingEnvelopes(const KickEnvelopes& e)
    {
        std::lock_guard<std::mutex> lock(fEnvMutex);
        fEnvNext = e;
        fEnvPending = true;
    }

    // the samples given are kept until activate(): the audio thread and the cache may use them; one
    // given again (A / B) is found by its text
    void setPendingPunch(const char* const text)
    {
        std::lock_guard<std::mutex> lock(fEnvMutex);
        fPunchNext = nullptr;
        for (const PunchSamplePtr& s : fPunches)
            if (s->text == text)
                fPunchNext = s.get();
        if (fPunchNext == nullptr)
            if (const PunchSamplePtr s = PunchSample::decode(text))
            {
                fPunches.push_back(s);
                fPunchNext = s.get();
            }
        fPunchPending = true;
    }

    void workerLoop()
    {
        std::unique_lock<std::mutex> wake(fWakeMutex);
        while (!fQuit)
        {
            wake.unlock();
            {
                std::lock_guard<std::mutex> lock(fWorkerMutex);
                fPlayer.serviceWorker();
            }
            wake.lock();
            fWake.wait_for(wake, std::chrono::milliseconds(5), [this] { return fQuit; });
        }
    }

    KickPlayer fPlayer;
    String fStates[kStateCount];
    std::mutex fEnvMutex;          // the next five: setState -> run (try_lock there)
    KickEnvelopes fEnvNext;
    bool fEnvPending = false;
    std::vector<PunchSamplePtr> fPunches;
    const PunchSample* fPunchNext = nullptr;
    bool fPunchPending = false;
    std::atomic<unsigned> fMuted { 0 };   // Listening::mask: setState -> run
    KickPlayer::Event fEvents[kMaxEvents + kMaxLoopEvents];
    KickLoop fLoop;
    std::atomic<int> fLoopNote { -1 };    // PLAY: its note, -1 when stopped; setState -> run
    float fTempo = kThumpstenParams[kParamTempo].def, fHostTempo = 0.0f;
    long fNotesIgnored = 0;   // samples left at the start during which the note-ons are dropped
    float fLevel = 0.0f, fLevelDb = -60.0f;

    std::thread fWorker;
    std::mutex fWorkerMutex;   // serviceWorker() against setRate()
    std::mutex fWakeMutex;
    std::condition_variable fWake;
    bool fQuit = false;        // under fWakeMutex

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ThumpstenPlugin)
};

Plugin* createPlugin()
{
    return new ThumpstenPlugin();
}

END_NAMESPACE_DISTRHO
