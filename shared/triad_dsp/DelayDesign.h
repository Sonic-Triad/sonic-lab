#pragma once

#include <cmath>

#include <juce_dsp/juce_dsp.h>

// Tempo, filter and safety values shared by the processor and the timing test.
namespace DelayDesign
{
    inline constexpr const char* divisionId = "division";
    inline constexpr const char* feedbackId = "feedback";
    inline constexpr const char* mixId      = "mix";
    inline constexpr const char* toneId     = "tone";
    inline constexpr const char* modId      = "mod";
    inline constexpr const char* stackId    = "stack";
    inline constexpr const char* syncId     = "sync";

    // Not a parameter. Stored on the plugin state tree and published through an atomic.
    inline constexpr const char* tappedBpmProperty = "tappedBpm";

    // Message-thread tap window. Four stamps, so three intervals. A gap longer than
    // this restarts the window; a quarter at the 80 BPM floor is 0.75 s.
    inline constexpr int tapHistory    = 4;
    inline constexpr double tapResetMs = 2000.0;

    inline constexpr int divisionEighth  = 0;
    inline constexpr int divisionDotted  = 1;
    inline constexpr int divisionQuarter = 2;
    inline constexpr int defaultDivision = divisionDotted;

    inline constexpr float minFeedback     = 0.0f;
    inline constexpr float maxFeedback     = 0.50f;
    inline constexpr float defaultFeedback = 0.38f;

    inline constexpr float defaultMix = 0.45f;
    inline constexpr float defaultMod  = 0.25f;

    inline constexpr float minToneHz     = 1200.0f;
    inline constexpr float maxToneHz     = 8000.0f;
    inline constexpr float defaultToneHz = 4000.0f;
    inline constexpr float highPassHz    = 220.0f;
    inline constexpr float filterQ       = 0.7071067811865476f;

    inline constexpr double minBpm       = 80.0;
    inline constexpr double maxBpm       = 200.0;
    inline constexpr double fallbackBpm  = 120.0;

    inline constexpr double maxDelaySeconds   = 2.0;
    inline constexpr double jumpSeconds       = 0.008;
    inline constexpr double crossfadeSeconds  = 0.030;
    inline constexpr float modRateHz          = 5.0f;
    inline constexpr float modDepthSeconds    = 0.007f;
    inline constexpr float limitThreshold     = 0.9f;
    inline constexpr float stackLean          = 0.75f;
    inline constexpr double tailSeconds       = 8.0;

    inline float beatsForDivision (int division) noexcept
    {
        if (division <= divisionEighth)
            return 0.5f;

        if (division >= divisionQuarter)
            return 1.0f;

        return 0.75f;
    }

    inline double clampBpm (double bpm) noexcept
    {
        if (! std::isfinite (bpm) || bpm <= 0.0)
            return fallbackBpm;

        return juce::jlimit (minBpm, maxBpm, bpm);
    }

    // Musical delay for `beats` at `bpm`. Eighth = 0.5, dotted eighth = 0.75, quarter = 1.
    inline double delaySeconds (float beats, double bpm) noexcept
    {
        return static_cast<double> (beats) * 60.0 / clampBpm (bpm);
    }

    // Primary repeat length. Stack locks the main tap to an eighth; otherwise the division.
    // Host sync and tap tempo both arrive as `bpm`.
    inline int delayMilliseconds (float divisionRaw, bool stacked, double bpm) noexcept
    {
        const auto beats = stacked ? 0.5f : beatsForDivision (juce::roundToInt (divisionRaw));
        return juce::roundToInt (delaySeconds (beats, bpm) * 1000.0);
    }

    inline juce::NormalisableRange<float> toneRange()
    {
        return { minToneHz, maxToneHz,
                 [] (float start, float end, float proportion)
                 {
                     return start * std::pow (end / start, proportion);
                 },
                 [] (float start, float end, float value)
                 {
                     return std::log (value / start) / std::log (end / start);
                 } };
    }

    // Feedback-loop ceiling. Unity up to the threshold, then a tanh knee that stays under 1.
    inline float softLimit (float sample) noexcept
    {
        const auto magnitude = std::abs (sample);

        if (magnitude <= limitThreshold)
            return sample;

        const auto sign = std::copysign (1.0f, sample);
        const auto over = magnitude - limitThreshold;
        const auto span = 1.0f - limitThreshold;
        return sign * (limitThreshold + span * std::tanh (over / span));
    }
}
