/*
 * Thumpsten - the player: MIDI notes -> kicks, outside DPF (tested in tests/test_player.cpp).
 *
 * Copyright (C) 2026 Thumpsten authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Threads:
 *   audio:  setParam(), process() (no lock, no allocation, no free);
 *   worker: serviceWorker(), called by a thread of the plugin every few ms: renders the kicks of
 *           the notes played lately (renderKickAndTail) and frees those no longer used;
 *   other:  setRate() (activate, sample rate change: the audio thread is stopped).
 * Cache: one kick per note (at most kMaxCached notes, the most recently played), tagged with the
 * generation of the settings (fGen: +1 at each change of a setting of the sound, i.e. all but
 * Mode and Bend) and the rate.  Hand-over: the worker pushes new kicks into fFresh (lock-free
 * ring), the audio thread installs them and pushes the replaced ones into fRetired (freed by the
 * worker; a kick still played waits in fDeferred).  The worker renders once the settings have not
 * changed for `debounce` seconds (automation: no stream of useless renders).
 *
 * Playing (monophonic):
 *   note-on: a new kick; the previous one fades out (linearly) within the latency of the voice
 *     (57 samples at 48 kHz: 1.2 ms; 0.25 ms at 192 kHz): it is gone when the new kick comes out
 *     of the decimation filters, the two do not add up (up to +4 dBFS with a 3 ms fade, so the
 *     clipped kicks stay within 0 dBFS; decision of 2026-12-02).  Cached kick of this note and of the
 *     current settings: replayed from its buffer; otherwise a voice live from the start (the same
 *     samples, to the bit: tests/test_engine.cpp 11), the kick being rendered meanwhile;
 *   Rendered mode: the whole buffer, note-off ignored, Bend and automation ignored;
 *   Live mode: the head from the buffer, then the tail voice (KickVoice) runs: note-off releases
 *     it (Sustain), Bend and the automation of the drives, filters, Out low cut and Output are
 *     followed (setBend, setLiveParams, at each block);
 *   Legato (Live mode, Legato on): a note-on while a key is held and the kick sounds moves the tail
 *     to the new note (setNote, in Portamento); its note-off goes back to the previous held note,
 *     the last note-off releases.  A note-on during the head is applied when the tail starts;
 *   velocity: gain velocity / 127 after the voice (linear in amplitude);
 *   envelopes of the user (setEnvelopes): a setting of the sound like the parameters (a new
 *     generation); a kick already sounding keeps the envelope it started with;
 *   sample of the punch (setPunchSample): a setting of the sound too; the caller keeps it alive
 *     as long as a kick or the cache may use it (after setRate(): only the current one);
 *   elements muted (setMuted, Listening::mask): a setting of the sound too, from the next kick;
 *   all notes off (CC 123): release; all sound off (CC 120): every kick fades out as above.
 * Output: two channels (the right one optional), the same samples unless the kick is stereo
 * (KickVoice::stereo: then two voices, StereoVoice); latency KickVoice::latencyFor(rate).
 */
#ifndef THUMPSTEN_KICK_PLAYER_HPP_INCLUDED
#define THUMPSTEN_KICK_PLAYER_HPP_INCLUDED

#include "KickEngine.hpp"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <vector>

namespace thumpsten {

// single producer, single consumer ring of pointers (or small values), lock-free
template <typename T, unsigned N>
class SpscRing
{
public:
    bool push(const T v)
    {
        const unsigned h = fHead.load(std::memory_order_relaxed), n = (h + 1) % N;
        if (n == fTail.load(std::memory_order_acquire))
            return false;
        fBuf[h] = v;
        fHead.store(n, std::memory_order_release);
        return true;
    }

    bool pop(T& v)
    {
        const unsigned t = fTail.load(std::memory_order_relaxed);
        if (t == fHead.load(std::memory_order_acquire))
            return false;
        v = fBuf[t];
        fTail.store((t + 1) % N, std::memory_order_release);
        return true;
    }

private:
    T fBuf[N] = {};
    std::atomic<unsigned> fHead { 0 }, fTail { 0 };
};

// a kick of the cache (empty: drop the kick of this note)
struct CachedKick
{
    int note = 0;
    unsigned gen = 0;
    double rate = 0.0;
    bool empty = false;
    RenderedKick k;
};

// the live voice of a kick: one KickVoice for both channels, or one for each
class StereoVoice
{
public:
    void start(const float* const p, const double noteHz, const double fs, const KickEnvelopes& env,
               const PunchSample* const punch, const unsigned muted)
    {
        fStereo = KickVoice::stereo(p, punch, muted, &env);
        each([&](KickVoice& v, const int channel) {
            v.setChannel(fStereo ? channel : 0);
            v.setEnvelopes(env);
            v.setPunchSample(punch);
            v.setMuted(muted);
            v.start(p, noteHz, fs);
        });
    }

