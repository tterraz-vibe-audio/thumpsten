/*
 * Thumpsten - PLAY: the note of the display played in a loop, one kick per beat (quarter note).
 *
 * Copyright (C) 2026 Thumpsten authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Audio thread, outside DPF (tested in tests/test_player.cpp): adds note-ons and note-offs to the events
 * given to KickPlayer::process.  While the host plays, the kicks are on its beats; otherwise the first
 * one is immediate and the others follow at the tempo, without drift (the beat is kept as a fraction).
 * A key is down for 3/4 of a beat: with Sustain, the tail is heard held, then released.
 */
#ifndef THUMPSTEN_KICK_LOOP_HPP_INCLUDED
#define THUMPSTEN_KICK_LOOP_HPP_INCLUDED

#include "KickPlayer.hpp"

#include <algorithm>
#include <cmath>

namespace thumpsten {

class KickLoop
{
public:
    void reset() { fHeld = -1; fRunning = false; }

    // note: -1, stopped; hostPhase: place of the host in its quarter note at the start of the block,
    // 0 to 1, < 0 if it is not playing; returns the new number of events (sorted by frame, at most max)
    int run(const int note, const double bpm, const double fs, const uint32_t frames, const double hostPhase,
            KickPlayer::Event* const events, int count, const int max)
    {
        if (frames == 0)
            return count;
        if (note < 0)
        {
            release(0, events, count, max);
            fRunning = false;
            return count;
        }
        const double beat = fs * 60.0 / std::min(std::max(bpm, 20.0), 1000.0);   // samples
        if (!fRunning)
        {
            fRunning = true;
            fPhase = 0.0;
            fSince = fs;
        }
        const double phase = hostPhase >= 0.0 ? hostPhase : fPhase;
        // next beat; one less than a sample ago may have been rounded out of the last block
        double next = (phase * beat < 1.0 ? -phase : 1.0 - phase) * beat;
        double since = fSince;   // samples from the last kick to the start of the block
        for (; ; next += beat)
        {
            const long f = std::max(0L, std::lround(next));
            if (f >= static_cast<long>(frames))
                break;
            if (since + f < 0.01 * fs)
                continue;   // the same beat, already played
            release(std::min(fOffIn, f), events, count, max);
            add({ static_cast<uint32_t>(f), KickPlayer::kNoteOn, static_cast<uint8_t>(note), 127 }, events, count, max);
            fHeld = note;
            fOffIn = f + std::lround(0.75 * beat);
            since = -static_cast<double>(f);
        }
        if (fOffIn < static_cast<long>(frames))
            release(fOffIn, events, count, max);
        else
            fOffIn -= static_cast<long>(frames);
        fSince = std::min(since + frames, fs);   // only compared with 10 ms
        fPhase = phase + frames / beat;
        fPhase -= std::floor(fPhase);
        return count;
    }

private:
    // note-off of the key down, if any
    void release(const long frame, KickPlayer::Event* const events, int& count, const int max)
    {
        if (fHeld < 0)
            return;
        add({ static_cast<uint32_t>(frame), KickPlayer::kNoteOff, static_cast<uint8_t>(fHeld), 0 }, events, count, max);
        fHeld = -1;
    }

    // kept sorted by frame, after those of the same frame
    static void add(const KickPlayer::Event& e, KickPlayer::Event* const events, int& count, const int max)
    {
        if (count >= max)
            return;
        int i = count++;
        for (; i > 0 && events[i - 1].frame > e.frame; --i)
            events[i] = events[i - 1];
        events[i] = e;
    }

    bool fRunning = false;
    double fPhase = 0.0;   // place in the beat at the start of the next block, 0 to 1
    double fSince = 0.0;   // samples since the last kick
    int fHeld = -1;        // key down
    long fOffIn = 0;       // samples from the start of the block to its note-off
};

} // namespace thumpsten

#endif
