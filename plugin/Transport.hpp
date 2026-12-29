/*
 * Thumpsten - standalone program: buttons of a MIDI keyboard (transport), from the audio thread to the interface.
 *
 * Copyright (C) 2026 Thumpsten authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Many keyboards have a second port that speaks Mackie Control: each button is a note.  The patch of DPF
 * (patches/dpf-standalone-midi-ports.patch) gives those notes the status kButtonStatus, undefined in MIDI, so that
 * they are never taken for keys.  Both sides are in the same program: a variable shared by the two is enough.
 */
#ifndef THUMPSTEN_TRANSPORT_HPP_INCLUDED
#define THUMPSTEN_TRANSPORT_HPP_INCLUDED

#include <atomic>
#include <cstdint>

namespace thumpsten {

static const uint8_t kButtonStatus = 0xF5;

enum Button { kButtonPlay = 1, kButtonStop = 2, kButtonPrevious = 4, kButtonNext = 8 };

// notes of Mackie Control; 0: a button without effect here (record, faders touched...)
static inline unsigned buttonOf(const uint8_t note)
{
    switch (note)
    {
    case 94: return kButtonPlay;
    case 93: return kButtonStop;
    case 46: case 91: return kButtonPrevious;   // bank left, rewind
    case 47: case 92: return kButtonNext;       // bank right, fast forward
    default: return 0;
    }
}

// buttons pressed since the interface last looked (bits)
inline std::atomic<unsigned>& buttonsPressed()
{
    static std::atomic<unsigned> pressed { 0 };
    return pressed;
}

} // namespace thumpsten

#endif
