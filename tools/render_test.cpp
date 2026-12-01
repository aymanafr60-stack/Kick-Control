// Offline test for the kick engine: renders every factory preset to a WAV
// (4 hits at the given tempo) and prints level, length and pitch measurements.
// Build: g++ -O2 -std=c++17 -I../Source render_test.cpp -o render_test
// Usage: ./render_test [outdir]
#include "Presets.h"
#include <cstdio>
#include <string>
#include <vector>

static void writeWav (const std::string& path, const std::vector<float>& data, int sr)
{
    FILE* f = std::fopen (path.c_str(), "wb");
    if (f == nullptr) return;
    const uint32_t n = (uint32_t) data.size(), bytes = n * 2;
    auto w32 = [&] (uint32_t v) { std::fwrite (&v, 4, 1, f); };
    auto w16 = [&] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
    std::fwrite ("RIFF", 1, 4, f); w32 (36 + bytes); std::fwrite ("WAVEfmt ", 1, 8, f);
    w32 (16); w16 (1); w16 (1); w32 ((uint32_t) sr); w32 ((uint32_t) sr * 2); w16 (2); w16 (16);
    std::fwrite ("data", 1, 4, f); w32 (bytes);
    for (float s : data) { int16_t v = (int16_t) std::lround (std::clamp (s, -1.0f, 1.0f) * 32767.0f); std::fwrite (&v, 2, 1, f); }
    std::fclose (f);
}

// one hit, returned without the resampler latency
static std::vector<float> renderHit (const kc::KickParams& p, int sr, int len, int note = 60)
{
    kc::KickEngine e;
    e.prepare (sr);
    e.setParams (p);
    e.noteOn (note);
    std::vector<float> out ((size_t) len);
    for (int i = 0; i < kc::KickEngine::latency; ++i) e.processSample();
    for (auto& s : out) s = e.processSample();
    return out;
}

// frequency from zero crossings in a window starting at t (ms)
static float pitchAt (const std::vector<float>& x, int sr, float ms, float winMs)
{
    const int a = (int) (ms * 0.001f * sr), b = std::min ((int) x.size() - 1, a + (int) (winMs * 0.001f * sr));
    int first = -1, last = -1, count = 0;
    for (int i = a + 1; i < b; ++i)
        if (x[(size_t) i - 1] < 0.0f && x[(size_t) i] >= 0.0f) { if (first < 0) first = i; last = i; ++count; }
    if (count < 2) return 0.0f;
    return (float) (count - 1) * (float) sr / (float) (last - first);
}

