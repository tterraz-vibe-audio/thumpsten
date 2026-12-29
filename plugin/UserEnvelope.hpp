/*
 * Thumpsten - envelopes drawn by the user on the view of the kick: the volume of the output and free
 * curves, attached to settings of the stages (KickEnvelopes); EnvelopeRunner follows one in the engine.
 *
 * Copyright (C) 2026 Thumpsten authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Points (u, g): u in [0, 1], a fraction of the length of the kick (KickVoice::lengthSamples),
 * increasing, the first at 0 and the last at 1; g in [0, 1], a gain.  Between two points, the
 * curve g0 + (g1 - g0) s(v), v in [0, 1] along the segment, s(v) = expm1(a v) / expm1(a),
 * a = kSteep * tension * sign(g0 - g1): tension 0 is a straight line, > 0 bows the segment
 * upwards, < 0 downwards, whatever its direction.  Flat at 1 (the default): no effect, and the
 * engine skips it (kicks identical to the bit).
 * Text of an envelope: "u:g:t u:g:t ..." (t: tension of the segment that starts at the point;
 * that of the last point is 0), numbers in the classic locale, read back to the bit.  An invalid
 * text gives the flat envelope.
 * KickEnvelopes (plugin state, user presets, A / B): the volume of the output and that of the body (g: gain) and kCurveCount free
 * curves, each moving any number of targets (ThumpstenParams.hpp), each target from its own value at the bottom (g = 0)
 * to its own value at the top (g = 1; the top may be the lower one: inverted): the wet part of a stage (0 dry, 1 the
 * stage alone; around the whole stage, shape and filters), its drive or a setting of its equalizer, or one of
 * the body, punch, sweep, sub, modulation and output; its knob is then replaced.  An automation inside the kick: the same at every note, rendered in advance with it.  Text
 * "out=<envelope>|curve1=<target>:<bottom>:<top>,<target>:...@<envelope>|...", flat and unattached ones left out
 * (empty: nothing drawn).
 */
#ifndef THUMPSTEN_OUTPUT_ENVELOPE_HPP_INCLUDED
#define THUMPSTEN_OUTPUT_ENVELOPE_HPP_INCLUDED

#include "ThumpstenParams.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <locale>
#include <sstream>
#include <string>

namespace thumpsten {

struct UserEnvelope
{
    static const int kMaxPoints = 32;
    static constexpr double kSteep = 10.0;   // |a| at tension +-1: the middle of a segment at 0.7 %
    static constexpr float kMinGap = 1e-3f;  // between two points, fraction of the length

    int count = 2;
    float u[kMaxPoints] = { 0.0f, 1.0f };
    float g[kMaxPoints] = { 1.0f, 1.0f };
    float t[kMaxPoints] = {};   // tension of the segment [i, i + 1], -1..1

    bool flat() const
    {
        for (int i = 0; i < count; ++i)
            if (g[i] != 1.0f)
                return false;
        return true;
    }

    bool operator==(const UserEnvelope& o) const
    {
        if (count != o.count)
            return false;
        for (int i = 0; i < count; ++i)
            if (u[i] != o.u[i] || g[i] != o.g[i] || t[i] != o.t[i])
                return false;
        return true;
    }
    bool operator!=(const UserEnvelope& o) const { return !(*this == o); }

    // shape of a segment: 0 at v = 0, 1 at v = 1
    static double shape(const double v, const double a)
    {
        return std::fabs(a) < 1e-6 ? v : std::expm1(a * v) / std::expm1(a);
    }

    // signed steepness of segment i
    double steepness(const int i) const
    {
        const double d = static_cast<double>(g[i]) - g[i + 1];
        return d == 0.0 ? 0.0 : kSteep * t[i] * (d > 0.0 ? 1.0 : -1.0);
    }

