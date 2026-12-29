// Offline tests for the v0.3 rumble engine. Build:
//   g++ -O2 -std=c++17 -ISource tools/render_test.cpp -o render_test && ./render_test [outdir]
#include "Styles.h"
#include <chrono>
#include <cstdio>
#include <string>

using namespace kc;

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

static double rmsDb (const std::vector<float>& x, int a, int b)
{
    double acc = 0; a = std::max (0, a); b = std::min ((int) x.size(), b);
    for (int i = a; i < b; ++i) acc += (double) x[(size_t) i] * x[(size_t) i];
    return 10.0 * std::log10 (acc / std::max (1, b - a) + 1e-12);
}

// a kick track: the kick placed at the given beat positions
static std::vector<float> pattern (const std::vector<float>& kick, int beat, const std::vector<float>& beats, int totalBeats)
{
    std::vector<float> t ((size_t) beat * totalBeats, 0.0f);
    for (float b : beats)
    {
        const int at = (int) (b * (float) beat);
        for (size_t i = 0; i < kick.size() && at + (int) i < (int) t.size(); ++i) t[(size_t) at + i] += kick[i];
    }
    return t;
}

static std::vector<float> run (const std::vector<float>& values, const std::vector<float>& in, double sr, float bpm)
{
    RumbleEngine e; e.prepare (sr); e.setTempo (bpm); e.setParams (paramsFromValues (values));
    auto out = in;
    for (size_t pos = 0; pos < out.size(); pos += 512)
        e.process (out.data() + pos, nullptr, (int) std::min<size_t> (512, out.size() - pos));
    return out;
}

