// Kick Control v0.3 — the rumble engine (an effect that sits on your kick). Pure C++ (no JUCE).
//
//   YOUR KICK (input) -------------------------------------------- delayed 24 samples --> PUNCH level --+
//      |                                                                                               |
//      +--> CHAIN 1 --+                                                                                +--> CLIP --> OUT
//      +--> CHAIN 2 --+--> ALIGN (delay) --> FLIP --> BAND (low cut + high cut) --> SHAPE --> RUMBLE --+
//      +--> CHAIN 3 --+
//
//   Each chain = 4 modules in any order, each on or off:
//      SPACE   reverb (wet only): turns one hit into a tail
//      ECHO    tempo-synced delay: rhythmic repeats
//      DRIVE   6 distortion types, 4x oversampled (always in the path, so latency stays constant)
//      FILTER  low-pass / band-pass / high-pass with resonance
//   and four front knobs: SPACE (reverb size), DRIVE, TONE (filter frequency), LEVEL.
//
//   SHAPE starts at every kick (HIT: detected in the audio, or BEAT: the host's beat grid):
//      DUCK    how far the rumble dips on the hit
//      SWELL   how long it takes to come back (share of the beat, or of the roll step)
//      ROLL    off / 1/8 / 1/16: the dip repeats inside the beat (rolling rumble)
//      LENGTH  where the rumble stops, as a share of the beat. At that point the chains are CHOKED:
//              reverb and echo are emptied, so nothing bleeds into the next kick. Fully right = RING (no cut).
#pragma once

#include "Dsp.h"
#include <atomic>
#include <cstring>

namespace kc
{

enum Module { modSpace = 0, modEcho = 1, modDrive = 2, modFilter = 3 };

// the 24 possible orders of the 4 modules, numbered 0..23 (0 = SPACE ECHO DRIVE FILTER)
inline std::array<int, 4> orderFromIndex (int index)
{
    static const int facts[] = { 6, 2, 1, 1 };
    std::vector<int> pool { 0, 1, 2, 3 };
    std::array<int, 4> out {};
    int idx = std::clamp (index, 0, 23);
    for (int i = 0; i < 4; ++i)
    {
        const int k = idx / facts[i];
        idx %= facts[i];
        out[(size_t) i] = pool[(size_t) k];
        pool.erase (pool.begin() + k);
    }
    return out;
}

inline int indexFromOrder (const std::array<int, 4>& order)
{
    static const int facts[] = { 6, 2, 1, 1 };
    std::vector<int> pool { 0, 1, 2, 3 };
    int idx = 0;
    for (int i = 0; i < 4; ++i)
    {
        const auto it = std::find (pool.begin(), pool.end(), order[(size_t) i]);
        if (it == pool.end()) return 0;
        idx += (int) (it - pool.begin()) * facts[i];
        pool.erase (it);
    }
    return idx;
}

struct ChainParams
{
    bool  on = true, solo = false;
    int   order = 2;              // index 0..23 (2 = SPACE DRIVE ECHO FILTER)
    bool  spaceOn = true, echoOn = false, driveOn = true, filterOn = true;
    float space = 0.5f;           // reverb size 0..1 (decay 0.3 .. 6 s)
    float predelay = 4.0f;        // ms
    float damp = 0.35f;           // 0..1 dark .. bright
    int   echoDiv = 3;            // 1/4, 1/8, 1/8D, 1/16, 1/16T, 1/32
    float echoFb = 0.45f;         // 0..0.92
    float echoDark = 0.6f;        // 0..1
    int   driveType = 0;          // soft, hard, tube, fold, crush, fuzz
    float drive = 0.45f;          // 0..1
    int   filterType = 0;         // LP, BP, HP
    float tone = 160.0f;          // Hz
    float reso = 0.2f;            // 0..1
    float level = 0.0f;           // dB, your knob
    float trim = 0.0f;            // dB, set by GENERATE / RANDOM so every roll comes out at the same loudness
};

struct BlendParams
{
    int   style = 0;
    float duck = 0.85f;           // 0..1
    float swell = 0.4f;           // 0..1
    float length = 0.92f;         // 0.3..1 (1 = ring)
    int   roll = 0;               // off, 1/8, 1/16
    int   sync = 0;               // hit, beat
    float lowCut = 30.0f;         // Hz
    float highCut = 400.0f;       // Hz
    float align = 0.0f;           // ms the rumble is delayed
    bool  flip = false;           // rumble polarity
    float punch = 0.0f;           // dB
    float rumble = 0.0f;          // dB
    float clip = 0.0f;            // 0..1
    float volume = 0.7f;          // 0..1 (0.7 = unity)
    int   output = 0;             // 0 = kick + rumble, 1 = rumble only (for a separate rumble track)
};

struct EngineParams
{
    std::array<ChainParams, 3> chain;
    BlendParams blend;
};

// ------------------------------------------------------------------ one rumble chain
class Chain
{
public:
    static constexpr int latency = Oversampler4x::latency;

