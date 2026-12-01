// Kick Control — the sound engine. Pure C++ (no JUCE), so it can be tested offline
// (tools/render_test.cpp) and used by the on-screen scopes.
//
// Signal path (mono):
//
//   BODY   sine with a pitch drop (start pitch -> TUNE) and a hold + decay level envelope
//   CLICK  short transient on top: NOISE (filtered burst) or SNAP (very fast pitch zap)
//   SAMPLE optional layer: your own kick file, played under the same level envelope
//      |
//   PUNCH  transient shaper: louder attack, same body
//      |
//      +---------------------------------------------+
//      |  KICK                                       |  RUMBLE (built from the kick)
//      |                                             |  OFFSET  delays the rumble (phase / clash control)
//      |                                             |  SIZE    big dark reverb: one hit -> a long tail
//      |  4x oversampled from here (clean distortion, no fizz):
//      |  DRIVE  SOFT/HARD/TUBE/FOLD/CRUSH, TONE, MIX  |  DRIVE   turns the wash into a growl
//      |  EQ     LOW CUT, LOW, MID, HIGH               |  FILTER  24 dB low-pass: only the low roll stays
//      |                                             |  DUCK    dips at every hit, SWELLs back in between
//      |                                             |  LENGTH  NOTE (follows the note) / AUTO (cut at the
//      |                                             |          next beat) / FREE (reverb decides)
//      +------------------ OUTPUT MODE --------------+
//                 KICK + RUMBLE / KICK ONLY / RUMBLE ONLY
//   COMP   one-knob compressor (slow-ish attack so the click stays)
//   CLIP   soft clipper for loudness and edge
//   VOLUME, then a safety limiter just under 0 dB
//
// Each MIDI note-on fires the kick. The MIDI note transposes it relative to C5 (FL Studio's
// default channel-rack note). Note-offs only matter for the rumble in NOTE length mode.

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

inline float dbToGain (float db) { return std::pow (10.0f, db / 20.0f); }
inline float midiToHz (float note) { return 440.0f * std::pow (2.0f, (note - 69.0f) / 12.0f); }

// ------------------------------------------------------------------ parameters (in knob units)
struct KickParams
{
    // body
    float tune       = 31.0f;  // MIDI note of the body's final pitch (31 = G, 49 Hz)
    float pitchAmt   = 30.0f;  // semitones the pitch starts above TUNE
    float pitchTime  = 22.0f;  // ms, how fast the pitch falls
    float hold       = 30.0f;  // ms at full level before the decay starts
    float decay      = 380.0f; // ms until the body has faded to -60 dB
    float punch      = 0.2f;   // 0..1 transient boost
    float synthLevel = 1.0f;   // 0..1

    // click
    int   clickType  = 0;      // 0 = noise, 1 = snap
    float clickLevel = 0.3f;   // 0..1
    float clickTone  = 0.5f;   // 0..1  dark .. bright
    float clickLen   = 8.0f;   // ms

    // sample layer
    float sampleLevel = 1.0f;  // 0..1
    float samplePitch = 0.0f;  // semitones
    float sampleStart = 0.0f;  // ms skipped at the start of the file

    // drive
    bool  driveOn    = false;
    int   driveType  = 0;      // 0 soft, 1 hard, 2 tube, 3 fold, 4 crush
    float drive      = 0.3f;   // 0..1
    float driveTone  = 0.8f;   // 0..1  dark (800 Hz) .. open (20 kHz)
    float driveMix   = 1.0f;   // 0..1

    // eq + glue
    float lowCut  = 20.0f;     // Hz (20 = off)
    float eqLow   = 0.0f;      // dB
    float eqMid   = 0.0f;      // dB
    float eqHigh  = 0.0f;      // dB
    float comp    = 0.0f;      // 0..1
    float clip    = 0.0f;      // 0..1
    float volume  = 0.574f;    // 0..1

