// Kick Control v0.3 — GENERATE / RANDOM: rolls rumble chains inside ranges that suit each style,
// then auto-levels every chain against your kick so no roll comes out too loud or too quiet.
#pragma once

#include "Params.h"
#include <initializer_list>

namespace kc
{

struct Rng
{
    uint32_t s;
    explicit Rng (uint32_t seed) : s (seed ? seed : 0x9e3779b9u) {}
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uni() { return (float) (next() >> 8) * (1.0f / 16777216.0f); }
    float range (float lo, float hi) { return lo + (hi - lo) * uni(); }
    bool chance (float p) { return uni() < p; }
    template <typename T> T pick (std::initializer_list<T> l) { return *(l.begin() + (int) (next() % (uint32_t) l.size())); }
};

struct Range { float lo, hi; };

struct StyleDef
{
    // chance each module is on
    float pSpace, pEcho, pDrive, pFilter;
    Range space, predelay, damp;
    std::vector<int> echoDivs;
    Range echoFb, echoDark;
    std::vector<int> driveTypes;
    Range drive;
    std::vector<int> filterTypes;
    Range tone, reso;
    std::vector<std::array<int, 4>> orders;   // preferred module orders
    // blend
    float duck, swell, length; int roll;
    float lowCut, highCut;
    float chain3Chance;                       // chance the third chain is on
};

inline const StyleDef& styleDef (int style)
{
    constexpr int S = modSpace, E = modEcho, D = modDrive, F = modFilter;
    static const std::array<StyleDef, numStyles> defs =
    {{
        // PEAK TIME: classic reverb -> drive -> low-pass, rolling under a punchy kick
        { 1.0f, 0.15f, 0.9f, 1.0f, { 0.42f, 0.62f }, { 0, 8 }, { 0.2f, 0.45f }, { 3, 2 }, { 0.3f, 0.5f }, { 0.5f, 0.8f },
          { 0, 2, 2 }, { 0.35f, 0.6f }, { 0, 0, 0 }, { 120, 200 }, { 0.05f, 0.35f },
          { { S, D, F, E }, { S, F, D, E }, { D, S, F, E } },
          0.85f, 0.4f, 0.92f, 0, 32, 320, 0.4f },
        // HYPNOTIC: long, dark, washy, slower swell
        { 1.0f, 0.4f, 0.75f, 1.0f, { 0.62f, 0.85f }, { 2, 14 }, { 0.1f, 0.35f }, { 2, 3, 1 }, { 0.35f, 0.6f }, { 0.6f, 0.9f },
          { 0, 2 }, { 0.15f, 0.4f }, { 0, 0, 1 }, { 80, 140 }, { 0.05f, 0.3f },
          { { S, E, D, F }, { S, D, F, E }, { E, S, D, F } },
          0.7f, 0.6f, 0.95f, 0, 28, 240, 0.6f },
        // HARD TECHNO: short, heavily driven, brighter, fast roll back
        { 1.0f, 0.3f, 1.0f, 1.0f, { 0.32f, 0.52f }, { 0, 6 }, { 0.3f, 0.6f }, { 3, 5 }, { 0.25f, 0.45f }, { 0.4f, 0.7f },
          { 1, 2, 5 }, { 0.6f, 0.9f }, { 0, 0, 1 }, { 160, 320 }, { 0.15f, 0.5f },
          { { S, D, F, E }, { D, S, F, E }, { S, E, D, F } },
          0.9f, 0.28f, 0.88f, 0, 38, 450, 0.5f },
        // INDUSTRIAL: folded / crushed, band-pass grit
        { 1.0f, 0.35f, 1.0f, 1.0f, { 0.38f, 0.58f }, { 0, 10 }, { 0.4f, 0.8f }, { 3, 4, 5 }, { 0.3f, 0.55f }, { 0.3f, 0.6f },
          { 3, 4, 5, 1 }, { 0.65f, 1.0f }, { 0, 1, 1 }, { 200, 600 }, { 0.3f, 0.7f },
          { { S, D, F, E }, { D, S, F, E }, { S, F, D, E } },
          0.85f, 0.3f, 0.86f, 0, 40, 900, 0.6f },
        // DUB TECHNO: echoes, bright space, gentle drive, long ring
        { 1.0f, 0.85f, 0.6f, 1.0f, { 0.65f, 0.9f }, { 5, 20 }, { 0.45f, 0.75f }, { 2, 1, 4 }, { 0.5f, 0.75f }, { 0.45f, 0.75f },
          { 0, 2 }, { 0.1f, 0.3f }, { 0, 1 }, { 150, 320 }, { 0.1f, 0.4f },
          { { S, E, D, F }, { E, S, D, F }, { S, E, F, D } },
          0.6f, 0.7f, 0.96f, 0, 30, 500, 0.7f },
        // ROLLING: 1/16 roll, mid-length tail
        { 1.0f, 0.2f, 0.9f, 1.0f, { 0.42f, 0.6f }, { 0, 6 }, { 0.2f, 0.45f }, { 3 }, { 0.3f, 0.45f }, { 0.5f, 0.8f },
          { 0, 2 }, { 0.35f, 0.6f }, { 0 }, { 110, 180 }, { 0.05f, 0.3f },
          { { S, D, F, E }, { S, F, D, E } },
          0.8f, 0.5f, 0.94f, 2, 32, 260, 0.4f },
        // HARD TRANCE: reverse-bass style swell into the next kick
        { 1.0f, 0.1f, 1.0f, 1.0f, { 0.6f, 0.75f }, { 0, 4 }, { 0.3f, 0.55f }, { 3 }, { 0.3f, 0.4f }, { 0.5f, 0.7f },
          { 0, 2 }, { 0.5f, 0.75f }, { 0 }, { 200, 300 }, { 0.1f, 0.35f },
          { { S, D, F, E }, { S, F, D, E } },
          1.0f, 0.95f, 0.95f, 0, 40, 380, 0.3f },
    }};
    return defs[(size_t) std::clamp (style, 0, numStyles - 1)];
}

// rolls one chain inside the style's ranges (level is set by the caller, trim by autoLevel)
inline void rollChain (std::vector<float>& v, int chain, int style, Rng& r)
{
    const auto& s = styleDef (style);
    auto set = [&] (int local, float value) { v[(size_t) chainParamIndex (chain, local)] = value; };
    auto pickV = [&] (const std::vector<int>& l) { return (float) l[(size_t) (r.next() % (uint32_t) l.size())]; };

    bool spaceOn = r.chance (s.pSpace), echoOn = r.chance (s.pEcho);
    if (! spaceOn && ! echoOn) spaceOn = true;   // something has to make the tail
    set (cSpaceOn, spaceOn ? 1.0f : 0.0f);
    set (cEchoOn, echoOn ? 1.0f : 0.0f);
    set (cDriveOn, r.chance (s.pDrive) ? 1.0f : 0.0f);
    set (cFilterOn, r.chance (s.pFilter) ? 1.0f : 0.0f);
    set (cOrder, (float) indexFromOrder (s.orders[(size_t) (r.next() % (uint32_t) s.orders.size())]));
    set (cSpace, r.range (s.space.lo, s.space.hi));
    set (cPredelay, r.range (s.predelay.lo, s.predelay.hi));
    set (cDamp, r.range (s.damp.lo, s.damp.hi));
    set (cEchoDiv, pickV (s.echoDivs));
    set (cEchoFb, r.range (s.echoFb.lo, s.echoFb.hi));
    set (cEchoDark, r.range (s.echoDark.lo, s.echoDark.hi));
    set (cDriveType, pickV (s.driveTypes));
    set (cDrive, r.range (s.drive.lo, s.drive.hi));
    set (cFilterType, pickV (s.filterTypes));
    set (cTone, r.range (s.tone.lo, s.tone.hi));
    set (cReso, r.range (s.reso.lo, s.reso.hi));
}

// the style's shape and band settings
inline void applyStyleBlend (std::vector<float>& v, int style)
{
    const auto& s = styleDef (style);
    v[gStyle] = (float) style;
    v[gDuck] = s.duck; v[gSwell] = s.swell; v[gLength] = s.length; v[gRoll] = (float) s.roll;
    v[gLowCut] = s.lowCut; v[gHighCut] = s.highCut;
}

// ---- auto-level: renders two beats of the kick through one chain and sets its trim
// so the rumble sits at a fixed distance under the kick, whatever the roll did.
struct ChainMeasure { float rmsDb, peakDb; };

inline ChainMeasure measureChain (const std::vector<float>& values, int chain, const std::vector<float>& kick, double sr, float bpm)
{
    auto v = values;
    for (int c = 0; c < numChains; ++c)
    {
        v[(size_t) chainParamIndex (c, cOn)] = c == chain ? 1.0f : 0.0f;
        v[(size_t) chainParamIndex (c, cSolo)] = 0.0f;
    }
    v[(size_t) chainParamIndex (chain, cLevel)] = 0.0f;
    v[(size_t) chainParamIndex (chain, cTrim)] = 0.0f;
    v[gPunch] = -60.0f; v[gRumble] = 0.0f; v[gClip] = 0.0f; v[gVolume] = 0.7f; v[gSync] = 0.0f; v[gOutput] = 0.0f;

    RumbleEngine e;
    e.prepare (sr);
    e.setTempo (bpm);
    e.setParams (paramsFromValues (v));
    const int beat = (int) (sr * 60.0 / bpm);
    std::vector<float> buf ((size_t) beat * 3, 0.0f);
    for (int b = 0; b < 3; ++b)
        for (int i = 0; i < beat && i < (int) kick.size(); ++i) buf[(size_t) (b * beat + i)] = kick[(size_t) i];
    e.process (buf.data(), nullptr, (int) buf.size());
    double acc = 0.0;
    float peak = 0.0f;
    for (int i = beat * 2; i < beat * 3; ++i) { acc += (double) buf[(size_t) i] * buf[(size_t) i]; peak = std::max (peak, std::abs (buf[(size_t) i])); }
    return { 10.0f * std::log10 ((float) (acc / beat) + 1.0e-12f), gainToDb (peak) };
}

inline float kickBodyDb (const std::vector<float>& kick, double sr)
{
    const int n = std::min ((int) kick.size(), (int) (sr * 0.06));
    double acc = 0.0;
    for (int i = 0; i < n; ++i) acc += (double) kick[(size_t) i] * kick[(size_t) i];
    return 10.0f * std::log10 ((float) (acc / std::max (1, n)) + 1.0e-12f);
}

// the rumble (over a whole beat) sits this far under the kick's first 60 ms,
// and one chain never peaks above this share of the kick's peak (three chains together stay under the kick)
constexpr float rumbleUnderKickDb = 11.0f;
constexpr float chainPeakUnderKickDb = 5.0f;

inline float kickPeakDb (const std::vector<float>& kick)
{
    float p = 0.0f;
    for (float s : kick) p = std::max (p, std::abs (s));
    return gainToDb (p);
}

inline void autoLevel (std::vector<float>& v, int chain, const std::vector<float>& kick, double sr, float bpm)
{
    const auto m = measureChain (v, chain, kick, sr, bpm);
    if (m.rmsDb < -100.0f) { v[(size_t) chainParamIndex (chain, cTrim)] = 0.0f; return; }
    const float byRms  = kickBodyDb (kick, sr) - rumbleUnderKickDb - m.rmsDb;
    const float byPeak = kickPeakDb (kick) - chainPeakUnderKickDb - m.peakDb;
    v[(size_t) chainParamIndex (chain, cTrim)] = std::clamp (std::min (byRms, byPeak), -30.0f, 30.0f);
}

// the whole rumble (all chains as set) must not peak above the kick: if it does, every chain comes down together
constexpr float rumbleBusUnderKickDb = 2.5f;

inline void limitRumbleBus (std::vector<float>& v, const std::vector<float>& kick, double sr, float bpm)
{
    auto w = v;
    w[gPunch] = -60.0f; w[gRumble] = 0.0f; w[gClip] = 0.0f; w[gVolume] = 0.7f; w[gSync] = 0.0f; w[gOutput] = 0.0f;
    for (int c = 0; c < numChains; ++c) w[(size_t) chainParamIndex (c, cSolo)] = 0.0f;
    RumbleEngine e;
    e.prepare (sr);
    e.setTempo (bpm);
    e.setParams (paramsFromValues (w));
    const int beat = (int) (sr * 60.0 / bpm);
    std::vector<float> buf ((size_t) beat * 3, 0.0f);
    for (int b = 0; b < 3; ++b)
        for (int i = 0; i < beat && i < (int) kick.size(); ++i) buf[(size_t) (b * beat + i)] = kick[(size_t) i];
    e.process (buf.data(), nullptr, (int) buf.size());
    float peak = 0.0f;
    for (int i = beat * 2; i < beat * 3; ++i) peak = std::max (peak, std::abs (buf[(size_t) i]));
    const float over = gainToDb (peak) - (kickPeakDb (kick) - rumbleBusUnderKickDb);
    if (over > 0.0f)
        for (int c = 0; c < numChains; ++c)
        {
            auto& t = v[(size_t) chainParamIndex (c, cTrim)];
            t = std::max (-30.0f, t - over);
        }
}

// GENERATE: new chains for every unlocked chain, plus the style's shape
inline void generate (std::vector<float>& v, int style, uint32_t seed, const std::array<bool, numChains>& locked,
                      const std::vector<float>& kick, double sr, float bpm)
{
    Rng r (seed);
    applyStyleBlend (v, style);
    const auto& s = styleDef (style);
    for (int c = 0; c < numChains; ++c)
    {
        if (locked[(size_t) c]) continue;
        rollChain (v, c, style, r);
        const bool on = c < 2 || r.chance (s.chain3Chance);
        v[(size_t) chainParamIndex (c, cOn)] = on ? 1.0f : 0.0f;
        v[(size_t) chainParamIndex (c, cLevel)] = c == 0 ? 0.0f : (c == 1 ? r.range (-6.0f, -3.0f) : r.range (-10.0f, -6.0f));
        autoLevel (v, c, kick, sr, bpm);
    }
    limitRumbleBus (v, kick, sr, bpm);
}

// RANDOM: one chain, same style
inline void randomizeChain (std::vector<float>& v, int chain, uint32_t seed, const std::vector<float>& kick, double sr, float bpm)
{
    Rng r (seed);
    rollChain (v, chain, (int) std::lround (v[gStyle]), r);
    v[(size_t) chainParamIndex (chain, cOn)] = 1.0f;
    autoLevel (v, chain, kick, sr, bpm);
    limitRumbleBus (v, kick, sr, bpm);
}

// ---- factory presets: INIT, then one fixed roll per style (levelled against the reference kick at 48 kHz, 135 BPM)
constexpr int numFactoryPresets = numStyles + 1;

inline const char* factoryPresetName (int i)
{
    static const char* names[] = { "INIT", "PEAK TIME", "HYPNOTIC", "HARD TECHNO", "INDUSTRIAL", "DUB TECHNO", "ROLLING 1/16", "HARD TRANCE SWELL" };
    return names[std::clamp (i, 0, numFactoryPresets - 1)];
}

inline std::vector<float> factoryPreset (int i)
{
    auto v = defaultValues();
    if (i <= 0)
    {
        // one gentle chain: SPACE -> DRIVE -> FILTER
        std::vector<float> kick = makeReferenceKick (48000.0, 48000);
        autoLevel (v, 0, kick, 48000.0, 135.0f);
        return v;
    }
    static const uint32_t seeds[] = { 0, 1101, 2203, 3307, 4409, 5501, 6607, 7703 };
    const std::vector<float> kick = makeReferenceKick (48000.0, 48000);
    generate (v, i - 1, seeds[i], { false, false, false }, kick, 48000.0, 135.0f);
    return v;
}

} // namespace kc