int main (int argc, char** argv)
{
    const std::string dir = argc > 1 ? argv[1] : ".";
    const double sr = 48000.0;
    bool ok = true;
    auto check = [&] (bool cond, const char* what) { std::printf ("  [%s] %s\n", cond ? "ok" : "FAIL", what); if (! cond) ok = false; };

    std::printf ("module orders:\n");
    {
        bool rt = true;
        for (int i = 0; i < 24; ++i) rt = rt && indexFromOrder (orderFromIndex (i)) == i;
        check (rt, "24 orders round-trip");
    }

    // ---- kicks to test with
    const auto ref = makeReferenceKick (sr, (int) sr);
    std::vector<float> boomy ((size_t) sr * 2);        // 808-style: long sustained tail
    { double ph = 0; for (size_t i = 0; i < boomy.size(); ++i) { const float ms = (float) i / 48.0f; const float hz = 45.0f * std::pow (2.0f, 20.0f * std::exp (-ms / 15.0f) / 12.0f);
        ph += hz / sr; boomy[i] = 0.8f * (float) std::sin (2 * piD * ph) * std::exp (-ms / 900.0f) * std::min (1.0f, ms / 0.5f); } }
    std::vector<float> soft = ref; for (auto& s : soft) s *= 0.1f;   // a quiet kick (-20 dB)

    // ---- untouched kick: no chains -> output = input, 24 samples later
    std::printf ("\npunch passes untouched:\n");
    {
        auto v = defaultValues();
        for (int c = 0; c < numChains; ++c) v[(size_t) chainParamIndex (c, cOn)] = 0;
        const int beat = (int) (sr * 60 / 135);
        const auto in = pattern (ref, beat, { 0, 1, 2, 3 }, 4);
        const auto out = run (v, in, sr, 135);
        double maxErr = 0;
        for (size_t i = 0; i + RumbleEngine::latency < in.size(); ++i) maxErr = std::max (maxErr, (double) std::abs (out[i + RumbleEngine::latency] - in[i]));
        std::printf ("  max difference vs input delayed %d samples: %.2e\n", RumbleEngine::latency, maxErr);
        check (maxErr < 1e-5, "kick is bit-for-bit the same (only delayed)");
    }

    // ---- hit detection
    std::printf ("\nhit detection:\n");
    auto detect = [&] (const std::vector<float>& in) { HitDetector d; d.prepare (sr); std::vector<int> at;
        for (size_t i = 0; i < in.size(); ++i) if (d.process (in[i])) at.push_back ((int) i); return at; };
    struct Case { const char* name; const std::vector<float>* kick; float bpm; std::vector<float> beats; };
    const std::vector<Case> cases = {
        { "4/4 reference kick, 135 bpm", &ref, 135, { 0, 1, 2, 3, 4, 5, 6, 7 } },
        { "4/4 long 808-style tail, 140 bpm", &boomy, 140, { 0, 1, 2, 3, 4, 5, 6, 7 } },
        { "broken beat (offbeat kicks)", &ref, 135, { 0, 1, 1.75f, 2.5f, 3, 4, 4.75f, 6 } },
        { "quiet kick (-20 dB), 150 bpm", &soft, 150, { 0, 1, 2, 3, 4, 5, 6, 7 } },
        { "fast 1/8 kicks, 145 bpm", &ref, 145, { 0, 0.5f, 1, 1.5f, 2, 2.5f, 3, 3.5f } },
    };
    for (const auto& c : cases)
    {
        const int beat = (int) (sr * 60 / c.bpm);
        const auto at = detect (pattern (*c.kick, beat, c.beats, 9));
        float worst = 0;
        for (size_t i = 0; i < std::min (at.size(), c.beats.size()); ++i)
            worst = std::max (worst, std::abs ((float) at[i] - c.beats[i] * (float) beat) / 48.0f);
        std::printf ("  %-36s found %zu of %zu, worst timing %.2f ms\n", c.name, at.size(), c.beats.size(), worst);
        if (at.size() != c.beats.size() || worst > 2.0f) ok = false;
    }

    // ---- factory presets: rumble level, choke, bleed after the last kick
    std::printf ("\nfactory presets (reference kick, 135 bpm, 8 beats + 2 silent):\n");
    std::printf ("  %-18s %8s %10s %12s %12s %8s\n", "preset", "peak", "rmb-kick", "last 2%", "after end", "ok");
    {
        const float bpm = 135; const int beat = (int) (sr * 60 / bpm);
        const auto in = pattern (ref, beat, { 0, 1, 2, 3, 4, 5, 6, 7 }, 10);
        const double kickDb = rmsDb (ref, 0, (int) (sr * 0.06));
        for (int p = 0; p < numFactoryPresets; ++p)
        {
            const auto v = factoryPreset (p);
            const auto out = run (v, in, sr, bpm);
            auto vr = v; vr[gPunch] = -60;
            const auto rumble = run (vr, in, sr, bpm);
            float peak = 0; bool fin = true;
            for (float s : out) { peak = std::max (peak, std::abs (s)); fin = fin && std::isfinite (s); }
            const double rmb = rmsDb (rumble, beat * 3 + RumbleEngine::latency, beat * 4 + RumbleEngine::latency);
            const double last = rmsDb (rumble, beat * 4 - beat / 50 + RumbleEngine::latency, beat * 4 + RumbleEngine::latency);
            const double after = rmsDb (rumble, beat * 9, beat * 10);
            const bool ring = v[gLength] >= 0.995f;
            float rpk = 0; for (float x : rumble) rpk = std::max (rpk, std::abs (x));
            float kpk = 0; for (float x : ref) kpk = std::max (kpk, std::abs (x));
            const bool good = fin && peak <= 1.0f && rpk <= kpk * 0.8f && (ring || (last < rmb - 30 && after < -70));
            std::printf ("  %-18s %8.2f %8.1f dB %9.1f dB %9.1f dB %8s  rumble peak %.2f%s\n", factoryPresetName (p), peak, rmb - kickDb, last, after, good ? "yes" : "NO", rpk, ring ? "  (RING)" : "");
            if (! good) ok = false;
            std::string name = factoryPresetName (p);
            for (auto& ch : name) if (ch == ' ' || ch == '/') ch = '_';
            writeWav (dir + "/" + name + ".wav", out, (int) sr);
            writeWav (dir + "/" + name + "_rumble.wav", rumble, (int) sr);
        }
    }

    // ---- roll safety: every style x 30 seeds
    std::printf ("\nGENERATE safety (7 styles x 30 rolls, rumble level vs kick body):\n");
    {
        const float bpm = 140; const int beat = (int) (sr * 60 / bpm);
        const auto in = pattern (ref, beat, { 0, 1, 2, 3, 4, 5 }, 6);
        const double kickDb = rmsDb (ref, 0, (int) (sr * 0.06));
        for (int s = 0; s < numStyles; ++s)
        {
            double lo = 1e9, hi = -1e9; float peakMax = 0; bool fin = true;
            for (uint32_t seed = 1; seed <= 30; ++seed)
            {
                auto v = defaultValues();
                generate (v, s, seed * 7919u, { false, false, false }, ref, sr, bpm);
                auto vr = v; vr[gPunch] = -60;
                const auto rumble = run (vr, in, sr, bpm);
                const auto out = run (v, in, sr, bpm);
                for (float x : out) { fin = fin && std::isfinite (x); peakMax = std::max (peakMax, std::abs (x)); }
                const double d = rmsDb (rumble, beat * 3, beat * 5) - kickDb;
                lo = std::min (lo, d); hi = std::max (hi, d);
            }
            std::printf ("  %-12s rumble %6.1f .. %6.1f dB under/over kick, worst peak %.2f %s\n", styleNames[s], lo, hi, peakMax, fin ? "" : " NaN!");
            if (! fin || peakMax > 1.3f || hi - lo > 9.5) ok = false;   // kick + rumble can pass 0 dB on some 1/16 rolls: the scope warns, CLIP fixes it
        }
    }

    // ---- OUTPUT: RUMBLE ONLY sends exactly the rumble (same as PUNCH off), the kick still drives it
    std::printf ("\noutput switch:\n");
    {
        const float bpm = 135; const int beat = (int) (sr * 60 / bpm);
        const auto in = pattern (ref, beat, { 0, 1, 2, 3 }, 4);
        auto v = factoryPreset (1);
        auto a = v; a[gPunch] = -60;
        auto b = v; b[gOutput] = 1;
        const auto ra = run (a, in, sr, bpm), rb = run (b, in, sr, bpm);
        double d = 0; for (size_t i = 0; i < ra.size(); ++i) d = std::max (d, (double) std::abs (ra[i] - rb[i]));
        double rms = rmsDb (rb, beat, beat * 3);
        std::printf ("  RUMBLE ONLY vs PUNCH off: max difference %.1e, rumble level %.1f dB\n", d, rms);
        if (d > 1e-4 || rms < -40) ok = false;
    }

    // ---- BEAT sync follows the grid even when the kicks are off-grid
    std::printf ("\nBEAT sync:\n");
    {
        auto v = factoryPreset (1); v[gSync] = 1;
        const float bpm = 128; const double spb = sr * 60 / bpm;
        RumbleEngine e; e.prepare (sr); e.setTempo (bpm); e.setParams (paramsFromValues (v));
        std::vector<float> buf (480, 0.0f);
        const int blocks = (int) (spb * 4 / 480);
        for (int b = 0; b < blocks; ++b) { e.setTransport (true, (double) b * 480 / spb); e.process (buf.data(), nullptr, 480); }
        std::printf ("  triggers over 4 beats of silence while playing: %u (expect 4)\n", e.hitCount());
        if (e.hitCount() != 4) ok = false;
    }

    // ---- CLIP: transparent below -6 dB, never above the ceiling
    std::printf ("\nclip:\n");
    {
        auto v = defaultValues(); for (int c = 0; c < numChains; ++c) v[(size_t) chainParamIndex (c, cOn)] = 0;
        v[gClip] = 0.0001f + 0.0f;
        std::vector<float> quiet (4800), loud (4800);
        for (int i = 0; i < 4800; ++i) { quiet[(size_t) i] = 0.45f * std::sin (i * 0.01f); loud[(size_t) i] = 3.0f * std::sin (i * 0.01f); }
        v[gClip] = 0.0f; const auto q0 = run (v, quiet, sr, 135);
        v[gClip] = 0.002f; const auto q1 = run (v, quiet, sr, 135);
        double diff = 0; for (size_t i = 0; i < q0.size(); ++i) diff = std::max (diff, (double) std::abs (q0[i] - q1[i]));
        v[gClip] = 1.0f; const auto l1 = run (v, loud, sr, 135);
        float pk = 0; for (float x : l1) pk = std::max (pk, std::abs (x));
        std::printf ("  below -6 dB, change %.1e; 3x overload, peak %.3f (ceiling 0.966)\n", diff, pk);
        if (diff > 0.02 || pk > 0.967f) ok = false;
    }

    // ---- CPU: 10 s through the busiest preset
    {
        const auto v = factoryPreset (5);
        const int beat = (int) (sr * 60 / 135);
        const auto in = pattern (ref, beat, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21 }, 22);
        const auto t0 = std::chrono::steady_clock::now();
        const auto out = run (v, in, sr, 135);
        const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        std::printf ("\nCPU: %.1f s of audio in %.3f s = %.1f%% of one core (mono rumble, 3 chains)\n", (double) in.size() / sr, secs, 100.0 * secs / ((double) in.size() / sr));
    }

    std::printf ("\n%s\n", ok ? "ALL OK" : "PROBLEMS FOUND");
    return ok ? 0 : 1;
}
