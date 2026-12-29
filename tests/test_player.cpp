/*
 * Thumpsten - tests of the player (plugin/KickPlayer.hpp: MIDI -> kicks, cache, worker), native
 * build (../build.sh, strict options and those of DPF).  Rate 48 kHz, note 29 (F1) unless said.
 *
 *  1. Rendered mode, kick not rendered yet (live from the start) and from the cache: the samples
 *     of renderKick, to the bit, note-on anywhere in a block; note-off ignored; velocity 64:
 *     samples x 64/127.
 *  2. Live mode, Sustain: head from the cache + live tail == a voice live from the start (note-off
 *     before and after the start of the tail), to the bit; the same without cache.
 *  3. New note: the previous kick fades out within the latency (57 samples); afterwards the output
 *     is the new kick alone, to the bit; the fading kick (output - new kick) has no step larger
 *     than 1.5 x those of the kick; with Clipper, the output stays within 0 dBFS (kicks
 *     retriggered all along the previous one).
 *  4. A setting changed: the cache is not used (the kick of the new settings, to the bit), then
 *     the worker renders it again (used); Mode and Bend do not invalidate it.
 *  5. Legato: a note while a key is held moves the tail (setNote at that sample), its note-off
 *     goes back, the last note-off releases: == a voice driven so, to the bit; during the head
 *     (cache), the move is applied at the start of the tail; Legato off: a new kick.
 *  6. Bend and automation (Live): == a voice given setBend / setLiveParams at the block start.
 *  7. All sound off: silence after the fade; all notes off: the sustain is released.
 *  8. Debounce: no render within 30 ms of a change, then the render.
 *  9. Cache: 20 notes played, the oldest ones dropped (16 kept).
 * 11. Sample of the punch: the kick of renderKick with it, to the bit, live then from the cache; a
 *     sample given or taken away invalidates the cache; elements muted (setMuted): the same.
 * 12. Stereo kick (Width): each channel is the kick of renderKick, to the bit, live then from the
 *     cache; held (Live, Sustain): the same with and without the cache; mono: the same samples on both.
 * 13. PLAY (KickLoop): one kick per beat at the exact sample, whatever the blocks, without drift; on the
 *     beats of a host that plays, none missed nor doubled; note-offs 3/4 of a beat later; stopped: the
 *     key is released; the events stay sorted with those of the host.
 * 10. process() allocates nothing (operator new counted), the worker's kicks installed included.
 */
#include "KickLoop.hpp"
#include "KickPlayer.hpp"

#pragma GCC diagnostic ignored "-Wmismatched-new-delete"   // operator new counted, malloc/free

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <string>
#include <thread>

using namespace thumpsten;

// ------------------------------------------------------------------------------------------------
// operator new counted (test 10)
static std::atomic<long> gNews { 0 };

