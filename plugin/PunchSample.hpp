/*
 * Thumpsten - the punch from a WAV file (Punch wave = Sample).
 *
 * Copyright (C) 2026 Thumpsten authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The interface reads a WAV file (PCM 8 to 32 bits, float 32 or 64 bits; one or two channels; more: averaged)
 * and keeps the start of it, what a punch needs, as a text: the state "punch" of the plugin,
 * saved with the project, and a line of the presets of the user (no path: nothing to lose):
 *   "PWAV1 <rate> <base64 of the 16-bit samples, little endian>[ <file name>]", or PWAV2: stereo,
 *   left and right interleaved (a file whose two channels are the same is mono).
 * encodeWav(): the silence before the onset (-50 dB below the peak) dropped, kMaxSeconds kept
 * (faded out over the last 10 ms if the file is longer), brought to 48 kHz or less, peak at full
 * scale.  At most kMaxSeconds x 48000 samples: a text below 40 kB (stereo: 80 kB).
 * decode(): the PunchSample played by the voice: a table at kOversampling times the rate (windowed
 * sinc), read by cubic interpolation at the internal rate of the engine, whatever it is.
 * The object does not change once made; the voices keep a plain pointer to it (they are copied
 * on the audio thread): whoever gives it to a voice keeps it alive.
 */