    // gain at x (fraction of the length; clamped)
    double at(const double x) const
    {
        if (x <= u[0])
            return g[0];
        for (int i = 0; i + 1 < count; ++i)
            if (x <= u[i + 1])
            {
                const double v = (x - u[i]) / (static_cast<double>(u[i + 1]) - u[i]);
                return g[i] + (static_cast<double>(g[i + 1]) - g[i]) * shape(v, steepness(i));
            }
        return g[count - 1];
    }

    // brings any content back to a valid envelope: 2..kMaxPoints points, the ends at 0 and 1,
    // u increasing by at least kMinGap (points too close dropped), g and t in range
    void sanitize()
    {
        if (count < 2 || count > kMaxPoints)
        {
            *this = UserEnvelope();
            return;
        }
        for (int i = 0; i < count; ++i)
        {
            if (!std::isfinite(u[i])) u[i] = 0.0f;
            g[i] = std::isfinite(g[i]) ? std::min(1.0f, std::max(0.0f, g[i])) : 1.0f;
            t[i] = std::isfinite(t[i]) ? std::min(1.0f, std::max(-1.0f, t[i])) : 0.0f;
        }
        u[0] = 0.0f;
        u[count - 1] = 1.0f;
        int k = 1;
        for (int i = 1; i + 1 < count; ++i)
            if (u[i] >= u[k - 1] + kMinGap && u[i] <= 1.0f - kMinGap)
            {
                u[k] = u[i]; g[k] = g[i]; t[k] = t[i];
                ++k;
            }
        u[k] = 1.0f; g[k] = g[count - 1]; t[k] = 0.0f;
        count = k + 1;
    }

    // a point added at x (inside, not too close to another one): its index, or -1
    int insert(const float x, const float gain)
    {
        if (count >= kMaxPoints)
            return -1;
        int i = 1;
        while (i < count && u[i] < x)
            ++i;
        if (i >= count || x < u[i - 1] + kMinGap || x > u[i] - kMinGap)
            return -1;
        for (int j = count; j > i; --j)
        {
            u[j] = u[j - 1]; g[j] = g[j - 1]; t[j] = t[j - 1];
        }
        u[i] = x;
        g[i] = std::min(1.0f, std::max(0.0f, gain));
        t[i] = t[i - 1];   // the segment cut in two keeps its tension on both sides
        ++count;
        return i;
    }

    // removes an inner point
    void erase(const int i)
    {
        if (i <= 0 || i >= count - 1)
            return;
        for (int j = i; j + 1 < count; ++j)
        {
            u[j] = u[j + 1]; g[j] = g[j + 1]; t[j] = t[j + 1];
        }
        --count;
        t[count - 1] = 0.0f;
    }

    std::string toString() const
    {
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out.precision(9);   // floats read back to the bit
        for (int i = 0; i < count; ++i)
            out << (i ? " " : "") << u[i] << ':' << g[i] << ':' << (i + 1 < count ? t[i] : 0.0f);
        return out.str();
    }

    // from toString(); an empty or invalid text gives the flat envelope (false if invalid)
    bool fromString(const char* const text)
    {
        *this = UserEnvelope();
        if (text == nullptr || text[0] == '\0')
            return true;
        UserEnvelope e;
        e.count = 0;
        std::istringstream in(text);
        in.imbue(std::locale::classic());
        std::string item;
        while (in >> item)
        {
            if (e.count == kMaxPoints)
                return false;
            std::istringstream p(item);
            p.imbue(std::locale::classic());
            char c1 = 0, c2 = 0;
            float a, b, c;
            if (!(p >> a >> c1 >> b >> c2 >> c) || c1 != ':' || c2 != ':')
                return false;
            e.u[e.count] = a; e.g[e.count] = b; e.t[e.count] = c;
            ++e.count;
        }
        if (e.count < 2)
            return false;
        e.sanitize();
        *this = e;
        return true;
    }
};

// the volume of the output, then the free curves
enum { kCurveCount = 6 };
enum { kEnvOutput = 0, kEnvCurve1, kEnvCurveEnd = kEnvCurve1 + kCurveCount, kEnvBody = kEnvCurveEnd, kEnvCount };
// MOD moves settings as a free curve does, but nothing is drawn: it swings around the middle during the tail
// (KickVoice::oscillate)
enum { kEnvMod = kEnvCount };

// what moves a target: a free curve (1 to kCurveCount), MOD (kEnvMod), nothing (-1), its values at the bottom and at the top of it
struct CurveLink
{
    int curve = -1;
    float low = 0.0f, high = 1.0f;

