/*
 * Thumpsten - DPF plugin description.
 *
 * Copyright (C) 2026 Thumpsten authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef DISTRHO_PLUGIN_INFO_H_INCLUDED
#define DISTRHO_PLUGIN_INFO_H_INCLUDED

#define DISTRHO_PLUGIN_BRAND   "Thumpsten"
#define DISTRHO_PLUGIN_NAME    "Thumpsten"
#define DISTRHO_PLUGIN_URI     "urn:thumpsten"
#define DISTRHO_PLUGIN_CLAP_ID "thumpsten"

#define DISTRHO_PLUGIN_BRAND_ID  Thmp
#define DISTRHO_PLUGIN_UNIQUE_ID Tkck

#define DISTRHO_PLUGIN_HAS_UI        1
#define DISTRHO_PLUGIN_IS_RT_SAFE    1
#define DISTRHO_PLUGIN_IS_SYNTH      1   // MIDI in
#define DISTRHO_PLUGIN_NUM_INPUTS    0
#define DISTRHO_PLUGIN_NUM_OUTPUTS   2   // the same kick on both, unless something is stereo
#define DISTRHO_PLUGIN_WANT_LATENCY  1   // decimation filters: 57 samples at 44.1 and 48 kHz
#define DISTRHO_PLUGIN_WANT_PROGRAMS 1
#define DISTRHO_PLUGIN_WANT_TIMEPOS  1   // tempo and beats of the host, for PLAY
#define DISTRHO_PLUGIN_WANT_STATE    1   // A/B comparison and note of the display, with the project
#define DISTRHO_PLUGIN_WANT_FULL_STATE 1 // the plugin keeps the state strings (getState)
#define DISTRHO_PLUGIN_MINIMUM_BUFFER_SIZE 131072  // LV2: room for the state "punch" (< 80 kB)
#define DISTRHO_UI_USE_NANOVG        1
#define DISTRHO_UI_FILE_BROWSER      1   // EXPORT WAV, sample of the punch
#define DISTRHO_UI_USER_RESIZABLE    1
#define DISTRHO_UI_DEFAULT_WIDTH     1510
#define DISTRHO_UI_DEFAULT_HEIGHT    840

#define DISTRHO_PLUGIN_VST3_CATEGORIES "Instrument|Drum"
#define DISTRHO_PLUGIN_CLAP_FEATURES   "instrument", "drum", "stereo"
#define DISTRHO_PLUGIN_LV2_CATEGORY    "lv2:InstrumentPlugin"

#endif