    // rumble
    bool  rmbOn     = false;
    float rmbSize   = 0.55f;   // 0..1  reverb decay 0.4 .. 6 s
    float rmbDrive  = 0.45f;   // 0..1
    float rmbFilter = 180.0f;  // Hz, low-pass
    float rmbLevel  = 0.7f;    // 0..1
    float rmbDuck   = 0.8f;    // 0..1  how far it dips at each hit
    float rmbSwell  = 0.35f;   // 0..1  how long it takes to come back (10% .. 100% of a beat)
    float rmbOffset = 8.0f;    // ms the rumble starts after the kick

    // settings (not stored in presets)
    int   rmbLength = 1;       // 0 = note, 1 = auto (until the next beat), 2 = free
    int   outMode   = 0;       // 0 = kick + rumble, 1 = kick only, 2 = rumble only
};

// a loaded sample (mono), shared between the audio thread and the editor
struct SampleData
{
    std::vector<float> data;
    double sampleRate = 44100.0;
};
using SamplePtr = std::shared_ptr<const SampleData>;

// ------------------------------------------------------------------ small DSP blocks
// RBJ biquad (transposed direct form II)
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

    void highPass (double fs, double f, double q)
    {
        const double w = 2.0 * piD * f / fs, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }

    void lowPass (double fs, double f, double q)
    {
        const double w = 2.0 * piD * f / fs, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }

    void bandPass (double fs, double f, double q)
    {
        const double w = 2.0 * piD * f / fs, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        set (al, 0, -al, 1 + al, -2 * c, 1 - al);
    }

    void peak (double fs, double f, double q, double db)
    {
        const double A = std::pow (10.0, db / 40.0), w = 2.0 * piD * f / fs, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }

    void shelf (double fs, double f, double db, bool high)
    {
        const double A = std::pow (10.0, db / 40.0), w = 2.0 * piD * f / fs, c = std::cos (w), s = std::sin (w);
        const double al = s / 2.0 * std::sqrt (2.0); // slope 1
        const double sq = 2.0 * std::sqrt (A) * al;
        if (high)
            set (A * ((A + 1) + (A - 1) * c + sq), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sq),
                 (A + 1) - (A - 1) * c + sq, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sq);
        else
            set (A * ((A + 1) - (A - 1) * c + sq), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sq),
                 (A + 1) + (A - 1) * c + sq, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sq);
    }
};

// 2x half-band FIR resampler stage (linear phase, 33 taps). Two of them make 4x.
class HalfBand2x
{
public:
    static constexpr int taps = 33;

