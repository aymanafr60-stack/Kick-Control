// Kick Control — factory presets (starting points to tweak, not finished sounds).
// Values are in knob units, in the order of kc::soundParamIds. Volumes are level-matched
// with tools/render_test.cpp so switching presets doesn't jump in loudness.
//
// Kicks with no tail (909-style techno, trance, psytrance) and, since v0.2, rumble kicks
// (peak time, hypnotic, hard techno, industrial) and a hard trance reverse-bass style.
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
//  | rmbOn size drive filter level duck swell offset
inline const Preset factoryPresets[] =
{
    { "INIT",          { 31, 30, 22, 30, 380, 0.20f, 1.0f,  0, 0.30f, 0.50f,  8,  1.0f, 0, 0,  0, 0, 0.30f, 0.80f, 1.0f,  20,  0.0f,  0.0f, 0.0f, 0.00f, 0.00f, 0.574f,  0, 0.55f, 0.45f, 180, 0.70f, 0.80f, 0.35f,  8 } },
    { "909 TECHNO",    { 31, 24, 30, 20, 520, 0.25f, 1.0f,  0, 0.35f, 0.40f,  6,  1.0f, 0, 0,  1, 0, 0.15f, 0.70f, 1.0f,  25,  1.5f,  0.0f, 0.0f, 0.20f, 0.10f, 0.634f,  0, 0.55f, 0.45f, 180, 0.70f, 0.80f, 0.35f,  8 } },
    { "DRIVEN TECHNO", { 31, 26, 26, 25, 430, 0.30f, 1.0f,  0, 0.30f, 0.35f,  7,  1.0f, 0, 0,  1, 2, 0.50f, 0.55f, 1.0f,  30,  2.0f, -2.0f, 0.0f, 0.40f, 0.30f, 0.627f,  0, 0.55f, 0.45f, 180, 0.70f, 0.80f, 0.35f,  8 } },
    { "TRANCE PUNCH",  { 33, 36, 15, 25, 300, 0.45f, 1.0f,  1, 0.45f, 0.65f,  5,  1.0f, 0, 0,  1, 0, 0.25f, 0.75f, 1.0f,  30,  1.0f, -3.0f, 2.0f, 0.40f, 0.30f, 0.628f,  0, 0.55f, 0.45f, 180, 0.70f, 0.80f, 0.35f,  8 } },
    { "TRANCE ROUND",  { 32, 30, 20, 30, 360, 0.25f, 1.0f,  1, 0.30f, 0.45f,  6,  1.0f, 0, 0,  0, 0, 0.20f, 0.80f, 1.0f,  28,  2.0f, -2.0f, 0.0f, 0.30f, 0.15f, 0.645f,  0, 0.55f, 0.45f, 180, 0.70f, 0.80f, 0.35f,  8 } },
    { "PSYTRANCE",     { 30, 48,  7, 15, 170, 0.50f, 1.0f,  1, 0.55f, 0.80f,  3,  1.0f, 0, 0,  1, 1, 0.20f, 0.80f, 1.0f,  32,  1.0f, -2.0f, 1.5f, 0.30f, 0.40f, 0.606f,  0, 0.55f, 0.45f, 180, 0.70f, 0.80f, 0.35f,  8 } },
    { "FULL-ON PSY",   { 31, 52,  5, 12, 140, 0.60f, 1.0f,  0, 0.50f, 0.90f,  3,  1.0f, 0, 0,  1, 0, 0.35f, 0.85f, 1.0f,  35,  0.0f, -3.0f, 3.0f, 0.40f, 0.45f, 0.627f,  0, 0.55f, 0.45f, 180, 0.70f, 0.80f, 0.35f,  8 } },
    // ---- rumble kicks (v0.2): the kick is shorter, the rumble carries the low end between hits
    { "RUMBLE PEAK TIME", { 31, 26, 24, 20, 300, 0.35f, 1.0f, 0, 0.30f, 0.40f, 6, 1.0f, 0, 0, 1, 2, 0.35f, 0.60f, 1.0f, 30, 1.0f, -2.0f, 0.0f, 0.20f, 0.25f, 0.601f, 1, 0.55f, 0.50f, 160, 0.50f, 0.85f, 0.35f, 6 } },
    { "HYPNOTIC RUMBLE",  { 29, 22, 28, 20, 340, 0.20f, 1.0f, 0, 0.20f, 0.30f, 6, 1.0f, 0, 0, 1, 0, 0.20f, 0.55f, 1.0f, 25, 1.0f, -1.0f, -1.0f, 0.20f, 0.15f, 0.642f, 1, 0.75f, 0.30f, 110, 0.60f, 0.70f, 0.60f, 10 } },
    { "HARD TECHNO",      { 32, 30, 18, 15, 240, 0.50f, 1.0f, 0, 0.40f, 0.55f, 5, 1.0f, 0, 0, 1, 2, 0.60f, 0.55f, 1.0f, 32, 1.0f, -3.0f, 1.0f, 0.25f, 0.40f, 0.577f, 1, 0.45f, 0.80f, 220, 0.55f, 0.90f, 0.25f, 4 } },
    { "INDUSTRIAL",       { 30, 34, 16, 15, 260, 0.45f, 1.0f, 0, 0.55f, 0.70f, 8, 1.0f, 0, 0, 1, 3, 0.45f, 0.50f, 0.8f, 30, 0.0f, -2.0f, 2.0f, 0.25f, 0.45f, 0.580f, 1, 0.50f, 1.00f, 320, 0.55f, 0.85f, 0.30f, 5 } },
    { "HARD TRANCE REVERSE", { 33, 36, 14, 20, 220, 0.45f, 1.0f, 1, 0.45f, 0.65f, 5, 1.0f, 0, 0, 1, 0, 0.30f, 0.75f, 1.0f, 30, 0.0f, -3.0f, 2.0f, 0.20f, 0.35f, 0.593f, 1, 0.70f, 0.70f, 250, 0.70f, 1.00f, 0.95f, 0 } },
};

inline constexpr int numFactoryPresets = (int) (sizeof (factoryPresets) / sizeof (factoryPresets[0]));

inline KickParams presetToParams (const Preset& pr)
{
    KickParams p;
    for (int i = 0; i < numSoundParams; ++i) applyParam (p, soundParamIds[i], pr.values[i]);
    return p;
}

} // namespace kc
