// Kick Control — parameter IDs and how each one maps onto the engine.
// Shared by the plugin, the presets and the offline test, so they can never disagree.
#pragma once

#include "KickEngine.h"
#include <cstring>

namespace kc
{

inline const char* const soundParamIds[] =
{
    "tune", "pitch_amt", "pitch_time", "hold", "decay", "punch", "synth_lvl",
    "click_type", "click_lvl", "click_tone", "click_len",
    "smp_lvl", "smp_pitch", "smp_start",
    "drive_on", "drive_type", "drive", "drive_tone", "drive_mix",
    "low_cut", "eq_low", "eq_mid", "eq_high", "comp", "clip", "volume"
};
inline constexpr int numSoundParams = (int) (sizeof (soundParamIds) / sizeof (soundParamIds[0]));

// sets one value (in knob units, as shown to the user) on the engine parameters
inline void applyParam (KickParams& p, const char* id, float v)
{
    auto is = [id] (const char* s) { return std::strcmp (id, s) == 0; };
    if      (is ("tune"))        p.tune = v;
    else if (is ("pitch_amt"))   p.pitchAmt = v;
    else if (is ("pitch_time"))  p.pitchTime = v;
    else if (is ("hold"))        p.hold = v;
    else if (is ("decay"))       p.decay = v;
    else if (is ("punch"))       p.punch = v;
    else if (is ("synth_lvl"))   p.synthLevel = v;
    else if (is ("click_type"))  p.clickType = (int) std::lround (v);
    else if (is ("click_lvl"))   p.clickLevel = v;
    else if (is ("click_tone"))  p.clickTone = v;
    else if (is ("click_len"))   p.clickLen = v;
    else if (is ("smp_lvl"))     p.sampleLevel = v;
    else if (is ("smp_pitch"))   p.samplePitch = v;
    else if (is ("smp_start"))   p.sampleStart = v;
    else if (is ("drive_on"))    p.driveOn = v > 0.5f;
    else if (is ("drive_type"))  p.driveType = (int) std::lround (v);
    else if (is ("drive"))       p.drive = v;
    else if (is ("drive_tone"))  p.driveTone = v;
    else if (is ("drive_mix"))   p.driveMix = v;
    else if (is ("low_cut"))     p.lowCut = v;
    else if (is ("eq_low"))      p.eqLow = v;
    else if (is ("eq_mid"))      p.eqMid = v;
    else if (is ("eq_high"))     p.eqHigh = v;
    else if (is ("comp"))        p.comp = v;
    else if (is ("clip"))        p.clip = v;
    else if (is ("volume"))      p.volume = v;
}

} // namespace kc
