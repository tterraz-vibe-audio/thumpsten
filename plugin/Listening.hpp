/*
 * Thumpsten - mute and solo of the elements of the kick: a way to listen, not a setting of the sound.
 *
 * Copyright (C) 2026 Thumpsten authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Sources (body, punch, click, sub): on, muted or solo; once one is solo, those that are not are silent.
 * Treatments (the stages, the sweep): on or bypassed.
 * Sent by the interface to the plugin as the state "listen", "!" + toString(); the plugin gives it
 * back without the "!" (to an interface opened later), and ignores a text without it: a project
 * loaded again starts with the whole kick (the host saves the state, nobody forgets a mute).
 */
#ifndef THUMPSTEN_LISTENING_HPP_INCLUDED
#define THUMPSTEN_LISTENING_HPP_INCLUDED

#include <string>

namespace thumpsten {

enum KickElement {
    kElementBody = 0, kElementPunch, kElementClick, kElementSub, kSourceCount,
    kElementStage1 = kSourceCount, kElementSweep, kElementStage2, kElementStage3, kElementCount
};

struct Listening
{
    enum { kOn = 0, kMuted, kSolo };   // treatments: kMuted = bypassed, never kSolo

    int state[kElementCount] = {};

    // a button pressed: that state, or back to on
    void toggle(const int element, const int s) { state[element] = state[element] == s ? kOn : s; }

    bool removed(const int element) const
    {
        if (element < 0)
            return false;
        if (element >= kSourceCount)
            return state[element] != kOn;
        for (int i = 0; i < kSourceCount; ++i)
            if (state[i] == kSolo)
                return state[element] != kSolo;
        return state[element] == kMuted;
    }

    // what the engine leaves out (KickVoice::setMuted): bit k = element k
    unsigned mask() const
    {
        unsigned m = 0;
        for (int k = 0; k < kElementCount; ++k)
            if (removed(k))
                m |= 1u << k;
        return m;
    }

    bool any() const { return !toString().empty(); }

    // one digit per element; empty: the whole kick
    std::string toString() const
    {
        std::string s;
        bool some = false;
        for (const int v : state)
        {
            s += static_cast<char>('0' + v);
            some = some || v != kOn;
        }
        return some ? s : std::string();
    }

    void fromString(const std::string& s)
    {
        for (int k = 0; k < kElementCount; ++k)
        {
            const int v = s.size() == static_cast<size_t>(kElementCount) ? s[static_cast<size_t>(k)] - '0' : 0;
            state[k] = v >= kOn && v <= (k < kSourceCount ? kSolo : kMuted) ? v : kOn;
        }
    }
};

} // namespace thumpsten

#endif
