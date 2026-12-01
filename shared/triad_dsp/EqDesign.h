#pragma once

#include <juce_dsp/juce_dsp.h>

// Filter recipe shared by the processor and the response curve.
// Shelves and the mid peak are RBJ biquads. The low cut is a TPT state-variable
// high-pass in the processor (so its cutoff can move per sample); the curve uses
// a Butterworth biquad with the same cutoff and Q, which meets the SVF at -3 dB.
namespace EqDesign
{
    inline constexpr const char* lowCutId  = "lowCut";
    inline constexpr const char* bodyId    = "body";
    inline constexpr const char* midFreqId = "midFreq";
    inline constexpr const char* midGainId = "midGain";
    inline constexpr const char* airId     = "air";
    inline constexpr const char* levelId   = "level";

    inline constexpr float butterworthQ = 0.7071067811865476f;
    inline constexpr float midQ         = 1.0f;

    inline constexpr float bodyHz = 180.0f;
    inline constexpr float airHz  = 5000.0f;

    inline constexpr float minLowCutHz     = 40.0f;
    inline constexpr float maxLowCutHz     = 200.0f;
    inline constexpr float defaultLowCutHz = 80.0f;

    inline constexpr float minMidHz     = 250.0f;
    inline constexpr float maxMidHz     = 4000.0f;
    inline constexpr float defaultMidHz = 1000.0f;

    inline constexpr float minGainDb = -12.0f;
    inline constexpr float maxGainDb =  12.0f;

    inline float clampFrequency (double sampleRate, float hz) noexcept
    {
        const auto nyquist = static_cast<float> (sampleRate * 0.49);
        return juce::jlimit (1.0f, juce::jmax (1.0f, nyquist), hz);
    }

    inline std::array<float, 6> highPassCoefficients (double sampleRate, float cutoffHz)
    {
        return juce::dsp::IIR::ArrayCoefficients<float>::makeHighPass (
            sampleRate, clampFrequency (sampleRate, cutoffHz), butterworthQ);
    }

    inline std::array<float, 6> bodyCoefficients (double sampleRate, float gainDb)
    {
        return juce::dsp::IIR::ArrayCoefficients<float>::makeLowShelf (
            sampleRate, clampFrequency (sampleRate, bodyHz), butterworthQ,
            juce::Decibels::decibelsToGain (gainDb));
    }

    inline std::array<float, 6> midCoefficients (double sampleRate, float centreHz, float gainDb)
    {
        return juce::dsp::IIR::ArrayCoefficients<float>::makePeakFilter (
            sampleRate, clampFrequency (sampleRate, centreHz), midQ,
            juce::Decibels::decibelsToGain (gainDb));
    }

    inline std::array<float, 6> airCoefficients (double sampleRate, float gainDb)
    {
        return juce::dsp::IIR::ArrayCoefficients<float>::makeHighShelf (
            sampleRate, clampFrequency (sampleRate, airHz), butterworthQ,
            juce::Decibels::decibelsToGain (gainDb));
    }

    // Message-thread response of the same coefficients the audio thread installs.
    struct MagnitudeCurve
    {
        MagnitudeCurve (double rate, float lowCutHz, float bodyDb, float midFreqHz,
                        float midGainDb, float airDb, float levelDb)
            : sampleRate (rate),
              level (levelDb),
              highPass (highPassCoefficients (rate, lowCutHz)),
              body (bodyCoefficients (rate, bodyDb)),
              mid (midCoefficients (rate, midFreqHz, midGainDb)),
              air (airCoefficients (rate, airDb))
        {
        }

        float decibelsAt (float frequency) const
        {
            const auto limited = std::min (static_cast<double> (frequency), sampleRate * 0.499);
            const auto magnitude = highPass.getMagnitudeForFrequency (limited, sampleRate)
                                 * body.getMagnitudeForFrequency (limited, sampleRate)
                                 * mid.getMagnitudeForFrequency (limited, sampleRate)
                                 * air.getMagnitudeForFrequency (limited, sampleRate);

            return juce::Decibels::gainToDecibels (static_cast<float> (magnitude), -96.0f) + level;
        }

        double sampleRate;
        float level;
        juce::dsp::IIR::Coefficients<float> highPass, body, mid, air;
    };

    inline juce::NormalisableRange<float> hertzRange (float start, float end)
    {
        return { start, end,
                 [] (float rangeStart, float rangeEnd, float proportion)
                 {
                     return rangeStart * std::pow (rangeEnd / rangeStart, proportion);
                 },
                 [] (float rangeStart, float rangeEnd, float value)
                 {
                     return std::log (value / rangeStart) / std::log (rangeEnd / rangeStart);
                 } };
    }
}