    // the tail of a rendered kick
    void take(const RenderedKick& k)
    {
        fStereo = k.stereo();
        fLeft = k.tail;
        if (fStereo)
            fRight = k.tailRight;
    }

    void process(float* const left, float* const right, const int n)
    {
        fLeft.process(left, n);
        if (fStereo)
            fRight.process(right, n);
        else
            std::copy(left, left + n, right);
    }

    bool active() const { return fLeft.active(); }   // both end together
    void release() { each([](KickVoice& v, int) { v.release(); }); }
    void setNote(const double hz) { each([=](KickVoice& v, int) { v.setNote(hz); }); }
    void setBend(const double st) { each([=](KickVoice& v, int) { v.setBend(st); }); }
    void setLiveParams(const float* const p) { each([=](KickVoice& v, int) { v.setLiveParams(p); }); }

private:
    template <typename F> void each(const F& f)
    {
        f(fLeft, -1);
        if (fStereo)
            f(fRight, 1);
    }

    KickVoice fLeft, fRight;
    bool fStereo = false;
};

class KickPlayer
{
public:
    static const int kMaxCached = 16;   // notes kept rendered
    static const int kMaxHeld = 16;     // keys held remembered (legato)
    static const int kVoices = 3;       // the kick played + two fading out

    enum EventType : uint8_t { kNoteOn, kNoteOff, kAllNotesOff, kAllSoundOff };
    struct Event
    {
        uint32_t frame;
        uint8_t type, note, velocity;
    };

    KickPlayer()
    {
        thumpstenStartValues(fP);
        for (int i = 0; i < kParamCount; ++i)
            fShared[i].store(fP[i], std::memory_order_relaxed);
        shareEnvelopes();
        for (int n = 0; n < 128; ++n)
            fDelivered[n] = ~0u;
    }

    ~KickPlayer()
    {
        clearAll();
        CachedKick* c;
        while (fFresh.pop(c))
            delete c;
    }

    KickPlayer(const KickPlayer&) = delete;
    KickPlayer& operator=(const KickPlayer&) = delete;

    // not real-time (the audio thread is stopped): new rate, everything stopped and dropped
    void setRate(const double fs)
    {
        clearAll();
        fRate = fs;
        fSharedRate.store(fs, std::memory_order_relaxed);
        fFadeLen = std::max(1, KickVoice::latencyFor(fs));
        fGen.fetch_add(1, std::memory_order_release);
    }

    double rate() const { return fRate; }
    int fadeSamples() const { return fFadeLen; }   // fade-out of a kick cut by the next one
    int latency() const { return KickVoice::latencyFor(fRate); }

    // audio thread (or the host's, never at the same time as process)
    void setParam(const int i, const float v)
    {
        if (i < 0 || i >= kParamCount || fP[i] == v)
            return;
        fP[i] = v;
        fShared[i].store(v, std::memory_order_relaxed);
        if (i != kParamMode && i != kParamBend)
            fGen.fetch_add(1, std::memory_order_release);
    }

    float param(const int i) const { return fP[i]; }

    // audio thread: pitch wheel, semitones, added to Bend from the next block on (Live mode, like it)
    void setWheel(const float semitones) { fWheel = semitones; }

    // audio thread (or the host's, never at the same time as process)
    void setEnvelopes(const KickEnvelopes& e)
    {
        if (e == fEnvs)
            return;
        fEnvs = e;
        shareEnvelopes();
        fGen.fetch_add(1, std::memory_order_release);
    }

    const KickEnvelopes& envelopes() const { return fEnvs; }

    // audio thread (or the host's, never at the same time as process); s is not owned
    void setPunchSample(const PunchSample* const s)
    {
        if (s == fPunch.load(std::memory_order_relaxed))
            return;
        fPunch.store(s, std::memory_order_release);
        fGen.fetch_add(1, std::memory_order_release);
    }