    void prepare (double sampleRate)
    {
        fs = (float) sampleRate;
        space.prepare (sampleRate);
        echo.prepare (sampleRate);
        reset();
    }

    void reset()
    {
        space.reset(); echo.reset(); os.reset(); shaper.reset(); filt.reset();
        lastOrder = -1;
    }

    float process (float x, const ChainParams& p, float beatSamples, bool choke)
    {
        if (p.order != lastOrder) { order = orderFromIndex (p.order); lastOrder = p.order; }
        for (int m : order)
        {
            switch (m)
            {
                case modSpace:  if (p.spaceOn) x = space.process (x, p.space, p.predelay, p.damp, choke); break;
                case modEcho:   if (p.echoOn)  x = echo.process (x, beatSamples, p.echoDiv, p.echoFb, p.echoDark, choke); break;
                case modDrive:
                {
                    const bool on = p.driveOn;
                    x = os.process (x, [&] (float s) { return on ? shaper.process (s, p.driveType, p.drive) : s; });
                    break;
                }
                case modFilter: if (p.filterOn) x = filt.process (x, fs, p.tone, p.reso, p.filterType); break;
                default: break;
            }
        }
        return x;
    }

private:
    float fs = 44100.0f;
    SpaceVerb space;
    Echo echo;
    Oversampler4x os;
    DriveShaper shaper;
    Svf filt;
    std::array<int, 4> order { 0, 2, 1, 3 };
    int lastOrder = -1;
};

// ------------------------------------------------------------------ kick detector (finds each hit in the audio)
class HitDetector
{
public:
    void prepare (double sampleRate)
    {
        const float f = (float) sampleRate;
        fastRel = std::exp (-1.0f / (0.002f * f));
        slowAtk = std::exp (-1.0f / (0.020f * f));
        slowRel = std::exp (-1.0f / (0.060f * f));
        peakRel = std::exp (-1.0f / (3.0f * f));
        minGap = (int) (0.07f * f);
        reset();
    }
    void reset() { fast = slow = peak = 0.0f; armed = true; sinceHit = 1 << 28; }
    float peakLevel() const { return peak; }   // recent kick peak (decays over ~3 s)

