/*
 * Thumpsten - envelopes drawn by the user on the view of the kick: the volume of the output and
 * the dry/wet of each distortion stage (KickEnvelopes); EnvelopeRunner follows one in the engine.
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
 * KickEnvelopes (plugin state, user presets, A / B): the volume of the output (g: gain) and the
 * wet part of stages 1, 2, 3 (g: 0 dry, 1 the stage alone; around the whole stage, shape and
 * filters); text "out=<envelope>|stage1=<envelope>|...", flat ones left out (empty: all flat).
 */
#ifndef THUMPSTEN_OUTPUT_ENVELOPE_HPP_INCLUDED
#define THUMPSTEN_OUTPUT_ENVELOPE_HPP_INCLUDED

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

enum { kEnvOutput = 0, kEnvStage1, kEnvStage2, kEnvStage3, kEnvCount };
static const char* const kEnvKeys[kEnvCount] = { "out", "stage1", "stage2", "stage3" };

struct KickEnvelopes
{
    UserEnvelope e[kEnvCount];

    bool flat() const
    {
        for (const UserEnvelope& x : e)
            if (!x.flat())
                return false;
        return true;
    }

    bool operator==(const KickEnvelopes& o) const
    {
        for (int k = 0; k < kEnvCount; ++k)
            if (e[k] != o.e[k])
                return false;
        return true;
    }
    bool operator!=(const KickEnvelopes& o) const { return !(*this == o); }

    std::string toString() const
    {
        std::string s;
        for (int k = 0; k < kEnvCount; ++k)
            if (!e[k].flat())
                s += (s.empty() ? "" : "|") + std::string(kEnvKeys[k]) + "=" + e[k].toString();
        return s;
    }

    // from toString(); unknown keys ignored; an invalid envelope: all flat (false)
    bool fromString(const char* const text)
    {
        *this = KickEnvelopes();
        if (text == nullptr)
            return true;
        KickEnvelopes r;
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
            for (int k = 0; k < kEnvCount; ++k)
                if (field.compare(0, eq, kEnvKeys[k]) == 0 && eq == std::strlen(kEnvKeys[k])
                    && !r.e[k].fromString(field.c_str() + eq + 1))
                    return false;
        }
        *this = r;
        return true;
    }
};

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

    void setup(const UserEnvelope& env, const double scale)
    {
        e = env;
        on = !e.flat();
        seg = 0;
        for (int i = 0; i + 1 < e.count; ++i)
        {
            invW[i] = 1.0 / (static_cast<double>(e.u[i + 1]) - e.u[i]);
            a[i] = e.steepness(i);
            k[i] = std::fabs(a[i]) < 1e-6 ? 0.0 : 1.0 / std::expm1(a[i]);
        }
        steps(scale);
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