    // audio thread
    void setMuted(const unsigned mask)
    {
        if (mask == fMuted.load(std::memory_order_relaxed))
            return;
        fMuted.store(mask, std::memory_order_release);
        fGen.fetch_add(1, std::memory_order_release);
    }

    const PunchSample* punchSample() const { return fPunch.load(std::memory_order_relaxed); }

    // audio thread: events sorted by frame; out: `frames` mono samples (overwritten)
    void process(const Event* const events, const int count, float* const out, const uint32_t frames,
                 float* const right = nullptr)
    {
        install();
        retryDeferred();
        followSettings();
        uint32_t done = 0;
        int e = 0;
        while (done < frames || e < count)
        {
            while (e < count && events[e].frame <= done)
                handle(events[e++]);
            if (done >= frames)
                break;
            uint32_t end = frames;
            if (e < count)
                end = std::min(frames, std::max(done + 1, events[e].frame));
            render(out + done, right != nullptr ? right + done : nullptr, end - done);
            done = end;
        }
        float peak = 0.0f;
        for (uint32_t i = 0; i < frames; ++i)
            peak = std::max(peak, std::max(std::fabs(out[i]), right != nullptr ? std::fabs(right[i]) : 0.0f));
        fPeak = peak;
    }

    float peak() const { return fPeak; }   // last block
    bool sounding() const
    {
        for (const Voice& v : fVoice)
            if (v.on)
                return true;
        return false;
    }
    bool playingFromCache() const { return fVoice[0].on && fVoice[0].kick != nullptr; }   // tests

    // worker thread: frees, renders; true if something was done
    bool serviceWorker(const double debounce = 0.03)
    {
        bool did = false;
        CachedKick* c;
        while (fRetired.pop(c))
        {
            delete c;
            did = true;
        }
        uint8_t note;
        while (fPlayed.pop(note))
            touch(note);

        const unsigned g = fGen.load(std::memory_order_acquire);
        const auto now = std::chrono::steady_clock::now();
        if (g != fWorkerGen)
        {
            fWorkerGen = g;
            fChanged = now;
        }
        if (std::chrono::duration<double>(now - fChanged).count() < debounce)
            return did;

        for (const int n : fLru)
        {
            if (fDelivered[n] == g)
                continue;
            float p[kParamCount];
            for (int i = 0; i < kParamCount; ++i)
                p[i] = fShared[i].load(std::memory_order_relaxed);
            KickEnvelopes env;
            for (int k = 0; k < kEnvCount; ++k)
            {
                UserEnvelope& e = env.e[k];
                e.count = fEnvCount[k].load(std::memory_order_relaxed);
                for (int i = 0; i < UserEnvelope::kMaxPoints; ++i)
                {
                    e.u[i] = fEnvShared[k][0][i].load(std::memory_order_relaxed);
                    e.g[i] = fEnvShared[k][1][i].load(std::memory_order_relaxed);
                    e.t[i] = fEnvShared[k][2][i].load(std::memory_order_relaxed);
                }
            }
            for (int i = 0; i < kTargetSlots; ++i)
                env.attach(i, fLinkCurve[i].load(std::memory_order_relaxed), fLinkLow[i].load(std::memory_order_relaxed),
                           fLinkHigh[i].load(std::memory_order_relaxed));
            const double fs = fSharedRate.load(std::memory_order_relaxed);
            const PunchSample* const punch = fPunch.load(std::memory_order_acquire);
            const unsigned muted = fMuted.load(std::memory_order_acquire);
            if (fGen.load(std::memory_order_acquire) != g)
                return did;   // changed while copying: later
            env.sanitize();   // valid as given (no change when it was not torn)
            CachedKick* const k = new CachedKick;
            k->note = n;
            k->gen = g;
            k->rate = fs;
            renderKickAndTail(p, midiToHz(n), fs, k->k, 0, &env, punch, muted);
            if (!fFresh.push(k))
            {
                delete k;
                return did;
            }
            fDelivered[n] = g;
            did = true;
            if (fGen.load(std::memory_order_acquire) != g)
                return did;
        }
        return did;
    }

private:
    // copy of the envelopes read by the worker
    void shareEnvelopes()
    {
        for (int i = 0; i < kTargetSlots; ++i)
        {
            fLinkCurve[i].store(fEnvs.link[i].curve, std::memory_order_relaxed);
            fLinkLow[i].store(fEnvs.link[i].low, std::memory_order_relaxed);
            fLinkHigh[i].store(fEnvs.link[i].high, std::memory_order_relaxed);
        }
        for (int k = 0; k < kEnvCount; ++k)
        {
            const UserEnvelope& e = fEnvs.e[k];
            fEnvCount[k].store(e.count, std::memory_order_relaxed);
            for (int i = 0; i < UserEnvelope::kMaxPoints; ++i)
            {
                fEnvShared[k][0][i].store(e.u[i], std::memory_order_relaxed);
                fEnvShared[k][1][i].store(e.g[i], std::memory_order_relaxed);
                fEnvShared[k][2][i].store(e.t[i], std::memory_order_relaxed);
            }
        }
    }