    bool operator==(const CurveLink& o) const { return curve == o.curve && low == o.low && high == o.high; }
};

struct KickEnvelopes
{
    UserEnvelope e[kEnvCount];
    CurveLink link[kTargetSlots];   // thumpstenTargetSlot(): one curve at most per target, any number of targets per curve

    void attach(const int slot, const int curve, const float low, const float high)
    {
        link[slot].curve = curve;
        link[slot].low = low;
        link[slot].high = high;
    }
    void attach(const int slot, const int curve)   // over its whole range
    {
        attach(slot, curve, thumpstenTargetMin(thumpstenTarget(slot)), thumpstenTargetMax(thumpstenTarget(slot)));
    }

    // the curve that moves a target, -1: none
    int curveOf(const int target) const
    {
        const int slot = thumpstenTargetSlot(target);
        return slot < 0 ? -1 : link[slot].curve;
    }

    // lowest and highest value of a target during the kick: a segment stays between its two points; attached to
    // no curve: nothing changed
    void range(const int target, float& low, float& high) const
    {
        const int slot = thumpstenTargetSlot(target);
        if (slot < 0 || link[slot].curve < 0)
            return;
        const CurveLink& l = link[slot];
        if (l.curve == kEnvMod)
        {
            low = std::min(l.low, l.high);
            high = std::max(l.low, l.high);
            return;
        }
        const UserEnvelope& c = e[l.curve];
        for (int i = 0; i < c.count; ++i)
        {
            const float v = thumpstenCurveValue(target, c.g[i], l.low, l.high);
            low = i == 0 ? v : std::min(low, v);
            high = i == 0 ? v : std::max(high, v);
        }
    }

    // position of what moves a target at the start of the kick
    double startOf(const int k) const { return k == kEnvMod ? 0.5 : e[k].g[0]; }

    // MOD does not move itself
    static bool attachable(const int slot, const int k)
    {
        const int t = thumpstenTarget(slot);
        return k != kEnvMod || (t != kParamModRate && t != kParamModAmount);
    }

    bool linked(const int k) const
    {
        for (const CurveLink& l : link)
            if (l.curve == k)
                return true;
        return false;
    }

    // as by default: nothing drawn nor attached
    bool flat() const { return *this == KickEnvelopes(); }

    bool operator==(const KickEnvelopes& o) const
    {
        for (int k = 0; k < kEnvCount; ++k)
            if (e[k] != o.e[k])
                return false;
        for (int i = 0; i < kTargetSlots; ++i)
            if (!(link[i] == o.link[i]))
                return false;
        return true;
    }
    bool operator!=(const KickEnvelopes& o) const { return !(*this == o); }

    // valid envelopes and links
    void sanitize()
    {
        for (UserEnvelope& x : e)
            x.sanitize();
        for (int i = 0; i < kTargetSlots; ++i)
        {
            CurveLink& l = link[i];
            const float lo = thumpstenTargetMin(thumpstenTarget(i)), hi = thumpstenTargetMax(thumpstenTarget(i));
            if (((l.curve < kEnvCurve1 || l.curve >= kEnvCurveEnd) && l.curve != kEnvMod) || !attachable(i, l.curve))
                l = CurveLink();
            else
            {
                l.low = std::isfinite(l.low) ? std::min(hi, std::max(lo, l.low)) : lo;
                l.high = std::isfinite(l.high) ? std::min(hi, std::max(lo, l.high)) : hi;
            }
        }
    }