    bool process (float x)
    {
        const float a = std::abs (x);
        fast = std::max (a, fast * fastRel);
        slow = a > slow ? slowAtk * slow + (1.0f - slowAtk) * a : slowRel * slow + (1.0f - slowRel) * a;
        peak = std::max (a, peak * peakRel);
        if (sinceHit < (1 << 28)) ++sinceHit;
        if (! armed && fast < slow * 1.15f) armed = true;
        if (armed && sinceHit > minGap && fast > std::max (0.004f, 0.2f * peak) && fast > slow * 1.5f + 1.0e-4f)
        {
            armed = false;
            sinceHit = 0;
            return true;
        }
        return false;
    }

private:
    float fast = 0, slow = 0, peak = 0, fastRel = 0, slowAtk = 0, slowRel = 0, peakRel = 0;
    bool armed = true;
    int sinceHit = 1 << 28, minGap = 3000;
};

// ------------------------------------------------------------------ what the scope shows: one beat of audio from the last hit
struct ScopeFrame
{
    std::vector<float> input, punch, rumble, gain;   // all on the output timeline, mono
    int length = 0;
    float beatSamples = 0.0f;
    double sampleRate = 44100.0;
    uint32_t serial = 0;
};

// ------------------------------------------------------------------ the whole effect
class RumbleEngine
{
public:
    static constexpr int latency = Chain::latency;

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        for (auto& c : chains) c.prepare (sampleRate);
        detector.prepare (sampleRate);
        const auto maxAlign = (size_t) (0.025 * sampleRate) + 2;
        alignBuf.assign (maxAlign, 0.0f);
        const auto cap = (size_t) (sampleRate * 2.0);
        for (auto& f : frames)
        {
            f.input.assign (cap, 0.0f); f.punch.assign (cap, 0.0f); f.rumble.assign (cap, 0.0f); f.gain.assign (cap, 0.0f);
            f.length = 0; f.sampleRate = sampleRate;
        }
        reset();
    }

    void reset()
    {
        for (auto& c : chains) c.reset();
        detector.reset();
        punchL.fill (0.0f); punchR.fill (0.0f); inMono.fill (0.0f); gainLine.fill (1.0f); chokeLine.fill (0);
        linePos = 0;
        std::fill (alignBuf.begin(), alignBuf.end(), 0.0f);
        alignPos = 0;
        hp.reset(); lp.reset(); hp2.reset(); lp2.reset();
        sinceTrig = -1; gain = 1.0f; capturing = false;
        lastLowCut = lastHighCut = -1.0f;
        first = true;
    }

    void setParams (const EngineParams& np) { p = np; }
    void setTempo (double bpm) { tempo = bpm > 20.0 ? bpm : 130.0; }

    // host beat grid for BEAT sync: position (in quarter notes) of the first sample of the next block
    void setTransport (bool playing, double ppqAtBlockStart)
    {
        if (playing && ! isPlaying) lastBeat = (int64_t) std::floor (ppqAtBlockStart - 1.0e-6);   // fires only if we start right on a beat
        isPlaying = playing;
        ppq = ppqAtBlockStart;
    }

    uint32_t hitCount() const { return hits.load(); }