    struct Voice
    {
        bool on = false;
        int note = 0;
        bool liveMode = false;          // the mode of the note
        const CachedKick* kick = nullptr;   // buffer replayed (head, or the whole kick)
        long pos = 0, headEnd = 0;
        bool live = false;              // `v` runs
        StereoVoice v;
        float gain = 1.0f;
        int fade = 0;                   // > 0: fading out, samples left
        bool released = false;          // note-off during the head
        double pendingHz = 0.0;         // legato during the head
    };

    static const int kChunk = 64;

    // worker: note played -> front of the list; the one beyond kMaxCached is dropped
    void touch(const int note)
    {
        for (size_t i = 0; i < fLru.size(); ++i)
            if (fLru[i] == note)
            {
                fLru.erase(fLru.begin() + static_cast<long>(i));
                break;
            }
        fLru.insert(fLru.begin(), note);
        if (static_cast<int>(fLru.size()) > kMaxCached)
        {
            const int drop = fLru.back();
            CachedKick* const k = new CachedKick;
            k->note = drop;
            k->empty = true;
            if (fFresh.push(k))
            {
                fLru.pop_back();
                fDelivered[drop] = ~0u;
            }
            else
                delete k;
        }
    }

    bool inUse(const CachedKick* const c) const
    {
        for (const Voice& v : fVoice)
            if (v.on && v.kick == c)
                return true;
        return false;
    }

    void retire(CachedKick* const c)
    {
        if (c == nullptr)
            return;
        if (!inUse(c) && fRetired.push(c))
            return;
        if (fDeferredCount < kDeferredMax)
            fDeferred[fDeferredCount++] = c;
        // else: kept forever (cannot happen: at most kVoices kicks are in use)
    }

    void retryDeferred()
    {
        int k = 0;
        for (int i = 0; i < fDeferredCount; ++i)
        {
            CachedKick* const c = fDeferred[i];
            if (inUse(c) || !fRetired.push(c))
                fDeferred[k++] = c;
        }
        fDeferredCount = k;
    }

    // audio: kicks rendered by the worker
    void install()
    {
        CachedKick* c;
        while (fFresh.pop(c))
        {
            if (c->empty || c->rate != fRate)
            {
                if (c->empty)
                {
                    CachedKick* const old = fSlot[c->note];
                    fSlot[c->note] = nullptr;
                    retire(old);
                }
                retire(c);
                continue;
            }
            CachedKick* const old = fSlot[c->note];
            fSlot[c->note] = c;
            retire(old);
        }
    }

    // not real-time: everything dropped (setRate, destructor)
    void clearAll()
    {
        for (Voice& v : fVoice)
        {
            v.on = false;
            v.kick = nullptr;
        }
        fHeldCount = 0;
        for (CachedKick*& s : fSlot)
        {
            delete s;
            s = nullptr;
        }
        for (int i = 0; i < fDeferredCount; ++i)
            delete fDeferred[i];
        fDeferredCount = 0;
        CachedKick* c;
        while (fRetired.pop(c))
            delete c;
    }

    double bend() const { return fP[kParamBend] + fWheel; }

    // Bend, wheel and automation, once per block, to the live tails
    void followSettings()
    {
        for (Voice& v : fVoice)
            if (v.on && v.live && v.liveMode)
            {
                v.v.setBend(bend());
                v.v.setLiveParams(fP);
            }
    }

    bool liveMode() const { return fP[kParamMode] > 0.5f; }
    bool legato() const { return liveMode() && fP[kParamLegato] > 0.5f; }