    HalfBand2x()
    {
        // windowed sinc, cutoff at a quarter of the high rate, Kaiser-like Blackman-Harris window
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

    // one input sample -> two output samples at twice the rate
    void up (float x, float& o0, float& o1)
    {
        o0 = (float) (2.0 * filter (upBuf, upPos, x));
        o1 = (float) (2.0 * filter (upBuf, upPos, 0.0f));
    }

    // two input samples at the high rate -> one output sample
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

// ------------------------------------------------------------------ one kick hit
class KickVoice
{
public:
    void prepare (double sampleRate) { fs = (float) sampleRate; }

    bool isActive() const { return active; }
    int  samplesSinceStart() const { return (int) n; }

    void start (int midiNote, const KickParams& p, SamplePtr smp)
    {
        active = true;
        n = 0;
        phase = 0.0;
        transpose = (float) (midiNote - 60);
        sample = std::move (smp);
        samplePos = sample != nullptr ? (double) p.sampleStart * 0.001 * sample->sampleRate : 0.0;
        clickPhase = 0.0;
        noiseFilter.reset();
        fade = 1.0f; fadeStep = 0.0f;
    }

    // short fade-out when a new hit cuts this one (avoids a click)
    void beginFadeOut (float ms) { fadeStep = 1.0f / std::max (1.0f, ms * 0.001f * fs); }

    float process (const KickParams& p)
    {
        if (! active) return 0.0f;
        const float t = (float) n / fs;           // seconds
        const float tms = t * 1000.0f;

        // ---- level envelope: hold, then exponential decay to -60 dB at DECAY
        float amp = 1.0f;
        if (tms > p.hold)
        {
            // reaches -60 dB at DECAY; the 1.5 power keeps the body full a bit longer before it drops
            const float u = (tms - p.hold) / std::max (5.0f, p.decay);
            amp = std::exp (-6.9078f * std::pow (u, 1.5f));
        }
        // 0.3 ms fade-in so a sample layer with a hard start never clicks
        amp *= std::min (1.0f, tms / 0.3f);

        // ---- body: sine with pitch drop
        const float endHz = midiToHz (p.tune + transpose);
        const float penv = std::exp (-tms / std::max (0.5f, p.pitchTime));
        const float hz = endHz * std::pow (2.0f, p.pitchAmt * penv / 12.0f);
        phase += hz / fs;
        if (phase >= 1.0) phase -= 1.0;
        float out = (float) std::sin (2.0 * piD * phase) * amp * p.synthLevel;

        // ---- click
        if (p.clickLevel > 0.0f && tms < p.clickLen * 3.0f)
        {
            const float len = std::max (0.5f, p.clickLen);
            float c = 0.0f;
            if (p.clickType == 0)
            {
                // noise burst through a band-pass, 1.2 .. 12 kHz
                if (n == 0) noiseFilter.bandPass (fs, std::min (0.45f * fs, 1200.0f * std::pow (10.0f, p.clickTone)), 0.9);
                const float env = std::exp (-4.6f * tms / len);
                c = noiseFilter.process (noise()) * env * 2.2f;
            }
            else
            {
                // snap: a sine zap from 1.5 .. 6 kHz falling to 150 Hz in about a millisecond
                const float top = 1500.0f * std::pow (4.0f, p.clickTone);
                const float f = 150.0f + top * std::exp (-tms / 0.6f);
                clickPhase += f / fs;
                if (clickPhase >= 1.0) clickPhase -= 1.0;
                const float env = std::exp (-4.6f * tms / len);
                c = (float) std::sin (2.0 * piD * clickPhase) * env;
            }
            out += c * p.clickLevel;
        }

        // ---- sample layer
        if (sample != nullptr && p.sampleLevel > 0.0f)
        {
            const auto& d = sample->data;
            const auto i = (size_t) samplePos;
            if (i + 1 < d.size())
            {
                const float fr = (float) (samplePos - (double) i);
                out += (d[i] + (d[i + 1] - d[i]) * fr) * amp * p.sampleLevel;
            }
            samplePos += sample->sampleRate / fs * std::pow (2.0, (p.samplePitch + transpose) / 12.0);
        }

        // ---- done?
        const bool sampleDone = sample == nullptr || (size_t) samplePos + 1 >= sample->data.size() || p.sampleLevel <= 0.0f;
        if (amp < 1.0e-4f && tms > p.clickLen * 3.0f && tms > p.hold) active = false;
        if (sampleDone && amp < 1.0e-4f && tms > p.hold + 1.0f) active = false;

        if (fadeStep > 0.0f)
        {
            fade -= fadeStep;
            if (fade <= 0.0f) { active = false; fade = 0.0f; }
        }
        ++n;
        return out * fade;
    }

private:
    float noise()
    {
        rng = rng * 1664525u + 1013904223u;
        return (float) (int32_t) rng * (1.0f / 2147483648.0f);
    }

    float fs = 44100.0f;
    bool active = false;
    int64_t n = 0;
    double phase = 0.0, clickPhase = 0.0, samplePos = 0.0;
    float transpose = 0.0f;
    float fade = 1.0f, fadeStep = 0.0f;
    uint32_t rng = 0x12345678u;
    Biquad noiseFilter;
    SamplePtr sample;
};

// ------------------------------------------------------------------ transient shaper
class Punch
{
public:
    void prepare (double sr)
    {
        const float fs = (float) sr;
        fastA = std::exp (-1.0f / (0.0005f * fs)); fastR = std::exp (-1.0f / (0.030f * fs));
        slowA = std::exp (-1.0f / (0.015f * fs));  slowR = std::exp (-1.0f / (0.030f * fs));
        reset();
    }
    void reset() { fast = slow = 0.0f; }

    float process (float x, float amount)
    {
        const float a = std::abs (x);
        fast = a > fast ? fastA * fast + (1 - fastA) * a : fastR * fast + (1 - fastR) * a;
        slow = a > slow ? slowA * slow + (1 - slowA) * a : slowR * slow + (1 - slowR) * a;
        if (amount <= 0.0f) return x;
        const float ratio = (fast + 1.0e-5f) / (slow + 1.0e-5f);   // > 1 at the very start of the hit
        const float gain = std::clamp (std::pow (ratio, amount), 1.0f, 1.0f + 2.0f * amount); // up to +9.5 dB
        return x * gain;
    }

private:
    float fastA = 0, fastR = 0, slowA = 0, slowR = 0, fast = 0, slow = 0;
};

// ------------------------------------------------------------------ rumble reverb
// 8-line feedback delay network (Householder mix), dark damping, with a pre-delay (OFFSET).
class RumbleVerb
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
        damp = 1.0f - std::exp (-2.0f * pi * 2500.0f / fs);
        reset();
    }