    // process a block in place (stereo or mono)
    void process (float* left, float* right, int n)
    {
        const float beat = (float) (fs * 60.0 / tempo);
        const double ppqPerSample = tempo / 60.0 / fs;
        updateFilters();

        const auto& b = p.blend;
        bool anySolo = false;
        for (auto& c : p.chain) anySolo = anySolo || (c.on && c.solo);

        if (first) { sPunch = dbToGain (b.punch); sRumble = dbToGain (b.rumble); sVol = volGain (b.volume); sKickOut = b.output == 1 ? 0.0f : 1.0f; first = false; }
        const float sm = 1.0f - std::exp (-1.0f / (0.01f * (float) fs));
        const float duckDown = 1.0f - std::exp (-1.0f / (0.001f * (float) fs));
        const float duckUp = 1.0f - std::exp (-1.0f / (0.003f * (float) fs));
        const int alignN = std::clamp ((int) (b.align * 0.001 * fs), 0, (int) alignBuf.size() - 1);

        for (int i = 0; i < n; ++i)
        {
            const float inL = left[i], inR = right != nullptr ? right[i] : left[i];
            const float mono = 0.5f * (inL + inR);

            // ---- trigger: a detected hit, or the beat grid
            bool trig = false;
            const bool hit = detector.process (mono);
            if (b.sync == 1 && isPlaying)
            {
                const auto beatIdx = (int64_t) std::floor (ppq + (double) i * ppqPerSample + 1.0e-9);
                trig = beatIdx != lastBeat;
                lastBeat = beatIdx;
            }
            else
                trig = hit;
            if (trig) { sinceTrig = 0; hits.fetch_add (1); }

            // ---- shape (on the input timeline)
            float target = 1.0f;
            bool choke = false;
            if (sinceTrig >= 0)
            {
                const float t = (float) sinceTrig;
                const float period = b.roll == 0 ? beat : beat / (b.roll == 1 ? 2.0f : 4.0f);
                const float tau = std::fmod (t, period);
                const float swellLen = period * (0.05f + 0.95f * b.swell);
                const float u = std::min (1.0f, tau / std::max (1.0f, swellLen));
                target = 1.0f - b.duck * (1.0f - std::pow (u, 1.5f));
                if (b.length < 0.995f && t >= b.length * beat) { target = 0.0f; choke = true; }
                if (sinceTrig < (1 << 30)) ++sinceTrig;
            }
            gain += (target - gain) * (target < gain ? duckDown : duckUp);

            // ---- rumble chains (from the mono input)
            float r = 0.0f;
            for (size_t c = 0; c < chains.size(); ++c)
            {
                const auto& cp = p.chain[c];
                if (! cp.on || (anySolo && ! cp.solo)) continue;
                r += chains[c].process (mono, cp, beat, choke) * dbToGain (cp.level + cp.trim);
            }

            // ---- delay lines so punch, shape and trigger line up with the chains' 24-sample latency
            const int L = latency;
            const int rd = (linePos - L + lineSize) % lineSize;
            punchL[(size_t) linePos] = inL; punchR[(size_t) linePos] = inR; inMono[(size_t) linePos] = mono;
            gainLine[(size_t) linePos] = gain; chokeLine[(size_t) linePos] = trig ? 1 : 0;
            const float dL = punchL[(size_t) rd], dR = punchR[(size_t) rd], dIn = inMono[(size_t) rd];
            const float g = gainLine[(size_t) rd];
            const bool outTrig = chokeLine[(size_t) rd] != 0;
            linePos = (linePos + 1) % lineSize;

            // ---- align, flip, band, shape, level
            alignBuf[(size_t) alignPos] = r;
            r = alignBuf[(size_t) ((alignPos - alignN + (int) alignBuf.size()) % (int) alignBuf.size())];
            alignPos = (alignPos + 1) % (int) alignBuf.size();
            if (b.flip) r = -r;
            r = lp2.process (lp.process (hp2.process (hp.process (r))));

            // safety ceiling: the rumble never peaks above 3/4 of your kick's peak (before the RUMBLE fader,
            // so you can still turn it up on purpose). Soft: untouched below 60% of the ceiling.
            {
                const float ceil = std::max (0.02f, detector.peakLevel() * 0.75f), knee = ceil * 0.6f;
                const float a = std::abs (r);
                if (a > knee) r = std::copysign (knee + (ceil - knee) * std::tanh ((a - knee) / (ceil - knee)), r);
            }

            sPunch  += (dbToGain (b.punch) - sPunch) * sm;
            sRumble += (dbToGain (b.rumble) - sRumble) * sm;
            sVol    += (volGain (b.volume) - sVol) * sm;
            const float rumbleOut = r * g * sRumble;
            sKickOut += ((b.output == 1 ? 0.0f : 1.0f) - sKickOut) * sm;   // RUMBLE ONLY: the kick still drives everything, it just isn't sent out
            float oL = dL * sPunch * sKickOut + rumbleOut, oR = dR * sPunch * sKickOut + rumbleOut;

            // ---- clip: pushes up to +12 dB into a soft-knee clipper (untouched below -6 dB, ceiling -0.3 dB)
            if (b.clip > 0.001f)
            {
                const float push = dbToGain (b.clip * 12.0f);
                oL = softClip (oL * push);
                oR = softClip (oR * push);
            }
            left[i] = oL * sVol;
            if (right != nullptr) right[i] = oR * sVol;

            capture (outTrig, dIn, 0.5f * (dL + dR) * sPunch * sVol, rumbleOut * sVol, g, beat);
        }
        if (isPlaying) ppq += (double) n * ppqPerSample;
    }