    void handle(const Event& e)
    {
        switch (e.type)
        {
        case kNoteOn: noteOn(e.note & 127, e.velocity); break;
        case kNoteOff: noteOff(e.note & 127); break;
        case kAllNotesOff:
            fHeldCount = 0;
            if (fVoice[0].on)
                releaseVoice(fVoice[0]);
            break;
        default:   // all sound off
            fHeldCount = 0;
            for (Voice& v : fVoice)
                if (v.on && v.fade == 0)
                    v.fade = fFadeLen;
            break;
        }
    }

    void noteOn(const int note, const uint8_t velocity)
    {
        const bool held = fHeldCount > 0;
        removeHeld(note);
        if (fHeldCount == kMaxHeld)
            removeHeldAt(0);
        fHeld[fHeldCount++] = note;
        Voice& cur = fVoice[0];
        if (legato() && held && cur.on && cur.fade == 0 && cur.liveMode && !cur.released)
        {
            moveTo(cur, note);
            return;
        }
        startKick(note, velocity);
    }

    void noteOff(const int note)
    {
        const bool wasTop = fHeldCount > 0 && fHeld[fHeldCount - 1] == note;
        removeHeld(note);
        Voice& cur = fVoice[0];
        if (!cur.on || cur.fade > 0 || !cur.liveMode)
            return;
        if (legato())
        {
            if (!wasTop)
                return;
            if (fHeldCount > 0)
                moveTo(cur, fHeld[fHeldCount - 1]);
            else
                releaseVoice(cur);
            return;
        }
        if (note == cur.note)
            releaseVoice(cur);
    }

    void moveTo(Voice& v, const int note)
    {
        v.note = note;
        if (v.live)
            v.v.setNote(midiToHz(note));
        else
            v.pendingHz = midiToHz(note);
    }

    void releaseVoice(Voice& v)
    {
        if (v.live)
            v.v.release();
        else
            v.released = true;
    }

    void removeHeld(const int note)
    {
        for (int i = 0; i < fHeldCount; ++i)
            if (fHeld[i] == note)
            {
                removeHeldAt(i);
                return;
            }
    }

    void removeHeldAt(const int i)
    {
        for (int j = i; j + 1 < fHeldCount; ++j)
            fHeld[j] = fHeld[j + 1];
        --fHeldCount;
    }

    void startKick(const int note, const uint8_t velocity)
    {
        // the kick playing fades out: moved to a free slot (or over the most faded one)
        if (fVoice[0].on)
        {
            int slot = 1;
            for (int i = 1; i < kVoices; ++i)
                if (!fVoice[i].on)
                {
                    slot = i;
                    break;
                }
                else if (fVoice[i].fade < fVoice[slot].fade)
                    slot = i;
            fVoice[slot] = fVoice[0];
            if (fVoice[slot].fade == 0)
                fVoice[slot].fade = fFadeLen;
        }
        Voice& v = fVoice[0];
        v.on = true;
        v.note = note;
        v.liveMode = liveMode();
        v.gain = static_cast<float>(velocity) / 127.0f;
        v.fade = 0;
        v.released = false;
        v.pendingHz = 0.0;
        v.pos = 0;
        const CachedKick* const c = fSlot[note];
        const unsigned gen = fGen.load(std::memory_order_relaxed);
        fPlayed.push(static_cast<uint8_t>(note));
        if (c != nullptr && c->gen == gen && c->rate == fRate)
        {
            v.kick = c;
            v.headEnd = v.liveMode ? c->k.tailStart : static_cast<long>(c->k.samples.size());
            v.live = false;
            return;
        }
        // not rendered yet: live from the start (the same samples)
        v.kick = nullptr;
        v.live = true;
        float q[kParamCount];
        std::memcpy(q, fP, sizeof(q));
        if (v.liveMode)
            q[kParamMode] = kModeLive;
        else
            q[kParamSustain] = 0.0f;
        v.v.start(q, midiToHz(note), fRate, fEnvs, punchSample(), fMuted.load(std::memory_order_relaxed));
        if (!v.liveMode)
            v.v.release();
        else
            v.v.setBend(bend());
    }