    void reset()
    {
        for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f);
        std::fill (pre.begin(), pre.end(), 0.0f);
        pos.fill (0); lp.fill (0.0f); prePos = 0; lastSize = -1.0f;
    }

    float process (float x, float size, float offsetMs)
    {
        if (std::abs (size - lastSize) > 1.0e-4f)
        {
            lastSize = size;
            const float t60 = 0.4f * std::pow (15.0f, size);
            for (int i = 0; i < lines; ++i)
                g[(size_t) i] = std::pow (10.0f, -3.0f * (float) len[(size_t) i] / (t60 * fs));
        }
        // pre-delay
        pre[(size_t) prePos] = x;
        const int d = std::clamp ((int) (offsetMs * 0.001f * fs), 0, (int) pre.size() - 1);
        const float in = pre[(size_t) ((prePos - d + (int) pre.size()) % (int) pre.size())];
        prePos = (prePos + 1) % (int) pre.size();

        std::array<float, lines> o {};
        float sum = 0.0f;
        for (int i = 0; i < lines; ++i)
        {
            const auto k = (size_t) i;
            lp[k] += (buf[k][(size_t) pos[k]] - lp[k]) * damp;
            o[k] = lp[k];
            sum += o[k];
        }
        const float h = sum * (2.0f / (float) lines);
        for (int i = 0; i < lines; ++i)
        {
            const auto k = (size_t) i;
            buf[k][(size_t) pos[k]] = in * 0.6f + g[k] * (o[k] - h);
            pos[k] = (pos[k] + 1) % len[k];
        }
        return sum * 0.35f;
    }

private:
    static constexpr int lines = 8;
    float fs = 44100.0f, damp = 0.3f, lastSize = -1.0f;
    std::array<std::vector<float>, lines> buf;
    std::array<int, lines> len {}, pos {};
    std::array<float, lines> g {}, lp {};
    std::vector<float> pre;
    int prePos = 0;
};