void* operator new(std::size_t n)
{
    ++gNews;
    if (void* p = std::malloc(n ? n : 1))
        return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

// ------------------------------------------------------------------------------------------------
static int gFailures = 0, gChecks = 0;

static void check(const bool ok, const std::string& what)
{
    ++gChecks;
    if (!ok)
    {
        ++gFailures;
        std::printf("FAIL %s\n", what.c_str());
    }
}

static const double kFs = 48000.0;
static const int kNote = 29;

struct At
{
    long t;            // absolute sample
    uint8_t type, note, velocity;
};

// runs the player for `total` samples in blocks of `block`, events at absolute samples; before
// each block, `hook(start)` may change settings
template <typename Hook>
static std::vector<float> play(KickPlayer& pl, const std::vector<At>& ev, const long total, const int block, Hook hook)
{
    std::vector<float> out(total, 0.0f);
    std::vector<KickPlayer::Event> e;
    size_t k = 0;
    for (long s = 0; s < total; s += block)
    {
        const long n = std::min<long>(block, total - s);
        hook(s);
        e.clear();
        while (k < ev.size() && ev[k].t < s + n)
        {
            e.push_back({ static_cast<uint32_t>(ev[k].t - s), ev[k].type, ev[k].note, ev[k].velocity });
            ++k;
        }
        pl.process(e.data(), static_cast<int>(e.size()), out.data() + s, static_cast<uint32_t>(n));
    }
    return out;
}

static std::vector<float> play(KickPlayer& pl, const std::vector<At>& ev, const long total, const int block = 37)
{
    return play(pl, ev, total, block, [](long) {});
}

static void setAll(KickPlayer& pl, const float* p)
{
    for (int i = 0; i < kParamCount; ++i)
        pl.setParam(i, p[i]);
}

// the kick shifted to start at `at` in a buffer of `total`
static std::vector<float> placed(const std::vector<float>& k, const long at, const long total, const float g = 1.0f)
{
    std::vector<float> y(total, 0.0f);
    for (size_t i = 0; i < k.size() && at + static_cast<long>(i) < total; ++i)
        y[at + i] = g * k[i];
    return y;
}

static bool same(const std::vector<float>& a, const std::vector<float>& b, const long from = 0)
{
    if (a.size() != b.size())
        return false;
    for (size_t i = static_cast<size_t>(from); i < a.size(); ++i)
        if (a[i] != b[i])
            return false;
    return true;
}

// a voice live from the start, events: release, setNote, setBend at samples (relative to the start)
struct VoiceEvent { long t; int kind; double value; };   // 0 release, 1 note (MIDI), 2 bend
static std::vector<float> voiceRef(const float* p, const int note, const long at, const long total,
                                   std::vector<VoiceEvent> ev)
{
    float q[kParamCount];
    std::memcpy(q, p, sizeof(q));
    q[kParamMode] = kModeLive;
    KickVoice v;
    v.start(q, midiToHz(note), kFs);
    std::vector<float> y(total, 0.0f);
    long t = 0;
    size_t k = 0;
    while (at + t < total)
    {
        while (k < ev.size() && ev[k].t <= t)
        {
            if (ev[k].kind == 0)
                v.release();
            else if (ev[k].kind == 1)
                v.setNote(midiToHz(ev[k].value));
            else
                v.setBend(ev[k].value);
            ++k;
        }
        long n = total - at - t;
        if (k < ev.size())
            n = std::min(n, ev[k].t - t);
        v.process(y.data() + at + t, n);
        t += n;
    }
    return y;
}

int main()
{
    float p[kParamCount];
    std::vector<float> r;

    // 1. rendered mode
    for (const int pr : { 0, 1, 2 })
    {
        thumpstenApplyPreset(pr, p);
        renderKick(p, midiToHz(kNote), kFs, r, false);
        const long total = static_cast<long>(r.size()) + 3000;
        for (const bool cached : { false, true })
        {
            KickPlayer pl;
            pl.setRate(kFs);
            setAll(pl, p);
            if (cached)
            {
                play(pl, { { 5, KickPlayer::kNoteOn, kNote, 127 } }, 100);   // asks for it
                pl.serviceWorker(0.0);
                play(pl, { { 0, KickPlayer::kAllSoundOff, 0, 0 } }, 1000);
            }
            const std::vector<float> y = play(pl, { { 1000, KickPlayer::kNoteOn, kNote, 127 },
                                                    { 2000, KickPlayer::kNoteOff, kNote, 0 } }, total);
            check(same(y, placed(r, 1000, total)), "rendered, preset " + std::to_string(pr) + (cached ? ", cached" : ", live"));
            if (cached)
            {
                check(pl.serviceWorker(0.0) == false, "cache already up to date");
                KickPlayer::Event e { 0, KickPlayer::kNoteOn, kNote, 127 };
                float b[16];
                pl.process(&e, 1, b, 16);
                check(pl.playingFromCache(), "played from the cache");
            }
        }
        KickPlayer pl;
        pl.setRate(kFs);
        setAll(pl, p);
        const std::vector<float> y = play(pl, { { 500, KickPlayer::kNoteOn, kNote, 64 } }, total);
        check(same(y, placed(r, 500, total, 64.0f / 127.0f)), "velocity 64, preset " + std::to_string(pr));
    }

    // 1b. Length shorter than the head (start of the live tail): the cache held the tail start past
    // the end of its buffer (written and read out of bounds, Rendered mode too); the kick is the
    // rendered one, or that of a live voice with a sustain (Hold ends where the fade-out starts)
    for (const int pr : { 0, 1, 2 })
        for (const float mode : { 0.0f, 1.0f })
            for (const float sustain : { 0.0f, 1.0f })
            {
                thumpstenApplyPreset(pr, p);
                p[kParamLength] = kThumpstenParams[kParamLength].min;
                p[kParamMode] = mode;
                p[kParamSustain] = sustain;
                renderKick(p, midiToHz(kNote), kFs, r, false);
                const long total = static_cast<long>(r.size()) + 3000;
                KickPlayer pl;
                pl.setRate(kFs);
                setAll(pl, p);
                play(pl, { { 5, KickPlayer::kNoteOn, kNote, 127 } }, 100);
                pl.serviceWorker(0.0);
                play(pl, { { 0, KickPlayer::kAllSoundOff, 0, 0 } }, 1000);
                const long held = total / 2;
                const std::vector<float> y = play(pl, { { 1000, KickPlayer::kNoteOn, kNote, 127 },
                                                        { 1000 + held, KickPlayer::kNoteOff, kNote, 0 } }, total);
                const std::vector<float> ref = mode > 0.5f && sustain > 0.5f
                    ? voiceRef(p, kNote, 1000, total, { { held, 0, 0 } }) : placed(r, 1000, total);
                check(same(y, ref), "short length, cached, preset " + std::to_string(pr)
                      + (mode > 0.5f ? ", live" : ", rendered") + (sustain > 0.5f ? ", sustain" : ""));
            }

    // 1c. volume envelope: played by a voice live from the start and from the cache; a new
    // envelope is a new generation (the kick cached before is not replayed)
    {
        thumpstenApplyPreset(1, p);
        KickEnvelopes env;
        env.e[kEnvOutput].insert(0.4f, 0.3f);
        env.e[kEnvOutput].g[2] = 0.0f;
        env.e[kEnvOutput].t[1] = 0.5f;
        env.attach(thumpstenTargetSlot(kTargetWet + 1), kEnvCurve1);
        env.attach(thumpstenTargetSlot(kParamDrive1), kEnvCurve1, 20.0f, 6.0f);
        env.e[kEnvCurve1].g[0] = 0.0f;   // stage 2 comes in
        renderKick(p, midiToHz(kNote), kFs, r, false, 0, &env);
        const long total = static_cast<long>(r.size()) + 3000;
        for (const bool cached : { false, true })
        {
            KickPlayer pl;
            pl.setRate(kFs);
            setAll(pl, p);
            if (cached)
            {
                play(pl, { { 5, KickPlayer::kNoteOn, kNote, 127 } }, 100);   // rendered without the envelope
                pl.serviceWorker(0.0);
                play(pl, { { 0, KickPlayer::kAllSoundOff, 0, 0 } }, 1000);
            }
            pl.setEnvelopes(env);
            if (cached)
            {
                pl.serviceWorker(0.0);
                play(pl, { { 0, KickPlayer::kAllSoundOff, 0, 0 } }, 100);   // installs it
            }
            const std::vector<float> y = play(pl, { { 1000, KickPlayer::kNoteOn, kNote, 127 } }, total);
            check(same(y, placed(r, 1000, total)), std::string("envelope, ") + (cached ? "cached" : "live"));
            if (cached)
            {
                KickPlayer::Event e { 0, KickPlayer::kNoteOn, kNote, 127 };
                float b[16];
                pl.process(&e, 1, b, 16);
                check(pl.playingFromCache(), "envelope: played from the cache");
            }
        }
    }

    // 2. live mode, sustain
    for (const int pr : { 1, 2 })
    {
        thumpstenApplyPreset(pr, p);
        p[kParamMode] = kModeLive;
        p[kParamSustain] = 1.0f;
        const long tail = KickVoice::tailStartSamples(p, midiToHz(kNote), kFs);
        for (const long held : { tail / 2, tail + 5000, 40000L })
        {
            const long total = held + 40000;
            const std::vector<float> ref = voiceRef(p, kNote, 300, total, { { held, 0, 0 } });
            for (const bool cached : { false, true })
            {
                KickPlayer pl;
                pl.setRate(kFs);
                setAll(pl, p);
                if (cached)
                {
                    play(pl, { { 5, KickPlayer::kNoteOn, kNote, 127 } }, 100);
                    pl.serviceWorker(0.0);
                    play(pl, { { 0, KickPlayer::kAllSoundOff, 0, 0 } }, 1000);
                }
                const std::vector<float> y = play(pl, { { 300, KickPlayer::kNoteOn, kNote, 127 },
                                                        { 300 + held, KickPlayer::kNoteOff, kNote, 0 } }, total, 61);
                check(same(y, ref), "live sustain, preset " + std::to_string(pr) + ", held " + std::to_string(held)
                                    + (cached ? ", cached" : ", live"));
            }
        }
    }

    // 3. new note: fade of the previous kick
    {
        thumpstenApplyPreset(1, p);
        std::vector<float> r2;
        renderKick(p, midiToHz(kNote + 5), kFs, r2, false);
        const long at = 9000, total = at + static_cast<long>(r2.size()) + 100;
        KickPlayer pl;
        pl.setRate(kFs);
        setAll(pl, p);
        const std::vector<float> y = play(pl, { { 0, KickPlayer::kNoteOn, kNote, 127 },
                                                { at, KickPlayer::kNoteOn, kNote + 5, 127 } }, total);
        const long fade = pl.fadeSamples();
        check(fade == 57, "fade: " + std::to_string(fade) + " samples");
        check(same(y, placed(r2, at, total), at + fade), "after the fade: the new kick alone");
        renderKick(p, midiToHz(kNote), kFs, r, false);
        const std::vector<float> nw = placed(r2, at, total);
        double jump = 0.0, typical = 0.0;
        for (long i = at - 200; i < at + fade + 10; ++i)
        {
            const double o1 = static_cast<double>(y[i]) - nw[i], o0 = static_cast<double>(y[i - 1]) - nw[i - 1];
            jump = std::max(jump, std::fabs(o1 - o0));
        }
        for (long i = 4000; i < 9000 + fade; ++i)
            typical = std::max(typical, std::fabs(static_cast<double>(r[i]) - r[i - 1]));
        check(jump <= 1.5 * typical, "fade: largest step " + std::to_string(jump) + " vs " + std::to_string(typical));
        // retriggered at the start of each kick (click and fall on a full tail): within 0 dBFS
        double peak = 0.0;
        KickPlayer pc;
        pc.setRate(kFs);
        setAll(pc, p);
        std::vector<At> ev;
        for (long t = 0; t < 48000; t += 487)
            ev.push_back({ t, KickPlayer::kNoteOn, kNote, 127 });
        for (const float v : play(pc, ev, 48000))
            peak = std::max(peak, std::fabs(static_cast<double>(v)));
        check(peak <= 1.0, "clipper: the sum within 0 dBFS (" + std::to_string(peak) + ")");
    }

    // 4. a setting changed
    {
        thumpstenApplyPreset(1, p);
        KickPlayer pl;
        pl.setRate(kFs);
        setAll(pl, p);
        play(pl, { { 0, KickPlayer::kNoteOn, kNote, 127 } }, 100);
        pl.serviceWorker(0.0);
        pl.setParam(kParamDrive1, 30.0f);
        p[kParamDrive1] = 30.0f;
        renderKick(p, midiToHz(kNote), kFs, r, false);
        const long total = static_cast<long>(r.size()) + 200;
        std::vector<float> y = play(pl, { { 0, KickPlayer::kAllSoundOff, 0, 0 }, { 200, KickPlayer::kNoteOn, kNote, 127 } }, total + 200);
        check(same(std::vector<float>(y.begin() + 200, y.end()), placed(r, 0, total)), "changed setting: the new kick (live)");
        pl.serviceWorker(0.0);
        pl.setParam(kParamMode, 1.0f);
        pl.setParam(kParamBend, 3.0f);
        pl.setParam(kParamMode, 0.0f);
        pl.setParam(kParamBend, 0.0f);
        KickPlayer::Event e[2] = { { 0, KickPlayer::kAllSoundOff, 0, 0 }, { 0, KickPlayer::kNoteOn, kNote, 127 } };
        float b[16];
        pl.process(e, 2, b, 16);
        check(pl.playingFromCache(), "re-rendered, Mode and Bend keep the cache");
        y = play(pl, {}, total - 16);
        std::vector<float> all(b, b + 16);
        all.insert(all.end(), y.begin(), y.end());
        check(same(all, placed(r, 0, total)), "changed setting: the new kick (cache)");
    }

    // 5. legato
    {
        thumpstenApplyPreset(1, p);
        p[kParamMode] = kModeLive;
        p[kParamSustain] = 1.0f;
        p[kParamLegato] = 1.0f;
        p[kParamPortamento] = 50.0f;
        const long total = 60000;
        const std::vector<float> ref = voiceRef(p, kNote, 100, total,
            { { 14000, 1, kNote + 7 }, { 24000, 1, kNote }, { 34000, 0, 0 } });
        for (const bool cached : { false, true })
        {
            KickPlayer pl;
            pl.setRate(kFs);
            setAll(pl, p);
            if (cached)
            {
                play(pl, { { 5, KickPlayer::kNoteOn, kNote, 127 }, { 50, KickPlayer::kNoteOff, kNote, 0 } }, 100);
                pl.serviceWorker(0.0);
                play(pl, { { 0, KickPlayer::kAllSoundOff, 0, 0 } }, 1000);
            }
            const std::vector<float> y = play(pl, { { 100, KickPlayer::kNoteOn, kNote, 127 },
                                                    { 14100, KickPlayer::kNoteOn, kNote + 7, 127 },
                                                    { 24100, KickPlayer::kNoteOff, kNote + 7, 0 },
                                                    { 34100, KickPlayer::kNoteOff, kNote, 0 } }, total);
            check(same(y, ref), std::string("legato") + (cached ? ", cached" : ", live"));
        }
        // during the head, cached: applied at the start of the tail
        const long tail = KickVoice::tailStartSamples(p, midiToHz(kNote), kFs);
        const std::vector<float> ref2 = voiceRef(p, kNote, 100, total, { { tail, 1, kNote + 12 } });
        KickPlayer pl;
        pl.setRate(kFs);
        setAll(pl, p);
        play(pl, { { 5, KickPlayer::kNoteOn, kNote, 127 }, { 50, KickPlayer::kNoteOff, kNote, 0 } }, 100);
        pl.serviceWorker(0.0);
        play(pl, { { 0, KickPlayer::kAllSoundOff, 0, 0 } }, 1000);
        const std::vector<float> y2 = play(pl, { { 100, KickPlayer::kNoteOn, kNote, 127 },
                                                 { 100 + tail / 2, KickPlayer::kNoteOn, kNote + 12, 127 } }, total);
        check(same(y2, ref2), "legato during the head: at the start of the tail");
        // legato off: a new kick
        p[kParamLegato] = 0.0f;
        KickPlayer pn;
        pn.setRate(kFs);
        setAll(pn, p);
        const std::vector<float> y3 = play(pn, { { 100, KickPlayer::kNoteOn, kNote, 127 },
                                                 { 14100, KickPlayer::kNoteOn, kNote + 7, 127 } }, total);
        const std::vector<float> ref3 = voiceRef(p, kNote + 7, 14100, total, {});
        check(same(y3, ref3, 14100 + 57), "legato off: a new kick");
    }

    // 6. bend and automation at block starts
    {
        thumpstenApplyPreset(1, p);
        p[kParamMode] = kModeLive;
        p[kParamSustain] = 1.0f;
        const int block = 128;
        const long total = 128 * 300;
        KickPlayer pl;
        pl.setRate(kFs);
        setAll(pl, p);
        float q[kParamCount];
        std::memcpy(q, p, sizeof(q));
        const std::vector<float> y = play(pl, { { 0, KickPlayer::kNoteOn, kNote, 127 } }, total, block, [&](long s) {
            if (s == 128 * 100)
                pl.setParam(kParamBend, 5.0f);
            if (s == 128 * 200)
                pl.setParam(kParamHighCut2, 2000.0f);
        });
        // reference: setLiveParams changes the generation, so the player plays live; a voice
        // given the same calls at the same samples
        float qq[kParamCount];
        std::memcpy(qq, p, sizeof(qq));
        qq[kParamMode] = kModeLive;
        KickVoice v;
        v.start(qq, midiToHz(kNote), kFs);
        std::vector<float> ref(total);
        for (long s = 0; s < total; s += block)
        {
            if (s == 128 * 100)
                v.setBend(5.0);
            if (s == 128 * 200)
            {
                qq[kParamHighCut2] = 2000.0f;
                v.setLiveParams(qq);
            }
            v.process(ref.data() + s, block);
        }
        check(same(y, ref), "bend and automation == voice");
        // the pitch wheel, added to Bend; nothing in Rendered mode
        std::vector<float> rendered[2];
        for (int w = 0; w < 2; ++w)
        {
            KickPlayer pw;
            pw.setRate(kFs);
            setAll(pw, p);
            pw.setParam(kParamMode, kModeRendered);
            if (w)
                pw.setWheel(-12.0f);
            rendered[w] = play(pw, { { 0, KickPlayer::kNoteOn, kNote, 127 } }, total, block, [](long) {});
        }
        check(same(rendered[0], rendered[1]), "pitch wheel: nothing in Rendered mode");
        std::vector<float> wheel[2];
        for (int w = 0; w < 2; ++w)
        {
            KickPlayer pw;
            pw.setRate(kFs);
            setAll(pw, p);
            pw.setParam(kParamBend, 5.0f);
            wheel[w] = play(pw, { { 0, KickPlayer::kNoteOn, kNote, 127 } }, total, block, [&](long s) {
                if (s == 128 * 100)
                    w ? pw.setWheel(-12.0f) : pw.setParam(kParamBend, -7.0f);
                if (s == 128 * 200)
                    w ? pw.setWheel(0.0f) : pw.setParam(kParamBend, 5.0f);
            });
        }
        check(same(wheel[0], wheel[1]) && !same(wheel[0], y), "pitch wheel == Bend moved as much, and back");
    }

    // 7. all sound off, all notes off
    {
        thumpstenApplyPreset(1, p);
        p[kParamMode] = kModeLive;
        p[kParamSustain] = 1.0f;
        KickPlayer pl;
        pl.setRate(kFs);
        setAll(pl, p);
        std::vector<float> y = play(pl, { { 0, KickPlayer::kNoteOn, kNote, 127 }, { 20000, KickPlayer::kAllSoundOff, 0, 0 } }, 30000);
        bool silent = true;
        for (long i = 20000 + 57; i < 30000; ++i)
            silent = silent && y[i] == 0.0f;
        check(silent && !pl.sounding(), "all sound off: silent after the fade");
        y = play(pl, { { 0, KickPlayer::kNoteOn, kNote, 127 }, { 30000, KickPlayer::kAllNotesOff, 0, 0 } }, 30000 + 48000);
        const std::vector<float> ref = voiceRef(p, kNote, 0, 30000 + 48000, { { 30000, 0, 0 } });
        check(same(y, ref), "all notes off: released");
        check(!pl.sounding(), "all notes off: the kick ends");
    }

    // 8. debounce
    {
        thumpstenApplyPreset(1, p);
        KickPlayer pl;
        pl.setRate(kFs);
        setAll(pl, p);
        play(pl, { { 0, KickPlayer::kNoteOn, kNote, 127 } }, 100);
        pl.serviceWorker(0.0);
        pl.setParam(kParamDrive1, 20.0f);
        check(!pl.serviceWorker(0.03), "debounce: nothing at once");
        std::this_thread::sleep_for(std::chrono::milliseconds(40));
        check(pl.serviceWorker(0.03), "debounce: the render after 30 ms");
    }

    // 9. cache size
    {
        thumpstenApplyPreset(4, p);   // Tok: short
        KickPlayer pl;
        pl.setRate(kFs);
        setAll(pl, p);
        for (int n = 20; n < 40; ++n)
        {
            play(pl, { { 0, KickPlayer::kNoteOn, static_cast<uint8_t>(n), 127 } }, 64);
            pl.serviceWorker(0.0);
        }
        play(pl, {}, 64);   // installs
        int cached = 0;
        for (int n = 20; n < 40; ++n)
        {
            KickPlayer::Event e[2] = { { 0, KickPlayer::kAllSoundOff, 0, 0 }, { 0, KickPlayer::kNoteOn, static_cast<uint8_t>(n), 127 } };
            float b[16];
            pl.process(e, 2, b, 16);
            cached += pl.playingFromCache() ? 1 : 0;
            if (n < 24)
                check(!pl.playingFromCache(), "oldest note dropped: " + std::to_string(n));
        }
        check(cached == KickPlayer::kMaxCached, "notes cached: " + std::to_string(cached));
    }

    // 10. no allocation in process()
    {
        thumpstenApplyPreset(2, p);
        p[kParamMode] = kModeLive;
        p[kParamSustain] = 1.0f;
        p[kParamLegato] = 1.0f;
        KickPlayer pl;
        pl.setRate(kFs);
        setAll(pl, p);
        std::vector<float> out(256);
        std::vector<KickPlayer::Event> ev;
        ev.reserve(8);
        long allocs = 0;
        for (int b = 0; b < 2000; ++b)
        {
            ev.clear();
            if (b % 100 == 0)
                ev.push_back({ 10, KickPlayer::kNoteOn, static_cast<uint8_t>(kNote + (b / 100) % 3), 127 });
            if (b % 100 == 50)
                ev.push_back({ 20, KickPlayer::kNoteOn, static_cast<uint8_t>(kNote + 7), 100 });
            if (b % 100 == 70)
                ev.push_back({ 0, KickPlayer::kNoteOff, static_cast<uint8_t>(kNote + 7), 0 });
            if (b % 100 == 90)
                ev.push_back({ 5, KickPlayer::kAllNotesOff, 0, 0 });
            if (b == 700)
                pl.setParam(kParamDrive2, 20.0f);
            if (b % 300 == 0)
                pl.setParam(kParamBend, static_cast<float>(b % 7));
            if (b % 10 == 0)
                pl.serviceWorker(0.0);   // kicks to install, kicks to free
            const long before = gNews.load();
            pl.process(ev.data(), static_cast<int>(ev.size()), out.data(), 256);
            allocs += gNews.load() - before;
        }
        check(allocs == 0, "allocations in process(): " + std::to_string(allocs));
    }

    // 11. sample of the punch
    {
        thumpstenDefaults(p);
        p[kParamPunchLevel] = -3.0f;
        p[kParamPunchSource] = kPunchSample;
        const PunchSamplePtr s = PunchSample::decode("PWAV1 8000 /38AgP9/AID/fwCA/38AgP9/AID/fwCA x.wav");
        check(s != nullptr, "sample decoded");
        std::vector<float> with, without;
        renderKick(p, midiToHz(kNote), kFs, with, false, 0, nullptr, s.get());
        renderKick(p, midiToHz(kNote), kFs, without, false);
        check(with != without, "the sample is heard");
        KickPlayer pl;
        pl.setRate(kFs);
        setAll(pl, p);
        for (int pass = 0; pass < 4; ++pass)
        {
            const bool on = pass < 2;
            if (pass == 0)
                pl.setPunchSample(s.get());
            if (pass == 2)
                pl.setPunchSample(nullptr);
            const std::vector<float>& want = on ? with : without;
            std::vector<float> out(want.size());
            KickPlayer::Event e = { 0, KickPlayer::kNoteOn, static_cast<uint8_t>(kNote), 127 };
            pl.process(&e, 1, out.data(), 1);
            check(pl.playingFromCache() == (pass % 2 == 1), "sample: cache used only if up to date, pass " + std::to_string(pass));
            pl.process(nullptr, 0, out.data() + 1, static_cast<uint32_t>(out.size()) - 1);
            check(out == want, "sample: the kick of renderKick, pass " + std::to_string(pass));
            pl.process(nullptr, 0, out.data(), 64);   // ended
            pl.serviceWorker(0.0);
        }
    }

    {
        thumpstenApplyPreset(1, p);
        std::vector<float> want;
        renderKick(p, midiToHz(kNote), kFs, want, false, 0, nullptr, nullptr, 1u << kElementClick);
        KickPlayer pl;
        pl.setRate(kFs);
        setAll(pl, p);
        play(pl, { { 0, KickPlayer::kNoteOn, static_cast<uint8_t>(kNote), 127 } }, 48000);
        pl.serviceWorker(0.0);
        pl.setMuted(1u << kElementClick);
        for (int pass = 0; pass < 2; ++pass)
        {
            std::vector<float> out(want.size());
            KickPlayer::Event e = { 0, KickPlayer::kNoteOn, static_cast<uint8_t>(kNote), 127 };
            pl.process(&e, 1, out.data(), 1);
            check(pl.playingFromCache() == (pass == 1), "mute: cache used only if up to date, pass " + std::to_string(pass));
            pl.process(nullptr, 0, out.data() + 1, static_cast<uint32_t>(out.size()) - 1);
            check(out == want, "mute: the kick of renderKick, pass " + std::to_string(pass));
            pl.serviceWorker(0.0);
        }
    }

    // 12. stereo
    for (const bool live : { false, true })
    {
        thumpstenApplyPreset(1, p);
        p[kParamWidth] = 80.0f;
        p[kParamClickStereo] = 1.0f;
        p[kParamMode] = live ? 1.0f : 0.0f;
        p[kParamSustain] = live ? 1.0f : 0.0f;
        std::vector<float> want[2], first[2];
        for (int c = 0; c < 2; ++c)
            renderKick(p, midiToHz(kNote), kFs, want[c], false, 0, nullptr, nullptr, 0, c == 0 ? -1 : 1);
        KickPlayer pl;
        pl.setRate(kFs);
        setAll(pl, p);
        for (int pass = 0; pass < 2; ++pass)
        {
            const uint32_t n = live ? 60000 : static_cast<uint32_t>(want[0].size());
            const uint32_t half = n / 2;
            std::vector<float> l(n), r(n);
            KickPlayer::Event on = { 0, KickPlayer::kNoteOn, static_cast<uint8_t>(kNote), 127 };
            KickPlayer::Event off = { 0, KickPlayer::kNoteOff, static_cast<uint8_t>(kNote), 0 };
            pl.process(&on, 1, l.data(), half, r.data());
            check(pl.playingFromCache() == (pass == 1 && !live), "stereo: cache, pass " + std::to_string(pass));
            pl.process(&off, 1, l.data() + half, n - half, r.data() + half);
            if (!live)
                check(l == want[0] && r == want[1], "stereo: the kick of each channel, pass " + std::to_string(pass));
            else if (pass == 0)
            {
                first[0] = l;
                first[1] = r;
                check(l != r, "stereo: held, two channels");
            }
            else
                check(l == first[0] && r == first[1], "stereo: held, the same from the cache");
            std::vector<float> end(96000);
            pl.process(nullptr, 0, end.data(), 96000);
            pl.serviceWorker(0.0);
        }
    }
    {
        thumpstenApplyPreset(1, p);
        KickPlayer pl;
        pl.setRate(kFs);
        setAll(pl, p);
        std::vector<float> l(4800), r(4800);
        KickPlayer::Event on = { 0, KickPlayer::kNoteOn, static_cast<uint8_t>(kNote), 100 };
        pl.process(&on, 1, l.data(), 4800, r.data());
        check(l == r && pl.peak() > 0.1f, "mono kick: the same samples on both channels");
    }

    // ---- 13. PLAY
    for (const double bpm : { 150.0, 128.0, 173.3, 400.0 })
        for (const int block : { 1, 37, 64, 480, 1024, 96000 })
            for (const double start : { -1.0, 0.0, 0.3 })   // host: stopped, or playing from there (quarter notes)
            {
                const double beat = kFs * 60.0 / bpm;
                const long total = 10 * 48000;
                KickLoop loop;
                std::vector<long> on, off;
                bool sorted = true;
                for (long s = 0; s < total; s += block)
                {
                    const long n = std::min<long>(block, total - s);
                    double phase = start < 0.0 ? -1.0 : start + s / beat;
                    phase -= start < 0.0 ? 0.0 : std::floor(phase);
                    KickPlayer::Event e[80] = { { static_cast<uint32_t>(n / 2), KickPlayer::kNoteOff, 99, 0 } };
                    const int count = loop.run(kNote, bpm, kFs, static_cast<uint32_t>(n), phase, e, 1, 80);
                    for (int i = 0; i < count; ++i)
                    {
                        sorted = sorted && e[i].frame < n && (i == 0 || e[i - 1].frame <= e[i].frame);
                        if (e[i].note == kNote)
                            (e[i].type == KickPlayer::kNoteOn ? on : off).push_back(s + e[i].frame);
                    }
                }
                const double first = start > 0.0 ? (1.0 - start) * beat : 0.0;
                bool good = on.size() == static_cast<size_t>(std::ceil((total - first) / beat - 1e-6));
                for (size_t i = 0; i < on.size(); ++i)
                    good = good && std::fabs(on[i] - (first + i * beat)) <= 1.0;
                for (size_t i = 0; i < off.size(); ++i)
                    good = good && std::fabs(off[i] - on[i] - 0.75 * beat) <= 1.0;
                const std::string what = " at " + std::to_string(bpm) + " BPM, blocks of " + std::to_string(block)
                                       + ", host " + std::to_string(start);
                check(good && off.size() + 1 >= on.size(), "PLAY: one kick per beat" + what);
                check(sorted, "PLAY: events sorted" + what);
            }
    {
        KickLoop loop;
        KickPlayer::Event e[8];
        check(loop.run(-1, 150.0, kFs, 64, -1.0, e, 0, 8) == 0, "PLAY stopped: nothing");
        check(loop.run(kNote, 150.0, kFs, 64, -1.0, e, 0, 8) == 1 && e[0].type == KickPlayer::kNoteOn && e[0].frame == 0,
              "PLAY started: at once");
        check(loop.run(kNote + 1, 150.0, kFs, 64, -1.0, e, 0, 8) == 0, "PLAY, new note: from the next beat");
        check(loop.run(-1, 150.0, kFs, 64, -1.0, e, 0, 8) == 1 && e[0].type == KickPlayer::kNoteOff && e[0].note == kNote,
              "PLAY stopped: the key is released");
        check(loop.run(kNote, 150.0, kFs, 64, -1.0, e, 0, 8) == 1 && e[0].frame == 0, "PLAY started again: at once");
    }

    std::printf("%d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
