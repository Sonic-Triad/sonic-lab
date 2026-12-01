#pragma once

#include <juce_dsp/juce_dsp.h>

// Feed-forward guitar compressor shared by the processor and the offline test.
// Thresholds are RMS dBFS. Modes change the detector only: Squeeze keeps the
// same threshold, ratio and static makeup in both modes.
//
// Sustain comes from catching the peak and letting the gain recover through the
// decay, so the fixed makeup lifts the tail. A release that holds the attack
// gain would only level one note against the next.
namespace CompDesign
{
    inline constexpr const char* modeId    = "mode";
    inline constexpr const char* squeezeId = "squeeze";
    inline constexpr const char* blendId   = "blend";
    inline constexpr const char* levelId   = "level";

    inline constexpr float defaultSqueeze = 0.35f;
    inline constexpr float defaultBlend   = 1.0f;
    inline constexpr float defaultLevelDb = 0.0f;

    inline constexpr float minLevelDb = -12.0f;
    inline constexpr float maxLevelDb =  12.0f;

    inline constexpr float minThresholdDb = -16.0f;
    inline constexpr float maxThresholdDb = -36.0f;
    inline constexpr float minRatio       = 1.4f;
    inline constexpr float maxRatio       = 6.0f;

    // Static makeup is the knee evaluated here, not the live envelope.
    inline constexpr float referenceDb   = -20.0f;
    inline constexpr float makeupFactor  = 0.6f;

    inline constexpr float minReleaseMs        = 50.0f;
    inline constexpr float dipForFastReleaseDb = 12.0f;
    inline constexpr float peakHoldMs          = 400.0f;
    inline constexpr float releaseSmoothMs     = 30.0f;
    inline constexpr float smoothSeconds       = 0.05f;

    inline constexpr float ceilingDb     = -1.0f;
    inline constexpr float ceilingKneeDb = -6.0f;

    inline constexpr float detectorFloorDb = -100.0f;

    struct ModeSettings
    {
        float attackMs;
        float releaseSlowMs;
        float releaseFastMs;
        float rmsMs;
        float hpfHz;
        float kneeDb;
    };

    // Strum keeps the pick and glues a chord. Sustain catches a lead and follows its decay.
    inline constexpr ModeSettings strumSettings   { 25.0f, 120.0f, 70.0f, 8.0f, 180.0f, 12.0f };
    inline constexpr ModeSettings sustainSettings {  5.0f, 350.0f, 80.0f, 5.0f,  80.0f,  6.0f };

    struct SqueezeLaw
    {
        float thresholdDb;
        float ratio;
    };

    inline ModeSettings settingsFor (float mode) noexcept
    {
        const auto mix = juce::jlimit (0.0f, 1.0f, mode);

        if (mix <= 0.0f)
            return strumSettings;

        if (mix >= 1.0f)
            return sustainSettings;

        const auto lerp = [mix] (float from, float to) noexcept
        {
            return from + (to - from) * mix;
        };

        return {
            lerp (strumSettings.attackMs, sustainSettings.attackMs),
            lerp (strumSettings.releaseSlowMs, sustainSettings.releaseSlowMs),
            lerp (strumSettings.releaseFastMs, sustainSettings.releaseFastMs),
            lerp (strumSettings.rmsMs, sustainSettings.rmsMs),
            lerp (strumSettings.hpfHz, sustainSettings.hpfHz),
            lerp (strumSettings.kneeDb, sustainSettings.kneeDb)
        };
    }

    inline SqueezeLaw squeezeLaw (float squeeze) noexcept
    {
        const auto amount = juce::jlimit (0.0f, 1.0f, squeeze);

        return {
            juce::jmap (amount, minThresholdDb, maxThresholdDb),
            juce::jmap (amount, minRatio, maxRatio)
        };
    }

    // Soft knee in dB. Returns gain reduction (<= 0): 0 below the knee,
    // the full ratio above it, and a quadratic join of width kneeDb.
    inline float softKneeGainDb (float detectorDb, float thresholdDb, float ratio, float kneeDb) noexcept
    {
        const auto width = juce::jmax (kneeDb, 0.001f);
        const auto slope = (1.0f / juce::jmax (1.0f, ratio)) - 1.0f;
        const auto half  = 0.5f * width;
        const auto below = thresholdDb - half;
        const auto above = thresholdDb + half;

        if (detectorDb <= below)
            return 0.0f;

        if (detectorDb >= above)
            return slope * (detectorDb - thresholdDb);

        const auto x = detectorDb - below;
        return slope * (x * x) / (2.0f * width);
    }

    inline float makeupDbFor (float thresholdDb, float ratio, float kneeDb) noexcept
    {
        return -makeupFactor * softKneeGainDb (referenceDb, thresholdDb, ratio, kneeDb);
    }

    // Settled output gain for a steady detector level, in dB, before Blend and Level.
    inline float staticOutputDb (float detectorDb, float squeeze, float mode) noexcept
    {
        const auto law  = squeezeLaw (squeeze);
        const auto knee = settingsFor (mode).kneeDb;

        return softKneeGainDb (detectorDb, law.thresholdDb, law.ratio, knee)
             + makeupDbFor (law.thresholdDb, law.ratio, knee);
    }

    inline float onePoleAlpha (double sampleRate, float timeMs) noexcept
    {
        const auto seconds = juce::jmax (0.0001f, timeMs) * 0.001f;
        const auto samples = static_cast<float> (sampleRate) * seconds;
        return 1.0f - std::exp (-1.0f / samples);
    }

    inline float clampFrequency (double sampleRate, float hz) noexcept
    {
        const auto nyquist = static_cast<float> (sampleRate * 0.49);
        return juce::jlimit (1.0f, juce::jmax (1.0f, nyquist), hz);
    }

    // Memoryless soft ceiling. Unity below -6 dBFS, zero slope at -1 dBFS, hard clamp after that.
    inline float applyCeiling (float sample) noexcept
    {
        const auto knee = juce::Decibels::decibelsToGain (ceilingKneeDb);
        const auto ceiling = juce::Decibels::decibelsToGain (ceilingDb);
        const auto sign = sample < 0.0f ? -1.0f : 1.0f;
        const auto magnitude = std::abs (sample);

        if (magnitude <= knee)
            return sample;

        if (magnitude >= ceiling)
            return sign * ceiling;

        const auto u = (magnitude - knee) / (ceiling - knee);
        const auto shaped = u + (u * u) - (u * u * u);
        return sign * (knee + (ceiling - knee) * shaped);
    }

    inline float ceilingLinear() noexcept
    {
        return juce::Decibels::decibelsToGain (ceilingDb);
    }
}