int main (int argc, char** argv)
{
    const std::string dir = argc > 1 ? argv[1] : ".";
    const int sr = 48000;
    bool ok = true;

    // ---- latency check: the resampler's real delay must match KickEngine::latency
    {
        kc::KickEngine e; e.prepare (sr);
        kc::KickParams p; p.synthLevel = 0; p.clickLevel = 0; e.setParams (p);
        // feed an impulse through the oversampled path by hand: use the click as a near-impulse instead
        kc::KickParams q = p; q.clickLevel = 1.0f; q.clickType = 1; q.clickLen = 0.5f; q.clickTone = 1.0f; q.volume = 0.7071f;
        e.setParams (q); e.noteOn (60);
        int peakAt = 0; float peak = 0;
        for (int i = 0; i < 200; ++i) { const float v = std::abs (e.processSample()); if (v > peak) { peak = v; peakAt = i; } }
        std::printf ("latency: declared %d, click peak at sample %d\n", kc::KickEngine::latency, peakAt);
    }

    std::printf ("\n%-15s %7s %7s %7s %8s %7s %7s %7s %7s\n", "preset", "peak", "rms120", "len40", "f@0.5ms", "f@10", "f@30", "f@80", "f@200");
    for (int i = 0; i < kc::numFactoryPresets; ++i)
    {
        const auto& pr = kc::factoryPresets[i];
        const auto p = kc::presetToParams (pr);
        const auto hit = renderHit (p, sr, sr * 2);

        float peak = 0; double sum = 0; bool nan = false;
        for (size_t k = 0; k < hit.size(); ++k)
        {
            if (! std::isfinite (hit[k])) nan = true;
            peak = std::max (peak, std::abs (hit[k]));
            if (k < (size_t) (sr * 12 / 100)) sum += (double) hit[k] * hit[k];
        }
        const float rmsDb = 10.0f * std::log10 ((float) (sum / (sr * 12 / 100)) + 1e-12f);
        // length: last sample above -40 dB
        int last = 0;
        for (size_t k = 0; k < hit.size(); ++k) if (std::abs (hit[k]) > 0.01f) last = (int) k;

        // pitch of the body alone (no click, no fx)
        auto body = p; body.clickLevel = 0; body.driveOn = false; body.comp = 0; body.clip = 0; body.punch = 0;
        body.lowCut = 20; body.eqLow = body.eqMid = body.eqHigh = 0;
        const auto b = renderHit (body, sr, sr);
        std::printf ("%-15s %7.2f %7.1f %6dms %8.0f %7.0f %7.0f %7.0f %7.0f%s\n", pr.name, peak, rmsDb, last * 1000 / sr,
                     pitchAt (b, sr, 0.0f, 3.0f), pitchAt (b, sr, 10.0f, 10.0f), pitchAt (b, sr, 30.0f, 25.0f),
                     pitchAt (b, sr, 80.0f, 60.0f), pitchAt (b, sr, 200.0f, 100.0f), nan ? "  NaN!" : "");
        if (nan) ok = false;
        // level matching: volume that would put rms120 at the target (gain is volume squared)
        std::printf ("%17s suggested volume for -11 dB: %.3f\n", "", pr.values[kc::numSoundParams - 1] * std::pow (10.0f, (-11.0f - rmsDb) / 40.0f));

        // a bar of four hits at a genre tempo, for listening
        const float bpm = i >= 5 ? 145.0f : (i >= 3 ? 138.0f : 132.0f);
        const int beat = (int) (sr * 60.0f / bpm);
        kc::KickEngine e; e.prepare (sr); e.setParams (p);
        std::vector<float> bar ((size_t) beat * 4 + sr / 2);
        for (size_t k = 0; k < bar.size(); ++k)
        {
            if (k % (size_t) beat == 0 && k < (size_t) beat * 4) e.noteOn (60);
            bar[k] = e.processSample();
        }
        std::string name = pr.name;
        for (auto& c : name) if (c == ' ' || c == '-') c = '_';
        writeWav (dir + "/" + name + ".wav", bar, sr);
    }

    // ---- every drive type at full drive: finite, bounded
    for (int t = 0; t < 5; ++t)
    {
        kc::KickParams p; p.driveOn = true; p.driveType = t; p.drive = 1.0f; p.comp = 1.0f; p.clip = 1.0f; p.volume = 1.0f;
        p.eqLow = 12; p.eqHigh = 12; p.lowCut = 150; p.punch = 1.0f; p.clickLevel = 1.0f;
        const auto h = renderHit (p, sr, sr);
        float peak = 0; bool nan = false;
        for (float v : h) { if (! std::isfinite (v)) nan = true; peak = std::max (peak, std::abs (v)); }
        std::printf ("drive type %d extreme: peak %.3f%s\n", t, peak, nan ? " NaN!" : "");
        if (nan || peak > 1.0f) ok = false;
    }

    // ---- fast retrigger: 1/32 notes at 150 bpm, check for jumps (clicks) at the cut
    {
        const auto p = kc::presetToParams (kc::factoryPresets[1]);
        kc::KickEngine e; e.prepare (sr); e.setParams (p);
        const int gap = (int) (sr * 60.0f / 150.0f / 8.0f);
        float maxJump = 0, prev = 0;
        std::vector<float> r ((size_t) gap * 8);
        for (size_t k = 0; k < r.size(); ++k)
        {
            if (k % (size_t) gap == 0) e.noteOn (60);
            r[k] = e.processSample();
            if (k > 0) maxJump = std::max (maxJump, std::abs (r[k] - prev));
            prev = r[k];
        }
        writeWav (dir + "/retrigger.wav", r, sr);
        std::printf ("retrigger max sample jump: %.3f\n", maxJump);
    }

    // ---- transpose: note 72 should be an octave above note 60
    {
        auto p = kc::presetToParams (kc::factoryPresets[0]); p.clickLevel = 0; p.punch = 0;
        const auto a = renderHit (p, sr, sr, 60), b = renderHit (p, sr, sr, 72);
        std::printf ("transpose: C5 %.1f Hz, C6 %.1f Hz (expect x2)\n", pitchAt (a, sr, 150, 100), pitchAt (b, sr, 150, 100));
    }

    std::printf ("\n%s\n", ok ? "ALL OK" : "PROBLEMS FOUND");
    return ok ? 0 : 1;
}
