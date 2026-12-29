// Kick Control — DSP building blocks. Pure C++ (no JUCE).
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

namespace kc
{

constexpr float pi = 3.14159265358979f;
constexpr double piD = 3.14159265358979323846;

inline float dbToGain (float db) { return db <= -59.9f ? 0.0f : std::pow (10.0f, db / 20.0f); }
inline float gainToDb (float g)  { return g <= 1.0e-6f ? -120.0f : 20.0f * std::log10 (g); }
inline float midiToHz (float note) { return 440.0f * std::pow (2.0f, (note - 69.0f) / 12.0f); }

// ------------------------------------------------------------------ RBJ biquad
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

    void reset() { z1 = z2 = 0.0f; }
    float process (float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void set (double nb0, double nb1, double nb2, double na0, double na1, double na2)
    {
        b0 = (float) (nb0 / na0); b1 = (float) (nb1 / na0); b2 = (float) (nb2 / na0);
        a1 = (float) (na1 / na0); a2 = (float) (na2 / na0);
    }
    void lowPass (double fs, double f, double q)
    {
        const double w = 2.0 * piD * std::min (f, fs * 0.45) / fs, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void highPass (double fs, double f, double q)
    {
        const double w = 2.0 * piD * std::min (f, fs * 0.45) / fs, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
};

// ------------------------------------------------------------------ state-variable filter (TPT), LP / BP / HP
struct Svf
{
    float ic1 = 0, ic2 = 0;
    void reset() { ic1 = ic2 = 0.0f; }

    // mode 0 = low-pass, 1 = band-pass, 2 = high-pass; reso 0..1
    float process (float x, float fs, float hz, float reso, int mode)
    {
        const float g = std::tan (pi * std::min (hz, fs * 0.45f) / fs);
        const float k = 2.0f - 1.9f * std::clamp (reso, 0.0f, 1.0f);   // 1/Q: 2 (soft) .. 0.1 (ringing)
        const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        if (mode == 1) return v1 * k;              // band-pass, unity at the peak
        if (mode == 2) return x - k * v1 - v2;     // high-pass
        return v2;                                 // low-pass
    }
};

// ------------------------------------------------------------------ 2x half-band resampler stage (33 taps); two make 4x
class HalfBand2x
{
public:
    static constexpr int taps = 33;

    HalfBand2x()
    {
        const int mid = taps / 2;
        double sum = 0.0;
        for (int i = 0; i < taps; ++i)
        {
            const int n = i - mid;
            const double sinc = n == 0 ? 0.5 : std::sin (piD * n * 0.5) / (piD * n);
            const double x = 2.0 * piD * i / (taps - 1);
            const double win = 0.35875 - 0.48829 * std::cos (x) + 0.14128 * std::cos (2 * x) - 0.01168 * std::cos (3 * x);
            h[(size_t) i] = sinc * win;
            sum += h[(size_t) i];
        }
        for (auto& v : h) v /= sum;
        reset();
    }

    void reset() { upBuf.fill (0.0); downBuf.fill (0.0); upPos = downPos = 0; }

    void up (float x, float& o0, float& o1)
    {
        o0 = (float) (2.0 * filter (upBuf, upPos, x));
        o1 = (float) (2.0 * filter (upBuf, upPos, 0.0f));
    }
    float down (float i0, float i1)
    {
        filter (downBuf, downPos, i0);
        return (float) filter (downBuf, downPos, i1);
    }

private:
    double filter (std::array<double, taps>& buf, int& pos, float x)
    {
        buf[(size_t) pos] = x;
        double acc = 0.0;
        int k = pos;
        for (int i = 0; i < taps; ++i)
        {
            acc += h[(size_t) i] * buf[(size_t) k];
            k = k == 0 ? taps - 1 : k - 1;
        }
        pos = (pos + 1) % taps;
        return acc;
    }

    std::array<double, taps> h {};
    std::array<double, taps> upBuf {}, downBuf {};
    int upPos = 0, downPos = 0;
};

// 4x up -> f() on each high-rate sample -> 4x down. Constant latency (24 samples at the base rate).
class Oversampler4x
{
public:
    static constexpr int latency = (HalfBand2x::taps - 1) / 2 / 2 * 2 + (HalfBand2x::taps - 1) / 2 / 4 * 2;
    void reset() { u1.reset(); u2.reset(); }

    template <typename F>
    float process (float x, F&& f)
    {
        float a0, a1, h[4];
        u1.up (x, a0, a1);
        u2.up (a0, h[0], h[1]);
        u2.up (a1, h[2], h[3]);
        for (auto& s : h) s = f (s);
        const float b0 = u2.down (h[0], h[1]);
        const float b1 = u2.down (h[2], h[3]);
        return u1.down (b0, b1);
    }

private:
    HalfBand2x u1, u2;
};

// ------------------------------------------------------------------ SPACE: 8-line feedback delay network
// Wet only. CHOKE empties it (no input, no feedback), so the tail can't bleed into the next kick.
class SpaceVerb
{
public:
    void prepare (double sampleRate)
    {
        fs = (float) sampleRate;
        static const float ms[lines] = { 31.3f, 37.9f, 41.3f, 47.9f, 53.1f, 61.7f, 67.3f, 73.9f };
        for (int i = 0; i < lines; ++i)
        {
            len[(size_t) i] = std::max (8, (int) (ms[i] * 0.001f * fs));
            buf[(size_t) i].assign ((size_t) len[(size_t) i], 0.0f);
        }
        pre.assign ((size_t) (0.06f * fs) + 2, 0.0f);
        reset();
    }

    void reset()
    {
        for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f);
        std::fill (pre.begin(), pre.end(), 0.0f);
        pos.fill (0); lp.fill (0.0f); prePos = 0; lastSize = lastDamp = -1.0f;
    }

    // size 0..1 = decay 0.3 .. 6 s, predelay ms, damp 0..1 = dark (900 Hz) .. bright (8 kHz)
    float process (float x, float size, float predelayMs, float damp, bool choke)
    {
        if (std::abs (size - lastSize) > 1.0e-4f)
        {
            lastSize = size;
            const float t60 = 0.3f * std::pow (20.0f, size);
            for (int i = 0; i < lines; ++i)
                g[(size_t) i] = std::pow (10.0f, -3.0f * (float) len[(size_t) i] / (t60 * fs));
        }
        if (std::abs (damp - lastDamp) > 1.0e-4f)
        {
            lastDamp = damp;
            dampA = 1.0f - std::exp (-2.0f * pi * 900.0f * std::pow (9.0f, damp) / fs);
        }
        pre[(size_t) prePos] = choke ? 0.0f : x;
        const int d = std::clamp ((int) (predelayMs * 0.001f * fs), 0, (int) pre.size() - 1);
        const float in = pre[(size_t) ((prePos - d + (int) pre.size()) % (int) pre.size())];
        prePos = (prePos + 1) % (int) pre.size();

        std::array<float, lines> o {};
        float sum = 0.0f;
        for (int i = 0; i < lines; ++i)
        {
            const auto k = (size_t) i;
            lp[k] += (buf[k][(size_t) pos[k]] - lp[k]) * dampA;
            o[k] = lp[k];
            sum += o[k];
        }
        const float h = sum * (2.0f / (float) lines);
        const float fb = choke ? 0.0f : 1.0f;
        for (int i = 0; i < lines; ++i)
        {
            const auto k = (size_t) i;
            buf[k][(size_t) pos[k]] = in * 0.6f + fb * g[k] * (o[k] - h);
            pos[k] = (pos[k] + 1) % len[k];
        }
        if (choke) for (auto& v : lp) v *= 0.9f;
        return sum * 0.35f;
    }

private:
    static constexpr int lines = 8;
    float fs = 44100.0f, dampA = 0.3f, lastSize = -1.0f, lastDamp = -1.0f;
    std::array<std::vector<float>, lines> buf;
    std::array<int, lines> len {}, pos {};
    std::array<float, lines> g {}, lp {};
    std::vector<float> pre;
    int prePos = 0;
};

// ------------------------------------------------------------------ ECHO: tempo-synced delay with a dark feedback loop
// Output = input + echoes. CHOKE empties it.
class Echo
{
public:
    // beats per division: 1/4, 1/8, 1/8 dotted, 1/16, 1/16 triplet, 1/32
    static float divisionBeats (int div)
    {
        static const float d[] = { 1.0f, 0.5f, 0.75f, 0.25f, 1.0f / 6.0f, 0.125f };
        return d[std::clamp (div, 0, 5)];
    }

    void prepare (double sampleRate)
    {
        fs = (float) sampleRate;
        buf.assign ((size_t) (fs * 2.1f) + 4, 0.0f);
        reset();
    }
    void reset() { std::fill (buf.begin(), buf.end(), 0.0f); pos = 0; lp = 0.0f; }

    float process (float x, float beatSamples, int div, float feedback, float dark, bool choke)
    {
        const int n = (int) buf.size();
        const float d = std::clamp (beatSamples * divisionBeats (div), 8.0f, (float) n - 4.0f);
        float rp = (float) pos - d;
        while (rp < 0.0f) rp += (float) n;
        const int i0 = (int) rp;
        const float fr = rp - (float) i0;
        const float wet = buf[(size_t) i0] + (buf[(size_t) ((i0 + 1) % n)] - buf[(size_t) i0]) * fr;
        const float a = 1.0f - std::exp (-2.0f * pi * 250.0f * std::pow (20.0f, 1.0f - dark) / fs);   // dark 0..1 = 5 kHz .. 250 Hz
        lp += (wet - lp) * a;
        buf[(size_t) pos] = choke ? 0.0f : std::tanh (x + lp * std::clamp (feedback, 0.0f, 0.92f));
        pos = (pos + 1) % n;
        return x + lp * 0.8f;
    }

private:
    float fs = 44100.0f, lp = 0.0f;
    std::vector<float> buf;
    int pos = 0;
};

// ------------------------------------------------------------------ DRIVE shapes (run at 4x)
// 0 soft, 1 hard, 2 tube, 3 fold, 4 crush, 5 fuzz. Rough make-up gain keeps the loudness steady.
struct DriveShaper
{
    float crushHold = 0.0f;
    int crushCount = 0;
    float dcX = 0, dcY = 0;

    void reset() { crushHold = 0; crushCount = 0; dcX = dcY = 0; }

    float process (float x, int type, float d)
    {
        float y;
        switch (type)
        {
            case 1:  { const float g = dbToGain (d * 30.0f); y = std::clamp (x * g, -1.0f, 1.0f) / (1.0f + 1.2f * d); break; }
            case 2:  { const float g = dbToGain (d * 28.0f), b = 0.25f * d; y = (std::tanh (x * g + b) - std::tanh (b)) / (1.0f + 1.2f * d); break; }
            case 3:  { const float g = 1.0f + d * 7.0f; y = std::sin (x * g * pi * 0.5f) / (1.0f + 0.6f * d); break; }
            case 4:
            {
                const int holdN = 1 + (int) (d * d * 40.0f);
                if (crushCount == 0) crushHold = x;
                crushCount = (crushCount + 1) % holdN;
                const float steps = std::pow (2.0f, 12.0f - d * 9.0f);
                y = std::round (crushHold * steps) / steps;
                break;
            }
            case 5:
            {
                const float g = dbToGain (d * 36.0f);
                const float u = x * g;
                y = (u > 0.0f ? std::min (1.0f, u) : std::tanh (u * 0.6f)) / (1.0f + 1.4f * d);
                break;
            }
            default: { const float g = dbToGain (d * 30.0f); y = std::tanh (x * g) / (1.0f + 1.1f * d); break; }
        }
        const float dc = y - dcX + 0.9995f * dcY;   // removes offset from the asymmetric shapes
        dcX = y; dcY = dc;
        return dc;
    }
};

// ------------------------------------------------------------------ a plain reference kick (for previews before any audio came in)
inline std::vector<float> makeReferenceKick (double sampleRate, int length)
{
    std::vector<float> k ((size_t) std::max (0, length), 0.0f);
    const float fs = (float) sampleRate;
    double phase = 0.0;
    for (size_t i = 0; i < k.size(); ++i)
    {
        const float ms = (float) i * 1000.0f / fs;
        const float hz = 49.0f * std::pow (2.0f, 26.0f * std::exp (-ms / 24.0f) / 12.0f);
        phase += hz / fs;
        float amp = ms < 25.0f ? 1.0f : std::exp (-6.9f * std::pow ((ms - 25.0f) / 380.0f, 1.5f));
        amp *= std::min (1.0f, ms / 0.3f);
        const float click = ms < 6.0f ? std::sin ((float) (2.0 * piD * phase * 9.0)) * std::exp (-ms / 1.2f) * 0.3f : 0.0f;
        k[i] = 0.8f * ((float) std::sin (2.0 * piD * phase) * amp + click);
    }
    return k;
}

} // namespace kc