#ifndef THUMPSTEN_PUNCH_SAMPLE_HPP_INCLUDED
#define THUMPSTEN_PUNCH_SAMPLE_HPP_INCLUDED

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace thumpsten {

class PunchSample
{
public:
    static constexpr double kMaxSeconds = 0.3;

    std::string text;          // as given to decode()
    std::string name;          // file name, for the display only
    double rate = 0.0;         // of `wave`, Hz
    std::vector<float> wave;   // the samples kept, peak 1 (stereo: the left ones, peak of both 1)

    bool stereo() const { return fRight != nullptr; }
    // what a channel plays: -1 left, 1 right, 0 both in mono
    const PunchSample* channel(const int c) const
    {
        return !stereo() || c < 0 ? this : c > 0 ? fRight.get() : fMean.get();
    }

    double seconds() const { return wave.size() / rate; }
    double tableRate() const { return rate * kOversampling; }

    // value at position pos >= 0 of the table (time x tableRate()); 0 past its end
    double at(const double pos) const
    {
        const size_t i = static_cast<size_t>(pos);
        if (i + 3 >= fTable.size())
            return 0.0;
        const float* const y = fTable.data() + i;   // y[1]: sample i, y[0]: the one before
        const double f = pos - static_cast<double>(i);
        const double c1 = 0.5 * (y[2] - y[0]);
        const double c2 = y[0] - 2.5 * y[1] + 2.0 * y[2] - 0.5 * y[3];
        const double c3 = 0.5 * (y[3] - y[0]) + 1.5 * (y[1] - y[2]);
        return ((c3 * f + c2) * f + c1) * f + y[1];
    }

    // file -> text of the state; empty, with the reason in `error`, if it cannot be used
    static std::string encodeWav(const uint8_t* const data, const size_t size, const std::string& path,
                                 std::string& error)
    {
        std::vector<double> x[2];   // the second one empty: mono
        double fs = 0.0;
        error = parseWav(data, size, x[0], x[1], fs);
        if (!error.empty())
            return std::string();
        const int channels = x[1].empty() ? 1 : 2;
        double peak = peakOf(x);
        if (!(peak > 1e-6))
        {
            error = "silent file";
            return std::string();
        }
        size_t first = 0;
        while (std::max(std::fabs(x[0][first]), channels > 1 ? std::fabs(x[1][first]) : 0.0) < 3.1622776601683795e-3 * peak)
            ++first;

        const int down = std::max(1, static_cast<int>(std::ceil(fs / 48000.0 - 1e-9)));
        const double rate = fs / down;
        const size_t most = static_cast<size_t>(std::floor(kMaxSeconds * rate));
        for (int c = 0; c < channels; ++c)
        {
            std::vector<double>& y = x[c];
            y.erase(y.begin(), y.begin() + static_cast<long>(first));
            const bool cut = y.size() > most * down;
            if (down > 1)
                y = decimate(y, down, most);
            if (y.size() > most)
                y.resize(most);
            if (cut)
            {
                const size_t fade = std::min(y.size(), static_cast<size_t>(0.01 * rate));
                for (size_t i = 0; i < fade; ++i)
                    y[y.size() - 1 - i] *= 0.5 - 0.5 * std::cos(kPi * i / fade);
            }
        }
        peak = peakOf(x);
        if (!(peak > 0.0))
        {
            error = "silent file";
            return std::string();
        }

        std::vector<uint8_t> bytes;
        bytes.reserve(2 * channels * x[0].size());
        for (size_t i = 0; i < x[0].size(); ++i)
            for (int c = 0; c < channels; ++c)
            {
                const uint16_t s = static_cast<uint16_t>(static_cast<int16_t>(std::lround(32767.0 * x[c][i] / peak)));
                bytes.push_back(static_cast<uint8_t>(s & 0xFF));
                bytes.push_back(static_cast<uint8_t>(s >> 8));
            }
        std::string s = (channels > 1 ? "PWAV2 " : "PWAV1 ") + std::to_string(std::lround(rate)) + " " + toBase64(bytes);
        const std::string n = baseName(path);
        return n.empty() ? s : s + " " + n;
    }

    // text of the state -> sample; nullptr: empty or not valid (no sample)
    static std::shared_ptr<const PunchSample> decode(const char* const text)
    {
        if (text == nullptr || (std::strncmp(text, "PWAV1 ", 6) != 0 && std::strncmp(text, "PWAV2 ", 6) != 0))
            return nullptr;
        const size_t channels = text[4] == '2' ? 2 : 1;
        const char* c = text + 6;
        long rate = 0;
        for (; *c >= '0' && *c <= '9' && rate < 1000000; ++c)
            rate = 10 * rate + (*c - '0');
        if (*c != ' ' || rate < kMinRate || rate > 48000)
            return nullptr;
        ++c;
        std::vector<uint8_t> bytes;
        uint32_t acc = 0;
        int bits = 0;
        for (; *c != '\0' && *c != ' '; ++c)
        {
            if (*c == '=')
                continue;
            const int v = base64Value(*c);
            if (v < 0)
                return nullptr;
            acc = (acc << 6) | static_cast<uint32_t>(v);
            bits += 6;
            if (bits >= 8)
            {
                bits -= 8;
                bytes.push_back(static_cast<uint8_t>(acc >> bits));
            }
        }
        const size_t n = bytes.size() / (2 * channels);
        if (n == 0 || n > static_cast<size_t>(kMaxSeconds * 48000.0))
            return nullptr;
        const std::shared_ptr<PunchSample> s = std::make_shared<PunchSample>();
        s->text = text;
        s->name = *c == ' ' ? c + 1 : "";
        s->rate = static_cast<double>(rate);
        std::vector<float> x(n * channels);
        for (size_t i = 0; i < x.size(); ++i)
            x[i] = static_cast<float>(
                static_cast<int16_t>(static_cast<uint16_t>(bytes[2 * i] | (bytes[2 * i + 1] << 8))) / 32767.0);
        if (channels == 1)
            s->wave.swap(x);
        else
        {
            const std::shared_ptr<PunchSample> right = std::make_shared<PunchSample>(), mean = std::make_shared<PunchSample>();
            right->rate = mean->rate = s->rate;
            for (size_t i = 0; i < n; ++i)
            {
                s->wave.push_back(x[2 * i]);
                right->wave.push_back(x[2 * i + 1]);
                mean->wave.push_back(0.5f * (x[2 * i] + x[2 * i + 1]));
            }
            right->makeTable();
            mean->makeTable();
            s->fRight = right;
            s->fMean = mean;
        }
        s->makeTable();
        return s;
    }

private:
    static const int kOversampling = 4;
    static const int kHalf = 32;   // half width of the interpolation filter, samples
    static const long kMinRate = 4000;
    static constexpr double kPi = 3.14159265358979323846;

    std::shared_ptr<const PunchSample> fRight, fMean;   // stereo only
    std::vector<float> fTable;   // one 0, the samples at tableRate(), then zeros

    static double peakOf(const std::vector<double> (&x)[2])
    {
        double peak = 0.0;
        for (const std::vector<double>& c : x)
            for (const double v : c)
                peak = std::max(peak, std::fabs(v));
        return peak;
    }

    // Kaiser window (beta 9), |x| <= 1
    static double window(const double x)
    {
        return std::fabs(x) >= 1.0 ? 0.0 : bessel0(9.0 * std::sqrt(1.0 - x * x)) / bessel0(9.0);
    }

    static double bessel0(const double x)
    {
        double sum = 1.0, term = 1.0;
        for (int k = 1; k < 40; ++k)
        {
            term *= (0.5 * x / k) * (0.5 * x / k);
            sum += term;
        }
        return sum;
    }

    static double sinc(const double x)
    {
        return std::fabs(x) < 1e-12 ? 1.0 : std::sin(kPi * x) / (kPi * x);
    }

    void makeTable()
    {
        const long n = static_cast<long>(wave.size());
        fTable.assign(static_cast<size_t>(n) * kOversampling + 5, 0.0f);
        double h[kOversampling][2 * kHalf];
        for (int p = 0; p < kOversampling; ++p)
            for (int k = 0; k < 2 * kHalf; ++k)
            {
                // sample i - kHalf + 1 + k, for the position i + p / kOversampling
                const double d = k - kHalf + 1 - static_cast<double>(p) / kOversampling;
                h[p][k] = sinc(d) * window(d / kHalf);
            }
        for (long i = 0; i < n; ++i)
            for (int p = 0; p < kOversampling; ++p)
            {
                double sum = 0.0;
                for (int k = 0; k < 2 * kHalf; ++k)
                {
                    const long j = i - kHalf + 1 + k;
                    if (j >= 0 && j < n)
                        sum += h[p][k] * wave[static_cast<size_t>(j)];
                }
                fTable[static_cast<size_t>(1 + i * kOversampling + p)] = static_cast<float>(sum);
            }
    }

    // one sample in `down` after a low-pass, `most` at most
    static std::vector<double> decimate(const std::vector<double>& x, const int down, const size_t most)
    {
        const long half = static_cast<long>(kHalf) * down, n = static_cast<long>(x.size());
        std::vector<double> h(static_cast<size_t>(2 * half + 1));
        double sum = 0.0;
        for (long k = -half; k <= half; ++k)
        {
            const double v = sinc(0.92 * k / down) * window(static_cast<double>(k) / half);
            h[static_cast<size_t>(k + half)] = v;
            sum += v;
        }
        std::vector<double> y;
        for (long i = 0; i < n && y.size() < most; i += down)
        {
            double v = 0.0;
            for (long k = std::max(-half, -i); k <= std::min(half, n - 1 - i); ++k)
                v += h[static_cast<size_t>(k + half)] * x[static_cast<size_t>(i + k)];
            y.push_back(v / sum);
        }
        return y;
    }

    static uint32_t u32(const uint8_t* const p)
    {
        return p[0] | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16)
             | (static_cast<uint32_t>(p[3]) << 24);
    }

    static unsigned u16(const uint8_t* const p) { return p[0] | (p[1] << 8); }

    // the first 20 s: the left channel, or the mean of the channels if there are not two different ones
    // (right is then empty); returns the reason of a failure, or an empty text
    static std::string parseWav(const uint8_t* const d, const size_t size, std::vector<double>& x,
                                std::vector<double>& right, double& fs)
    {
        if (size < 12 || std::memcmp(d, "RIFF", 4) != 0 || std::memcmp(d + 8, "WAVE", 4) != 0)
            return "not a WAV file";
        unsigned format = 0, channels = 0, bits = 0, align = 0;
        uint32_t rate = 0;
        const uint8_t* data = nullptr;
        size_t bytes = 0;
        for (size_t at = 12; at + 8 <= size;)
        {
            const uint8_t* const body = d + at + 8;
            const size_t left = size - at - 8, length = std::min<size_t>(u32(d + at + 4), left);
            if (std::memcmp(d + at, "fmt ", 4) == 0 && length >= 16)
            {
                format = u16(body);
                channels = u16(body + 2);
                rate = u32(body + 4);
                align = u16(body + 12);
                bits = u16(body + 14);
                if (format == 0xFFFE && length >= 26)
                    format = u16(body + 24);   // extensible: the format is in its GUID
            }
            else if (std::memcmp(d + at, "data", 4) == 0)
            {
                data = body;
                bytes = length;   // a size never written (0xFFFFFFFF): to the end of the file
                break;
            }
            at += 8 + length + (length & 1);
        }
        if (data == nullptr || channels == 0)
            return "not a WAV file";
        const bool pcm = format == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32);
        const bool real = format == 3 && (bits == 32 || bits == 64);
        if ((!pcm && !real) || align != channels * bits / 8)
            return "unsupported WAV format";
        if (rate < static_cast<uint32_t>(kMinRate) || rate > 768000)
            return "unsupported sample rate";
        fs = rate;
        const size_t frames = std::min(bytes / align, static_cast<size_t>(20) * rate), width = bits / 8;
        x.resize(frames);
        for (size_t i = 0; i < frames; ++i)
        {
            double sum = 0.0;
            for (unsigned c = 0; c < channels; ++c)
                sum += sampleValue(data + i * align + c * width, real, bits);
            x[i] = sum / channels;
        }
        if (channels == 2)
        {
            std::vector<double> l(frames), r(frames);
            for (size_t i = 0; i < frames; ++i)
            {
                l[i] = sampleValue(data + i * align, real, bits);
                r[i] = sampleValue(data + i * align + width, real, bits);
            }
            if (l != r)
            {
                x.swap(l);
                right.swap(r);
            }
        }
        return std::string();
    }

    static double sampleValue(const uint8_t* const p, const bool real, const unsigned bits)
    {
        if (real && bits == 32)
        {
            const uint32_t u = u32(p);
            if ((u & 0x7F800000u) >= 0x4F800000u)
                return 0.0;   // not finite, or absurd (>= 2^32): tested on the bits (-ffast-math)
            float v;
            std::memcpy(&v, &u, 4);
            return v;
        }
        if (real)
        {
            const uint64_t u = u32(p) | (static_cast<uint64_t>(u32(p + 4)) << 32);
            if ((u & 0x7FF0000000000000ULL) >= 0x41F0000000000000ULL)
                return 0.0;
            double v;
            std::memcpy(&v, &u, 8);
            return v;
        }
        switch (bits)
        {
        case 8: return (p[0] - 128) / 128.0;
        case 16: return static_cast<int16_t>(u16(p)) / 32768.0;
        case 24: return static_cast<int32_t>((static_cast<uint32_t>(p[0]) << 8) | (static_cast<uint32_t>(p[1]) << 16)
                                             | (static_cast<uint32_t>(p[2]) << 24)) / 2147483648.0;
        default: return static_cast<int32_t>(u32(p)) / 2147483648.0;
        }
    }

    // file name without its folder, control characters nor bytes 0xFE and 0xFF (never in UTF-8; DPF
    // ends the strings of a project with them), 60 bytes at most (UTF-8 kept whole)
    static std::string baseName(const std::string& path)
    {
        const size_t slash = path.find_last_of("/\\");
        std::string n;
        for (size_t i = slash == std::string::npos ? 0 : slash + 1; i < path.size(); ++i)
            if (static_cast<unsigned char>(path[i]) >= 32 && path[i] != 127 && static_cast<unsigned char>(path[i]) < 0xFE)
                n += path[i];
        if (n.size() > 60)
        {
            size_t cut = 60;
            while (cut > 0 && (static_cast<unsigned char>(n[cut]) & 0xC0) == 0x80)
                --cut;
            n.resize(cut);
        }
        return n;
    }

    static std::string toBase64(const std::vector<uint8_t>& d)
    {
        static const char k[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string s;
        for (size_t i = 0; i < d.size(); i += 3)
        {
            const uint32_t v = (static_cast<uint32_t>(d[i]) << 16)
                             | (i + 1 < d.size() ? static_cast<uint32_t>(d[i + 1]) << 8 : 0u)
                             | (i + 2 < d.size() ? d[i + 2] : 0u);
            s += k[(v >> 18) & 63];
            s += k[(v >> 12) & 63];
            s += i + 1 < d.size() ? k[(v >> 6) & 63] : '=';
            s += i + 2 < d.size() ? k[v & 63] : '=';
        }
        return s;
    }

    static int base64Value(const char c)
    {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        return c == '+' ? 62 : c == '/' ? 63 : -1;
    }
};

typedef std::shared_ptr<const PunchSample> PunchSamplePtr;

} // namespace thumpsten

#endif