    // the buffer is played: the live tail takes over (Live mode) or the kick ends
    void handOver(Voice& v)
    {
        if (!v.liveMode)
        {
            v.on = false;
            v.kick = nullptr;
            return;
        }
        v.v.take(v.kick->k);
        v.kick = nullptr;
        v.live = true;
        if (v.released)
            v.v.release();
        if (v.pendingHz > 0.0)
            v.v.setNote(v.pendingHz);
        v.v.setBend(bend());
        v.v.setLiveParams(fP);
    }

    void render(float* const out, float* const right, const uint32_t frames)
    {
        std::fill(out, out + frames, 0.0f);
        if (right != nullptr)
            std::fill(right, right + frames, 0.0f);
        for (Voice& v : fVoice)
        {
            uint32_t done = 0;
            while (v.on && done < frames)
            {
                const int n = static_cast<int>(std::min<uint32_t>(frames - done, kChunk));
                float buf[kChunk], bufR[kChunk];
                int got = 0;
                while (got < n && v.on)
                {
                    if (!v.live)
                    {
                        const long left = v.headEnd - v.pos;
                        if (left <= 0)
                        {
                            handOver(v);
                            continue;
                        }
                        const int m = static_cast<int>(std::min<long>(n - got, left));
                        const RenderedKick& k = v.kick->k;
                        std::memcpy(buf + got, k.samples.data() + v.pos, m * sizeof(float));
                        std::memcpy(bufR + got, (k.stereo() ? k.right : k.samples).data() + v.pos, m * sizeof(float));
                        v.pos += m;
                        got += m;
                    }
                    else
                    {
                        v.v.process(buf + got, bufR + got, n - got);
                        got = n;
                        if (!v.v.active())
                            v.on = false;
                    }
                }
                std::fill(buf + got, buf + n, 0.0f);
                std::fill(bufR + got, bufR + n, 0.0f);
                float* const o = out + done;
                float* const r = right != nullptr ? right + done : nullptr;
                if (v.fade > 0)
                {
                    for (int i = 0; i < n; ++i)
                    {
                        const float f = v.fade > 0 ? static_cast<float>(v.fade) / fFadeLen : 0.0f;
                        o[i] += v.gain * f * buf[i];
                        if (r != nullptr)
                            r[i] += v.gain * f * bufR[i];
                        if (v.fade > 0)
                            --v.fade;
                    }
                    if (v.fade == 0)
                    {
                        v.on = false;
                        v.kick = nullptr;
                    }
                }
                else
                {
                    for (int i = 0; i < n; ++i)
                        o[i] += v.gain * buf[i];
                    for (int i = 0; r != nullptr && i < n; ++i)
                        r[i] += v.gain * bufR[i];
                }
                done += static_cast<uint32_t>(n);
            }
            if (!v.on)
                v.kick = nullptr;
        }
    }

    // audio side
    float fP[kParamCount];
    float fWheel = 0.0f;   // pitch wheel, semitones
    double fRate = 48000.0;
    int fFadeLen = 144;
    Voice fVoice[kVoices];
    int fHeld[kMaxHeld] = {};
    int fHeldCount = 0;
    CachedKick* fSlot[128] = {};
    static const int kDeferredMax = 16;
    CachedKick* fDeferred[kDeferredMax] = {};
    int fDeferredCount = 0;
    float fPeak = 0.0f;

    // shared
    std::atomic<float> fShared[kParamCount];
    KickEnvelopes fEnvs;   // audio side
    std::atomic<int> fEnvCount[kEnvCount], fLinkCurve[kTargetSlots];
    std::atomic<float> fLinkLow[kTargetSlots], fLinkHigh[kTargetSlots];
    std::atomic<float> fEnvShared[kEnvCount][3][UserEnvelope::kMaxPoints];   // u, g, t: for the worker
    std::atomic<const PunchSample*> fPunch { nullptr };
    std::atomic<unsigned> fMuted { 0 };
    std::atomic<double> fSharedRate { 48000.0 };
    std::atomic<unsigned> fGen { 1 };
    SpscRing<CachedKick*, 256> fFresh;    // worker -> audio
    SpscRing<CachedKick*, 512> fRetired;  // audio -> worker
    SpscRing<uint8_t, 256> fPlayed;       // audio -> worker: notes played

    // worker side
    std::vector<int> fLru;
    unsigned fDelivered[128];
    unsigned fWorkerGen = 0;
    std::chrono::steady_clock::time_point fChanged;
};

} // namespace thumpsten

#endif