// ------------------------------------------------------------------ the whole kick
class KickEngine
{
public:
    static constexpr int oversample = 4;
    // latency of the 4x resampler in samples at the base rate (2 stages, 33 taps, up + down)
    static constexpr int latency = (HalfBand2x::taps - 1) / 2 / 2 * 2 + (HalfBand2x::taps - 1) / 2 / 4 * 2;

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        fsHigh = sampleRate * oversample;
        punch.prepare (sampleRate);
        verb.prepare (sampleRate);
        reset();
        coeffDirty = true;
    }

    void reset()
    {
        for (auto& v : voices) v = KickVoice(), v.prepare (fs);
        punch.reset(); verb.reset();
        st1.reset(); st2.reset(); rt1.reset(); rt2.reset();
        lowCut1.reset(); lowCut2.reset(); low.reset(); mid.reset(); high.reset();
        rLp1.reset(); rLp2.reset(); rHp.reset();
        lp1 = lp2 = dcX = dcY = 0.0f;
        compEnv = 0.0f; crushHold = 0.0f; crushCount = 0;
        sinceHit = -1; heldNotes = 0; held.fill (false);
        duckGain = 1.0f; gateGain = 0.0f; rDcX = rDcY = 0.0f;
        first = true;
    }

    void setParams (const KickParams& np)
    {
        const bool eqChanged = std::abs (np.lowCut - p.lowCut) + std::abs (np.eqLow - p.eqLow)
                             + std::abs (np.eqMid - p.eqMid) + std::abs (np.eqHigh - p.eqHigh)
                             + std::abs (np.rmbFilter - p.rmbFilter) > 1.0e-4f;
        if (eqChanged) coeffDirty = true;
        p = np;
    }

    void setSample (SamplePtr s) { sample = std::move (s); }
    void setTempo (double bpm)   { tempo = bpm > 20.0 ? bpm : 130.0; }

    void noteOn (int midiNote)
    {
        // the current hit fades out over 3 ms in the second slot, the new one starts clean
        if (voices[0].isActive())
        {
            voices[1] = voices[0];
            voices[1].beginFadeOut (3.0f);
        }
        voices[0].start (midiNote, p, sample);
        sinceHit = 0;
        if (midiNote >= 0 && midiNote < 128 && ! held[(size_t) midiNote]) { held[(size_t) midiNote] = true; ++heldNotes; }
        ++hits;
    }

    void noteOff (int midiNote)
    {
        if (midiNote >= 0 && midiNote < 128 && held[(size_t) midiNote]) { held[(size_t) midiNote] = false; --heldNotes; }
    }

    void allNotesOff() { held.fill (false); heldNotes = 0; }

    bool isSounding() const { return voices[0].isActive() || voices[1].isActive(); }
    int  samplesSinceHit() const { return sinceHit; }
    uint32_t hitCount() const { return hits; }

    float processSample()
    {
        if (coeffDirty) updateCoefficients();
        const float fsF = (float) fs;
        if (first)
        {
            sDrive = p.drive; sTone = p.driveTone; sWet = p.driveOn ? p.driveMix : 0.0f; sComp = p.comp; sClip = p.clip; sVol = p.volume;
            sRDrive = p.rmbDrive; sRLevel = p.rmbOn ? p.rmbLevel : 0.0f;
            first = false;
        }
        const float sm = 1.0f - std::exp (-1.0f / (0.01f * fsF));
        sDrive  += (p.drive - sDrive) * sm;
        sTone   += (p.driveTone - sTone) * sm;
        sWet    += ((p.driveOn ? p.driveMix : 0.0f) - sWet) * sm;
        sComp   += (p.comp - sComp) * sm;
        sClip   += (p.clip - sClip) * sm;
        sVol    += (p.volume - sVol) * sm;
        sRDrive += (p.rmbDrive - sRDrive) * sm;
        sRLevel += ((p.rmbOn ? p.rmbLevel : 0.0f) - sRLevel) * sm;

        float x = voices[0].process (p) + voices[1].process (p);
        x = punch.process (x, p.punch);

        // ---- rumble generator (base rate): offset + reverb, and its level envelope (duck x gate)
        const bool rumbleActive = p.rmbOn || sRLevel > 1.0e-4f;
        float r = 0.0f, rGain = 0.0f;
        if (rumbleActive)
        {
            r = verb.process (x, p.rmbSize, p.rmbOffset);
            rGain = rumbleEnvelope() * sRLevel * 0.5f;   // LEVEL 70%, no comp = about 6 dB under the kick hit
        }
        if (sinceHit >= 0 && sinceHit < (1 << 30)) ++sinceHit;

        // ---- 4x oversampled section
        float a0, a1, h[4];
        st1.up (x, a0, a1);
        st2.up (a0, h[0], h[1]);
        st2.up (a1, h[2], h[3]);
        float hr[4] = { 0, 0, 0, 0 };
        if (rumbleActive)
        {
            rt1.up (r, a0, a1);
            rt2.up (a0, hr[0], hr[1]);
            rt2.up (a1, hr[2], hr[3]);
        }
        const float kickOn   = p.outMode == 2 ? 0.0f : 1.0f;
        const float rumbleOn = p.outMode == 1 ? 0.0f : 1.0f;
        for (int k = 0; k < 4; ++k)
        {
            float v = kickHigh (h[k]) * kickOn;
            if (rumbleActive) v += rumbleHigh (hr[k]) * rGain * rumbleOn;
            h[k] = glueHigh (v);
        }
        const float b0 = st2.down (h[0], h[1]);
        const float b1 = st2.down (h[2], h[3]);
        float y = st1.down (b0, b1);

        // ---- volume + safety limiter just under 0 dB
        y *= sVol * sVol * 1.3f;   // 0.7 = about -3 dB
        const float ay = std::abs (y);
        if (ay > 0.95f) y = std::copysign (0.95f + 0.05f * std::tanh ((ay - 0.95f) / 0.05f), y);
        return y;
    }

