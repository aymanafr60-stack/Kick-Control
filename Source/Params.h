// Kick Control v0.3 — every parameter in one table, shared by the plugin, the presets, the generator and the tests.
#pragma once

#include "RumbleEngine.h"
#include <string>
#include <vector>

namespace kc
{

enum class Unit { pct, ms, hz, db, choice, toggle, spaceSec, swell, length, order, raw };

struct ParamDef
{
    std::string id, name;
    Unit unit;
    float min, max, def, step, skew;
    std::vector<std::string> choices;
    bool inPreset;   // settings that depend on your project (sync, volume, solo) stay put when you change presets
    bool visible;    // trim is set by the generator, not by you
};

inline const char* const styleNames[] = { "PEAK TIME", "HYPNOTIC", "HARD TECHNO", "INDUSTRIAL", "DUB TECHNO", "ROLLING", "HARD TRANCE" };
constexpr int numStyles = 7;

// global parameter indices
enum GlobalParam { gStyle, gDuck, gSwell, gLength, gRoll, gSync, gLowCut, gHighCut, gAlign, gFlip, gPunch, gRumble, gClip, gVolume, gOutput, numGlobal };
// per-chain parameter indices
enum ChainParam { cOn, cSolo, cOrder, cSpaceOn, cEchoOn, cDriveOn, cFilterOn, cSpace, cPredelay, cDamp, cEchoDiv, cEchoFb, cEchoDark,
                  cDriveType, cDrive, cFilterType, cTone, cReso, cLevel, cTrim, numChainParams };
constexpr int numChains = 3;
constexpr int numParams = numGlobal + numChains * numChainParams;

inline int chainParamIndex (int chain, int local) { return numGlobal + chain * numChainParams + local; }

inline const std::vector<ParamDef>& paramDefs()
{
    static const std::vector<ParamDef> defs = []
    {
        std::vector<ParamDef> d;
        const BlendParams b;
        std::vector<std::string> styles (std::begin (styleNames), std::end (styleNames));
        d.push_back ({ "style", "Style", Unit::choice, 0, (float) numStyles - 1, (float) b.style, 1, 1, styles, true, true });
        d.push_back ({ "duck", "Duck", Unit::pct, 0, 1, b.duck, 0, 1, {}, true, true });
        d.push_back ({ "swell", "Swell", Unit::swell, 0, 1, b.swell, 0, 1, {}, true, true });
        d.push_back ({ "length", "Length", Unit::length, 0.3f, 1.0f, b.length, 0, 1, {}, true, true });
        d.push_back ({ "roll", "Roll", Unit::choice, 0, 2, (float) b.roll, 1, 1, { "OFF", "1/8", "1/16" }, true, true });
        d.push_back ({ "sync", "Sync", Unit::choice, 0, 1, (float) b.sync, 1, 1, { "HIT", "BEAT" }, false, true });
        d.push_back ({ "low_cut", "Rumble Low Cut", Unit::hz, 20, 150, b.lowCut, 1, 0.6f, {}, true, true });
        d.push_back ({ "high_cut", "Rumble High Cut", Unit::hz, 80, 2000, b.highCut, 1, 0.4f, {}, true, true });
        d.push_back ({ "align", "Align", Unit::ms, 0, 20, b.align, 0.1f, 0.6f, {}, true, true });
        d.push_back ({ "flip", "Flip", Unit::toggle, 0, 1, b.flip ? 1.0f : 0.0f, 1, 1, {}, true, true });
        d.push_back ({ "punch", "Punch", Unit::db, -60, 6, b.punch, 0.1f, 2.5f, {}, true, true });
        d.push_back ({ "rumble", "Rumble", Unit::db, -60, 6, b.rumble, 0.1f, 2.5f, {}, true, true });
        d.push_back ({ "clip", "Clip", Unit::pct, 0, 1, b.clip, 0, 1, {}, true, true });
        d.push_back ({ "volume", "Volume", Unit::pct, 0, 1, b.volume, 0, 1, {}, false, true });
        d.push_back ({ "output", "Output", Unit::choice, 0, 1, (float) b.output, 1, 1, { "KICK + RUMBLE", "RUMBLE ONLY" }, false, true });

        for (int c = 0; c < numChains; ++c)
        {
            const std::string pre = "c" + std::to_string (c + 1) + "_", nm = "Chain " + std::to_string (c + 1) + " ";
            ChainParams cp;
            const bool on = c == 0;
            d.push_back ({ pre + "on", nm + "On", Unit::toggle, 0, 1, on ? 1.0f : 0.0f, 1, 1, {}, true, true });
            d.push_back ({ pre + "solo", nm + "Solo", Unit::toggle, 0, 1, 0, 1, 1, {}, false, true });
            d.push_back ({ pre + "order", nm + "Order", Unit::order, 0, 23, (float) cp.order, 1, 1, {}, true, true });
            d.push_back ({ pre + "space_on", nm + "Space On", Unit::toggle, 0, 1, cp.spaceOn ? 1.0f : 0.0f, 1, 1, {}, true, true });
            d.push_back ({ pre + "echo_on", nm + "Echo On", Unit::toggle, 0, 1, cp.echoOn ? 1.0f : 0.0f, 1, 1, {}, true, true });
            d.push_back ({ pre + "drive_on", nm + "Drive On", Unit::toggle, 0, 1, cp.driveOn ? 1.0f : 0.0f, 1, 1, {}, true, true });
            d.push_back ({ pre + "filter_on", nm + "Filter On", Unit::toggle, 0, 1, cp.filterOn ? 1.0f : 0.0f, 1, 1, {}, true, true });
            d.push_back ({ pre + "space", nm + "Space", Unit::spaceSec, 0, 1, cp.space, 0, 1, {}, true, true });
            d.push_back ({ pre + "predelay", nm + "Pre-delay", Unit::ms, 0, 40, cp.predelay, 0.1f, 0.6f, {}, true, true });
            d.push_back ({ pre + "damp", nm + "Space Tone", Unit::pct, 0, 1, cp.damp, 0, 1, {}, true, true });
            d.push_back ({ pre + "echo_div", nm + "Echo Time", Unit::choice, 0, 5, (float) cp.echoDiv, 1, 1, { "1/4", "1/8", "1/8D", "1/16", "1/16T", "1/32" }, true, true });
            d.push_back ({ pre + "echo_fb", nm + "Echo Feedback", Unit::pct, 0, 0.92f, cp.echoFb, 0, 1, {}, true, true });
            d.push_back ({ pre + "echo_dark", nm + "Echo Dark", Unit::pct, 0, 1, cp.echoDark, 0, 1, {}, true, true });
            d.push_back ({ pre + "drive_type", nm + "Drive Type", Unit::choice, 0, 5, (float) cp.driveType, 1, 1, { "SOFT", "HARD", "TUBE", "FOLD", "CRUSH", "FUZZ" }, true, true });
            d.push_back ({ pre + "drive", nm + "Drive", Unit::pct, 0, 1, cp.drive, 0, 1, {}, true, true });
            d.push_back ({ pre + "filter_type", nm + "Filter Type", Unit::choice, 0, 2, (float) cp.filterType, 1, 1, { "LP", "BP", "HP" }, true, true });
            d.push_back ({ pre + "tone", nm + "Tone", Unit::hz, 40, 2000, cp.tone, 1, 0.35f, {}, true, true });
            d.push_back ({ pre + "reso", nm + "Resonance", Unit::pct, 0, 1, cp.reso, 0, 1, {}, true, true });
            d.push_back ({ pre + "level", nm + "Level", Unit::db, -30, 6, cp.level, 0.1f, 1.5f, {}, true, true });
            d.push_back ({ pre + "trim", nm + "Trim", Unit::db, -30, 30, cp.trim, 0.01f, 1, {}, true, false });
        }
        return d;
    }();
    return defs;
}

inline void applyParam (EngineParams& e, int index, float v)
{
    auto& b = e.blend;
    const int iv = (int) std::lround (v);
    if (index < numGlobal)
    {
        switch (index)
        {
            case gStyle:   b.style = iv; break;
            case gDuck:    b.duck = v; break;
            case gSwell:   b.swell = v; break;
            case gLength:  b.length = v; break;
            case gRoll:    b.roll = iv; break;
            case gSync:    b.sync = iv; break;
            case gLowCut:  b.lowCut = v; break;
            case gHighCut: b.highCut = v; break;
            case gAlign:   b.align = v; break;
            case gFlip:    b.flip = v > 0.5f; break;
            case gPunch:   b.punch = v; break;
            case gRumble:  b.rumble = v; break;
            case gClip:    b.clip = v; break;
            case gVolume:  b.volume = v; break;
            case gOutput:  b.output = iv; break;
            default: break;
        }
        return;
    }
    const int c = (index - numGlobal) / numChainParams, l = (index - numGlobal) % numChainParams;
    if (c < 0 || c >= numChains) return;
    auto& p = e.chain[(size_t) c];
    switch (l)
    {
        case cOn:         p.on = v > 0.5f; break;
        case cSolo:       p.solo = v > 0.5f; break;
        case cOrder:      p.order = iv; break;
        case cSpaceOn:    p.spaceOn = v > 0.5f; break;
        case cEchoOn:     p.echoOn = v > 0.5f; break;
        case cDriveOn:    p.driveOn = v > 0.5f; break;
        case cFilterOn:   p.filterOn = v > 0.5f; break;
        case cSpace:      p.space = v; break;
        case cPredelay:   p.predelay = v; break;
        case cDamp:       p.damp = v; break;
        case cEchoDiv:    p.echoDiv = iv; break;
        case cEchoFb:     p.echoFb = v; break;
        case cEchoDark:   p.echoDark = v; break;
        case cDriveType:  p.driveType = iv; break;
        case cDrive:      p.drive = v; break;
        case cFilterType: p.filterType = iv; break;
        case cTone:       p.tone = v; break;
        case cReso:       p.reso = v; break;
        case cLevel:      p.level = v; break;
        case cTrim:       p.trim = v; break;
        default: break;
    }
}

// all values, in table order -> engine parameters
inline EngineParams paramsFromValues (const std::vector<float>& values)
{
    EngineParams e;
    for (int i = 0; i < numParams && i < (int) values.size(); ++i) applyParam (e, i, values[(size_t) i]);
    return e;
}

inline std::vector<float> defaultValues()
{
    std::vector<float> v;
    for (const auto& d : paramDefs()) v.push_back (d.def);
    return v;
}

} // namespace kc