    std::string toString() const
    {
        std::ostringstream s;
        s.imbue(std::locale::classic());
        s.precision(9);   // floats read back to the bit
        bool first = true;
        if (!e[kEnvOutput].flat())
        {
            s << "out=" << e[kEnvOutput].toString();
            first = false;
        }
        if (!e[kEnvBody].flat())
        {
            s << (first ? "" : "|") << "body=" << e[kEnvBody].toString();
            first = false;
        }
        for (int k = kEnvCurve1; k < kEnvCurveEnd; ++k)
        {
            if (!linked(k) && e[k].flat())
                continue;
            s << (first ? "" : "|") << curveKey(k) << "=";
            writeLinks(s, k);
            s << "@" << e[k].toString();
            first = false;
        }
        if (linked(kEnvMod))
        {
            s << (first ? "" : "|") << "mod=";
            writeLinks(s, kEnvMod);
        }
        return s.str();
    }

    // from toString(); unknown keys and targets ignored; an invalid envelope: all flat (false).  A target without
    // its two values: its whole range.  Before the free curves, "stage1=<envelope>" was the dry/wet of stage 1:
    // read as the first curve left free, attached to it
    bool fromString(const char* const text)
    {
        *this = KickEnvelopes();
        if (text == nullptr)
            return true;
        KickEnvelopes r;
        UserEnvelope wet[kStageCount];
        const std::string all(text);
        size_t a = 0;
        while (a < all.size())
        {
            size_t b = all.find('|', a);
            if (b == std::string::npos)
                b = all.size();
            const std::string field = all.substr(a, b - a);
            a = b + 1;
            const size_t eq = field.find('=');
            if (eq == std::string::npos)
                return false;
            const std::string key = field.substr(0, eq), value = field.substr(eq + 1);
            if (key == "body" && !r.e[kEnvBody].fromString(value.c_str()))
                return false;
            if (key == "out" && !r.e[kEnvOutput].fromString(value.c_str()))
                return false;
            for (int s = 0; s < kStageCount; ++s)
                if (key == "stage" + std::to_string(s + 1) && !wet[s].fromString(value.c_str()))
                    return false;
            if (key == "mod")
                r.readLinks(value, kEnvMod);
            for (int k = kEnvCurve1; k < kEnvCurveEnd; ++k)
                if (key == curveKey(k))
                {
                    const size_t at = value.find('@');
                    if (at == std::string::npos || !r.e[k].fromString(value.c_str() + at + 1))
                        return false;
                    r.readLinks(value.substr(0, at), k);
                }
        }
        for (int s = 0; s < kStageCount; ++s)
            for (int k = kEnvCurve1; k < kEnvCurveEnd && !wet[s].flat(); ++k)
                if (!r.linked(k) && r.e[k].flat())
                {
                    r.e[k] = wet[s];
                    r.attach(thumpstenTargetSlot(kTargetWet + s), k);
                    break;
                }
        r.sanitize();
        *this = r;
        return true;
    }

private:
    static std::string curveKey(const int k) { return "curve" + std::to_string(k - kEnvCurve1 + 1); }

    void writeLinks(std::ostream& s, const int k) const
    {
        bool first = true;
        for (int i = 0; i < kTargetSlots; ++i)
            if (link[i].curve == k)
            {
                s << (first ? "" : ",") << thumpstenTargetSymbol(thumpstenTarget(i)) << ":" << link[i].low << ":" << link[i].high;
                first = false;
            }
    }