    // ---- scope frames: the editor copies the latest finished one (lock-free try-lock on the audio side)
    bool copyLatestFrame (ScopeFrame& dst, uint32_t knownSerial)
    {
        while (lock.test_and_set (std::memory_order_acquire)) {}
        bool fresh = false;
        const auto& src = frames[(size_t) ready];
        if (src.serial != knownSerial && src.length > 0)
        {
            dst.input.assign (src.input.begin(), src.input.begin() + src.length);
            dst.punch.assign (src.punch.begin(), src.punch.begin() + src.length);
            dst.rumble.assign (src.rumble.begin(), src.rumble.begin() + src.length);
            dst.gain.assign (src.gain.begin(), src.gain.begin() + src.length);
            dst.length = src.length; dst.beatSamples = src.beatSamples; dst.sampleRate = src.sampleRate; dst.serial = src.serial;
            fresh = true;
        }
        lock.clear (std::memory_order_release);
        return fresh;
    }

private:
    static float volGain (float v) { const float r = v / 0.7f; return r * r; }

    static float softClip (float x)
    {
        constexpr float knee = 0.5f, ceil = 0.966f;
        const float a = std::abs (x);
        if (a <= knee) return x;
        return std::copysign (knee + (ceil - knee) * std::tanh ((a - knee) / (ceil - knee)), x);
    }

    void updateFilters()
    {
        const auto& b = p.blend;
        if (std::abs (b.lowCut - lastLowCut) > 0.01f || std::abs (b.highCut - lastHighCut) > 0.01f)
        {
            lastLowCut = b.lowCut; lastHighCut = b.highCut;
            hp.highPass (fs, b.lowCut, 0.5412); hp2.highPass (fs, b.lowCut, 1.3066);   // 24 dB Butterworth
            lp.lowPass (fs, b.highCut, 0.5412); lp2.lowPass (fs, b.highCut, 1.3066);
        }
    }

    void capture (bool trig, float in, float punch, float rumble, float g, float beat)
    {
        if (trig)
        {
            if (capturing && frames[(size_t) writing].length > 0) publish();
            capturing = true;
            auto& nf = frames[(size_t) writing];
            nf.length = 0; nf.beatSamples = beat;
        }
        if (! capturing) return;
        auto& w = frames[(size_t) writing];
        const auto cap = (int) w.input.size();
        if (w.length < cap && (float) w.length < beat * 1.0f)
        {
            const auto k = (size_t) w.length;
            w.input[k] = in; w.punch[k] = punch; w.rumble[k] = rumble; w.gain[k] = g;
            ++w.length;
        }
        else
        {
            publish();
            capturing = false;
        }
    }

    void publish()
    {
        if (lock.test_and_set (std::memory_order_acquire)) return;   // the editor is copying: drop this one
        frames[(size_t) writing].serial = ++serialCounter;
        std::swap (ready, writing);
        lock.clear (std::memory_order_release);
        frames[(size_t) writing].length = 0;
    }

    EngineParams p;
    double fs = 44100.0, tempo = 130.0, ppq = 0.0;
    bool isPlaying = false, first = true;
    int64_t lastBeat = 0;
    std::array<Chain, 3> chains;
    HitDetector detector;

    static constexpr int lineSize = 64;
    std::array<float, lineSize> punchL {}, punchR {}, inMono {}, gainLine {};
    std::array<uint8_t, lineSize> chokeLine {};
    int linePos = 0;
    std::vector<float> alignBuf;
    int alignPos = 0;
    Biquad hp, hp2, lp, lp2;
    float lastLowCut = -1.0f, lastHighCut = -1.0f;

    int sinceTrig = -1;
    float gain = 1.0f, sPunch = 1.0f, sRumble = 1.0f, sVol = 1.0f, sKickOut = 1.0f;
    std::atomic<uint32_t> hits { 0 };

    std::array<ScopeFrame, 2> frames;
    int writing = 0, ready = 1;
    bool capturing = false;
    uint32_t serialCounter = 0;
    std::atomic_flag lock = ATOMIC_FLAG_INIT;
};

} // namespace kc
