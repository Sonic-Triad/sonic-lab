#pragma once

#include <cmath>

// Drive, tone and level constants shared by the overdrive core and its parameter layout.
namespace OverdriveDesign
{
    inline constexpr const char* driveId = "drive";
    inline constexpr const char* toneId  = "tone";
    inline constexpr const char* levelId = "level";

    inline constexpr float maxDriveDb = 40.0f;

    // Small DC offset before the waveshaper skews it, adding even harmonics
    inline constexpr float clipBias = 0.15f;

    // Tone knob (0..1) maps exponentially onto the post-clip low-pass cutoff
    inline constexpr float minToneHz = 600.0f;
    inline constexpr float maxToneHz = 9000.0f;

    inline float toneToCutoff (float tone)
    {
        return minToneHz * std::pow (maxToneHz / minToneHz, tone);
    }
}