    // "<target>:<low>:<high>,<target>,..."; a target already attached keeps its first curve
    void readLinks(const std::string& text, const int curve)
    {
        std::istringstream list(text);
        std::string item;
        while (std::getline(list, item, ','))
        {
            const size_t colon = std::min(item.find(':'), item.size());
            for (int i = 0; i < kTargetSlots; ++i)
            {
                if (link[i].curve >= 0 || item.compare(0, colon, thumpstenTargetSymbol(thumpstenTarget(i))) != 0)
                    continue;
                attach(i, curve);
                std::istringstream in(item.substr(colon));
                in.imbue(std::locale::classic());
                char c1 = 0, c2 = 0;
                float low, high;
                if (in >> c1 >> low >> c2 >> high && c1 == ':' && c2 == ':')
                    attach(i, curve, low, high);
            }
        }
    }
};

// MOD until 1.3.0 (Mod target, Mod depth: bell 1 of a stage, so many octaves each way) as the same movement of a
// setting attached to MOD; the frequency keeps its middle, a depth past the range of the knob is reduced
static inline void convertOldModulation(float* const p, KickEnvelopes& e)
{
    if (!(p[kParamModDepth] > 1e-3f))
        return;
    static const int freq[kStageCount] = { kParamPeakFreq1, kParamPeakFreq2, kParamPeakFreq3 };
    const int target = freq[std::min(kStageCount - 1, std::max(0, static_cast<int>(std::lround(p[kParamModTarget]))))];
    const int slot = thumpstenTargetSlot(target);
    const float f = p[target];
    const float d = std::min(p[kParamModDepth], std::min(std::log2(f / thumpstenTargetMin(target)), std::log2(thumpstenTargetMax(target) / f)));
    if (e.link[slot].curve < 0)
        e.attach(slot, kEnvMod, f * std::exp2(-d), f * std::exp2(d));
    p[kParamModDepth] = p[kParamModTarget] = 0.0f;
}

// one envelope in the engine: its gain at x (fraction of the length), sample after sample of the
// envelope time te.  exp(a v) of a curved segment follows te by one product per sample (one
// exponential per segment): setup() and steps() with the slope of x in te (scale).
struct EnvelopeRunner
{
    UserEnvelope e;
    bool on = false;   // not flat
    int seg = 0;
    double invW[UserEnvelope::kMaxPoints] = {}, a[UserEnvelope::kMaxPoints] = {},
           k[UserEnvelope::kMaxPoints] = {}, r[UserEnvelope::kMaxPoints] = {};
    double ex = 1.0;   // exp(a v) of the current curved segment, at te = at
    long at = -2;

    // low, high: the values given at 0 and 1 (the segments keep the bow drawn, inverted or not)
    void setup(const UserEnvelope& env, const double scale, const float low = 0.0f, const float high = 1.0f)
    {
        e = env;
        seg = 0;
        for (int i = 0; i + 1 < e.count; ++i)
        {
            invW[i] = 1.0 / (static_cast<double>(e.u[i + 1]) - e.u[i]);
            a[i] = e.steepness(i);
            k[i] = std::fabs(a[i]) < 1e-6 ? 0.0 : 1.0 / std::expm1(a[i]);
        }
        if (low != 0.0f || high != 1.0f)
            for (int i = 0; i < e.count; ++i)
                e.g[i] = low + (high - low) * e.g[i];
        on = !e.flat();
        steps(scale);
    }

    // a constant, whatever the position
    void hold(const double v)
    {
        e.g[0] = e.g[1] = static_cast<float>(v);
        on = true;
    }

    void steps(const double scale)
    {
        for (int i = 0; i + 1 < e.count; ++i)
            r[i] = std::exp(a[i] * scale * invW[i]);
        at = -2;   // computed afresh at the next sample
    }

    double gain(const double x, const long te)
    {
        bool fresh = te != at && te != at + 1;
        while (seg + 2 < e.count && x > e.u[seg + 1])
        {
            ++seg;
            fresh = true;
        }
        const int i = seg;
        const double v = std::min(1.0, std::max(0.0, (x - e.u[i]) * invW[i]));
        double s = v;
        if (k[i] != 0.0)
        {
            if (fresh || v <= 0.0 || v >= 1.0)
                ex = std::exp(a[i] * v);
            else if (te != at)
                ex *= r[i];
            s = (ex - 1.0) * k[i];
        }
        at = te;
        return e.g[i] + (static_cast<double>(e.g[i + 1]) - e.g[i]) * s;
    }
};

} // namespace thumpsten

#endif
