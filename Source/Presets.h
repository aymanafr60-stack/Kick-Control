// Kick Control — factory presets (starting points to tweak, not finished sounds).
// Values are in knob units, in the order of kc::soundParamIds. Volumes are level-matched
// with tools/render_test.cpp so switching presets doesn't jump in loudness.
//
// v0.1 has the kicks that need no tail: 909-style techno, trance and psytrance.
// Rumble and reverse-bass presets arrive with the RUMBLE section in v0.2.
#pragma once

#include "ParamMap.h"

namespace kc
{

struct Preset
{
    const char* name;
    float values[numSoundParams];
};

//  tune  pAmt  pTime hold decay punch synth | cType cLvl cTone cLen | sLvl sPitch sStart | dOn dType drive dTone dMix | lowCut eqLow eqMid eqHigh comp clip volume
inline const Preset factoryPresets[] =
{
    { "INIT",          { 31, 30, 22, 30, 380, 0.20f, 1.0f,  0, 0.30f, 0.50f,  8,  1.0f, 0, 0,  0, 0, 0.30f, 0.80f, 1.0f,  20,  0.0f,  0.0f, 0.0f, 0.00f, 0.00f, 0.574f } },
    { "909 TECHNO",    { 31, 24, 30, 20, 520, 0.25f, 1.0f,  0, 0.35f, 0.40f,  6,  1.0f, 0, 0,  1, 0, 0.15f, 0.70f, 1.0f,  25,  1.5f,  0.0f, 0.0f, 0.20f, 0.10f, 0.634f } },
    { "DRIVEN TECHNO", { 31, 26, 26, 25, 430, 0.30f, 1.0f,  0, 0.30f, 0.35f,  7,  1.0f, 0, 0,  1, 2, 0.50f, 0.55f, 1.0f,  30,  2.0f, -2.0f, 0.0f, 0.40f, 0.30f, 0.627f } },
    { "TRANCE PUNCH",  { 33, 36, 15, 25, 300, 0.45f, 1.0f,  1, 0.45f, 0.65f,  5,  1.0f, 0, 0,  1, 0, 0.25f, 0.75f, 1.0f,  30,  1.0f, -3.0f, 2.0f, 0.40f, 0.30f, 0.628f } },
    { "TRANCE ROUND",  { 32, 30, 20, 30, 360, 0.25f, 1.0f,  1, 0.30f, 0.45f,  6,  1.0f, 0, 0,  0, 0, 0.20f, 0.80f, 1.0f,  28,  2.0f, -2.0f, 0.0f, 0.30f, 0.15f, 0.645f } },
    { "PSYTRANCE",     { 30, 48,  7, 15, 170, 0.50f, 1.0f,  1, 0.55f, 0.80f,  3,  1.0f, 0, 0,  1, 1, 0.20f, 0.80f, 1.0f,  32,  1.0f, -2.0f, 1.5f, 0.30f, 0.40f, 0.606f } },
    { "FULL-ON PSY",   { 31, 52,  5, 12, 140, 0.60f, 1.0f,  0, 0.50f, 0.90f,  3,  1.0f, 0, 0,  1, 0, 0.35f, 0.85f, 1.0f,  35,  0.0f, -3.0f, 3.0f, 0.40f, 0.45f, 0.627f } },
};

inline constexpr int numFactoryPresets = (int) (sizeof (factoryPresets) / sizeof (factoryPresets[0]));

inline KickParams presetToParams (const Preset& pr)
{
    KickParams p;
    for (int i = 0; i < numSoundParams; ++i) applyParam (p, soundParamIds[i], pr.values[i]);
    return p;
}

} // namespace kc
