/*
 * Thumpsten - minimal CLAP host (test tool, not shipped): loads bin/<os>/thumpsten.clap, plays
 * notes and settings given on the command line, writes the left output to a WAV file (32-bit
 * float, mono; latency kept, printed).
 *
 *   clap_host PLUGIN.clap out.wav [-r RATE] [-b BLOCK] [-t MS]
 *             [-n NOTE@MS[:VEL]] [-o NOTE@MS] [symbol=value[@MS] ...] [-w MS]
 *   -n note-on (velocity 0-127, default 127), -o note-off, symbol=value@MS a parameter change
 *   (default at 0), -t length (default 1500 ms), -w sleep MS (real time) after the first block,
 *   so the plugin's thread renders the kicks (default 0: the first notes are played live).
 *
 * Copyright (C) 2026 Thumpsten authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "ThumpstenParams.hpp"
#include "../dpf/distrho/src/clap/entry.h"
#include "../dpf/distrho/src/clap/events.h"
#include "../dpf/distrho/src/clap/host.h"
#include "../dpf/distrho/src/clap/plugin-factory.h"
#include "../dpf/distrho/src/clap/process.h"
#include "../dpf/distrho/src/clap/ext/latency.h"
#include "../dpf/distrho/src/clap/ext/params.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <string>
#include <thread>
#include <vector>

struct Ev
{
    double ms;
    int kind;       // 0 note-on, 1 note-off, 2 parameter
    int key;
    double value;   // velocity 0-127, or the parameter value
};

static bool writeWav(const char* const path, const std::vector<float>& x, const unsigned rate)
{
    FILE* const f = std::fopen(path, "wb");
    if (!f)
        return false;
    const uint32_t data = static_cast<uint32_t>(x.size() * 4);
    auto u32 = [f](uint32_t v) { unsigned char b[4] = { (unsigned char)v, (unsigned char)(v >> 8),
                                  (unsigned char)(v >> 16), (unsigned char)(v >> 24) }; std::fwrite(b, 1, 4, f); };
    auto u16 = [f](unsigned v) { unsigned char b[2] = { (unsigned char)v, (unsigned char)(v >> 8) };
                                 std::fwrite(b, 1, 2, f); };
    std::fwrite("RIFF", 1, 4, f); u32(36 + data); std::fwrite("WAVE", 1, 4, f);
    std::fwrite("fmt ", 1, 4, f); u32(16); u16(3); u16(1); u32(rate); u32(rate * 4); u16(4); u16(32);
    std::fwrite("data", 1, 4, f); u32(data);
    for (const float v : x)
    {
        uint32_t b;
        std::memcpy(&b, &v, 4);
        u32(b);
    }
    return std::fclose(f) == 0;
}

// events of one block, in the CLAP layout
struct EventList
{
    std::vector<clap_event_note> notes;
    std::vector<clap_event_param_value> params;
    std::vector<const clap_event_header*> order;

    static uint32_t size(const clap_input_events* l)
    {
        return static_cast<uint32_t>(static_cast<const EventList*>(l->ctx)->order.size());
    }
    static const clap_event_header* get(const clap_input_events* l, uint32_t i)
    {
        return static_cast<const EventList*>(l->ctx)->order[i];
    }
};

static bool pushEvent(const clap_output_events*, const clap_event_header*) { return true; }

static const void* hostExtension(const clap_host*, const char*) { return nullptr; }
static void hostNothing(const clap_host*) {}

int main(int argc, char** argv)
{
    if (argc < 3)
    {
        std::fprintf(stderr, "usage: clap_host PLUGIN.clap out.wav [-r RATE] [-b BLOCK] [-t MS] "
                             "[-n NOTE@MS[:VEL]] [-o NOTE@MS] [symbol=value[@MS]] [-w MS]\n");
        return 1;
    }
    double rate = 48000.0, total = 1500.0, waitMs = 0.0;
    int block = 256;
    std::vector<Ev> evs;
    for (int i = 3; i < argc; ++i)
    {
        const std::string a = argv[i];
        if ((a == "-r" || a == "-b" || a == "-t" || a == "-n" || a == "-o" || a == "-w") && i + 1 < argc)
        {
            const char* const v = argv[++i];
            const char* const at = std::strchr(v, '@');
            if (a == "-r") rate = std::atof(v);
            else if (a == "-b") block = std::atoi(v);
            else if (a == "-t") total = std::atof(v);
            else if (a == "-w") waitMs = std::atof(v);
            else
            {
                const char* const colon = at ? std::strchr(at, ':') : nullptr;
                evs.push_back({ at ? std::atof(at + 1) : 0.0, a == "-n" ? 0 : 1, std::atoi(v),
                                colon ? std::atof(colon + 1) : 127.0 });
            }
            continue;
        }
        const size_t eq = a.find('=');
        const int id = eq == std::string::npos ? -1 : thumpstenFindParam(a.substr(0, eq).c_str());
        if (id < 0)
        {
            std::fprintf(stderr, "unknown argument: %s\n", a.c_str());
            return 1;
        }
        const size_t at = a.find('@', eq);
        evs.push_back({ at == std::string::npos ? 0.0 : std::atof(a.c_str() + at + 1), 2, id, std::atof(a.c_str() + eq + 1) });
    }
    std::stable_sort(evs.begin(), evs.end(), [](const Ev& x, const Ev& y) { return x.ms < y.ms; });

    void* const lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!lib)
    {
        std::fprintf(stderr, "dlopen: %s\n", dlerror());
        return 1;
    }
    const clap_plugin_entry* const entry = static_cast<const clap_plugin_entry*>(dlsym(lib, "clap_entry"));
    if (!entry || !entry->init(argv[1]))
        return 1;
    const clap_plugin_factory* const factory =
        static_cast<const clap_plugin_factory*>(entry->get_factory(CLAP_PLUGIN_FACTORY_ID));
    const clap_plugin_descriptor* const desc = factory->get_plugin_descriptor(factory, 0);
    clap_host host {};
    host.clap_version = CLAP_VERSION;
    host.name = "thumpsten-test-host";
    host.vendor = "";
    host.url = "";
    host.version = "1";
    host.get_extension = hostExtension;
    host.request_restart = hostNothing;
    host.request_process = hostNothing;
    host.request_callback = hostNothing;
    const clap_plugin* const plugin = factory->create_plugin(factory, &host, desc->id);
    if (!plugin || !plugin->init(plugin))
        return 1;

    const clap_plugin_params* const params = static_cast<const clap_plugin_params*>(plugin->get_extension(plugin, CLAP_EXT_PARAMS));
    const clap_plugin_latency* const lat = static_cast<const clap_plugin_latency*>(plugin->get_extension(plugin, CLAP_EXT_LATENCY));
    if (!plugin->activate(plugin, rate, 1, static_cast<uint32_t>(block)) || !plugin->start_processing(plugin))
        return 1;
    std::printf("%s %s, latency %u samples, %u parameters\n", desc->name, desc->version,
                lat ? lat->get(plugin) : 0u, params ? params->count(plugin) : 0u);

    const long frames = std::lround(total * 1e-3 * rate);
    std::vector<float> outL(frames), outR(frames);
    std::vector<float> bufL(block), bufR(block);
    size_t next = 0;
    for (long s = 0; s < frames; s += block)
    {
        const uint32_t n = static_cast<uint32_t>(std::min<long>(block, frames - s));
        EventList list;
        list.notes.reserve(evs.size());
        list.params.reserve(evs.size());
        for (; next < evs.size() && std::lround(evs[next].ms * 1e-3 * rate) < s + n; ++next)
        {
            const Ev& e = evs[next];
            const uint32_t t = static_cast<uint32_t>(std::max<long>(0, std::lround(e.ms * 1e-3 * rate) - s));
            if (e.kind == 2)
            {
                clap_event_param_value p {};
                p.header = { sizeof(p), t, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0 };
                p.param_id = static_cast<clap_id>(e.key);
                p.note_id = -1; p.port_index = -1; p.channel = -1; p.key = -1;
                p.value = e.value;
                list.params.push_back(p);
                list.order.push_back(&list.params.back().header);
            }
            else
            {
                clap_event_note m {};
                m.header = { sizeof(m), t, CLAP_CORE_EVENT_SPACE_ID,
                             static_cast<uint16_t>(e.kind == 0 ? CLAP_EVENT_NOTE_ON : CLAP_EVENT_NOTE_OFF), 0 };
                m.note_id = -1; m.port_index = 0; m.channel = 0; m.key = static_cast<int16_t>(e.key);
                m.velocity = e.kind == 0 ? e.value / 127.0 : 0.0;
                list.notes.push_back(m);
                list.order.push_back(&list.notes.back().header);
            }
        }
        const clap_input_events in { &list, EventList::size, EventList::get };
        const clap_output_events out { nullptr, pushEvent };
        float* chans[2] = { bufL.data(), bufR.data() };
        clap_audio_buffer ob {};
        ob.data32 = chans;
        ob.channel_count = 2;
        clap_process proc {};
        proc.steady_time = s;
        proc.frames_count = n;
        proc.audio_outputs = &ob;
        proc.audio_outputs_count = 1;
        proc.in_events = &in;
        proc.out_events = &out;
        plugin->process(plugin, &proc);
        std::copy(bufL.begin(), bufL.begin() + n, outL.begin() + s);
        std::copy(bufR.begin(), bufR.begin() + n, outR.begin() + s);
        if (s == 0 && waitMs > 0.0)
            std::this_thread::sleep_for(std::chrono::duration<double, std::milli>(waitMs));
    }
    bool same = true;
    for (long i = 0; i < frames; ++i)
        same = same && outL[i] == outR[i];
    float peak = 0.0f;
    for (const float v : outL)
        peak = std::max(peak, std::fabs(v));
    std::printf("left == right: %s, peak %.2f dBFS\n", same ? "yes" : "NO", 20.0 * std::log10(std::max(peak, 1e-9f)));

    plugin->stop_processing(plugin);
    plugin->deactivate(plugin);
    plugin->destroy(plugin);
    entry->deinit();
    dlclose(lib);
    return writeWav(argv[2], outL, static_cast<unsigned>(rate)) ? 0 : 1;
}