private:
    // duck (dip at each hit, swell back) x gate (NOTE / AUTO / FREE), both smoothed so nothing clicks
    float rumbleEnvelope()
    {
        const float fsF = (float) fs;
        const float beat = fsF * 60.0f / (float) tempo;

        float duckTarget = 1.0f;
        if (sinceHit >= 0)
        {
            const float swellLen = beat * (0.1f + 0.9f * p.rmbSwell);
            const float u = std::min (1.0f, (float) sinceHit / std::max (1.0f, swellLen));
            duckTarget = 1.0f - p.rmbDuck * (1.0f - std::pow (u, 1.5f));
        }
        float gateTarget = 1.0f;
        if (p.rmbLength == 0)      gateTarget = (sinceHit >= 0 && heldNotes > 0) ? 1.0f : 0.0f;               // NOTE
        else if (p.rmbLength == 1) gateTarget = (sinceHit >= 0 && (float) sinceHit < beat - 0.012f * fsF) ? 1.0f : 0.0f; // AUTO: closed 12 ms before the next beat

        // fast down (1 ms) so the kick gets its space, gentle elsewhere
        const float duckA = duckTarget < duckGain ? 1.0f - std::exp (-1.0f / (0.001f * fsF)) : 1.0f - std::exp (-1.0f / (0.003f * fsF));
        duckGain += (duckTarget - duckGain) * duckA;
        const float gateA = 1.0f - std::exp (-1.0f / ((gateTarget > gateGain ? 0.002f : 0.0025f) * fsF));
        gateGain += (gateTarget - gateGain) * gateA;
        return duckGain * gateGain;
    }

    void updateCoefficients()
    {
        coeffDirty = false;
        lowCut1.highPass (fsHigh, std::max (10.0f, p.lowCut), 0.5412);   // 4th-order Butterworth
        lowCut2.highPass (fsHigh, std::max (10.0f, p.lowCut), 1.3066);
        low.shelf (fsHigh, 100.0, p.eqLow, false);
        mid.peak (fsHigh, 350.0, 0.9, p.eqMid);
        high.shelf (fsHigh, 5000.0, p.eqHigh, true);
        rLp1.lowPass (fsHigh, std::clamp (p.rmbFilter, 30.0f, 2000.0f), 0.6);   // 24 dB, a little rounder than Butterworth
        rLp2.lowPass (fsHigh, std::clamp (p.rmbFilter, 30.0f, 2000.0f), 1.4);
        rHp.highPass (fsHigh, 28.0, 0.707);
    }

    float shape (float x)
    {
        const float d = sDrive;
        switch (p.driveType)
        {
            case 1: // HARD: straight clipping
            {
                const float g = dbToGain (d * 30.0f);
                return std::clamp (x * g, -1.0f, 1.0f) / (1.0f + 0.8f * d);
            }
            case 2: // TUBE: asymmetric, warm
            {
                const float g = dbToGain (d * 28.0f);
                const float bias = 0.25f * d;
                return (std::tanh (x * g + bias) - std::tanh (bias)) / (1.0f + 1.0f * d);
            }
            case 3: // FOLD: wavefolder, metallic
            {
                const float g = 1.0f + d * 7.0f;
                return std::sin (x * g * pi * 0.5f) / (1.0f + 0.3f * d);
            }
            case 4: // CRUSH: fewer bits and a lower sample rate
            {
                const int holdN = 1 + (int) (d * d * 40.0f);
                if (crushCount == 0) crushHold = x;
                crushCount = (crushCount + 1) % holdN;
                const float steps = std::pow (2.0f, 12.0f - d * 9.0f);
                return std::round (crushHold * steps) / steps;
            }
            default: // SOFT: smooth saturation
            {
                const float g = dbToGain (d * 30.0f);
                return std::tanh (x * g) / (1.0f + 0.9f * d);
            }
        }
    }

    // kick: drive + EQ
    float kickHigh (float x)
    {
        const float fsH = (float) fsHigh;
        if (sWet > 0.0001f)
        {
            float w = shape (x);
            const float dc = w - dcX + 0.9995f * dcY;   // DC blocker (TUBE adds offset)
            dcX = w; dcY = dc; w = dc;
            const float lpHz = std::min (800.0f * std::pow (25.0f, sTone), 0.45f * (float) fs);
            const float a = 1.0f - std::exp (-2.0f * pi * lpHz / fsH);
            lp1 += (w - lp1) * a;
            lp2 += (lp1 - lp2) * a;
            x = x + (lp2 - x) * sWet;
        }
        else
        {
            dcX = dcY = 0.0f;
            lp1 = lp2 = x;
        }
        if (p.lowCut > 20.5f) x = lowCut2.process (lowCut1.process (x));
        if (std::abs (p.eqLow) > 0.05f)  x = low.process (x);
        if (std::abs (p.eqMid) > 0.05f)  x = mid.process (x);
        if (std::abs (p.eqHigh) > 0.05f) x = high.process (x);
        return x;
    }

    // rumble: drive (growl) + 24 dB low-pass + sub clean-up
    float rumbleHigh (float x)
    {
        const float d = sRDrive;
        const float g = dbToGain (d * 34.0f) * 1.5f;
        const float bias = 0.15f * d;
        float w = (std::tanh (x * g + bias) - std::tanh (bias)) / (1.0f + 0.6f * d);
        const float dc = w - rDcX + 0.9995f * rDcY;
        rDcX = w; rDcY = dc;
        w = rLp2.process (rLp1.process (dc));
        return rHp.process (w);
    }

    // glue: comp + clip on whatever the output mode lets through
    float glueHigh (float x)
    {
        const float fsH = (float) fsHigh;
        // comp: threshold -6 .. -30 dB, ratio 1 .. 8, 6 ms attack, 90 ms release, auto make-up
        if (sComp > 0.001f)
        {
            const float lvl = std::abs (x);
            const float atk = std::exp (-1.0f / (0.006f * fsH)), rel = std::exp (-1.0f / (0.090f * fsH));
            compEnv = lvl > compEnv ? atk * compEnv + (1 - atk) * lvl : rel * compEnv + (1 - rel) * lvl;
            const float thr = -6.0f - sComp * 24.0f, ratio = 1.0f + sComp * 7.0f;
            const float envDb = 20.0f * std::log10 (compEnv + 1.0e-6f);
            const float over = std::max (0.0f, envDb - thr);
            const float gr = over - over / ratio;
            const float makeup = -thr * (1.0f - 1.0f / ratio) * 0.5f;
            x *= dbToGain (makeup - gr);
        }
        // clip: soft clipper with up to +15 dB push
        if (sClip > 0.001f)
        {
            const float g = dbToGain (sClip * 15.0f);
            const float c = std::tanh (x * g);
            x = x + (c - x) * std::min (1.0f, sClip * 4.0f);
        }
        return x;
    }

    KickParams p;
    SamplePtr sample;
    double fs = 44100.0, fsHigh = 176400.0, tempo = 130.0;
    std::array<KickVoice, 2> voices;
    Punch punch;
    RumbleVerb verb;
    HalfBand2x st1, st2, rt1, rt2;
    Biquad lowCut1, lowCut2, low, mid, high, rLp1, rLp2, rHp;
    bool coeffDirty = true, first = true;
    float sDrive = 0, sTone = 0, sWet = 0, sComp = 0, sClip = 0, sVol = 0.7f, sRDrive = 0, sRLevel = 0;
    float lp1 = 0, lp2 = 0, dcX = 0, dcY = 0, compEnv = 0, crushHold = 0, rDcX = 0, rDcY = 0;
    float duckGain = 1.0f, gateGain = 0.0f;
    int crushCount = 0, heldNotes = 0, sinceHit = -1;
    std::array<bool, 128> held {};
    uint32_t hits = 0;
};

} // namespace kc
