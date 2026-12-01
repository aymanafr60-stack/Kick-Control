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
    "low_cut", "eq_low", "eq_mid", "eq_high", "comp", "clip", "volume",
    "rmb_on", "rmb_size", "rmb_drive", "rmb_filter", "rmb_level", "rmb_duck", "rmb_swell", "rmb_offset"
};
inline constexpr int numSoundParams = (int) (sizeof (soundParamIds) / sizeof (soundParamIds[0]));

// settings that depend on how you use the plugin in your project, so presets leave them alone
inline const char* const settingParamIds[] = { "rmb_length", "out_mode" };
inline constexpr int numSettingParams = (int) (sizeof (settingParamIds) / sizeof (settingParamIds[0]));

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
    else if (is ("rmb_on"))      p.rmbOn = v > 0.5f;
    else if (is ("rmb_size"))    p.rmbSize = v;
    else if (is ("rmb_drive"))   p.rmbDrive = v;
    else if (is ("rmb_filter"))  p.rmbFilter = v;
    else if (is ("rmb_level"))   p.rmbLevel = v;
    else if (is ("rmb_duck"))    p.rmbDuck = v;
    else if (is ("rmb_swell"))   p.rmbSwell = v;
    else if (is ("rmb_offset"))  p.rmbOffset = v;
    else if (is ("rmb_length"))  p.rmbLength = (int) std::lround (v);
    else if (is ("out_mode"))    p.outMode = (int) std::lround (v);
}

} // namespace kc
