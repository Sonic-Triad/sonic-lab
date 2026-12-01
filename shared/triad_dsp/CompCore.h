#pragma once

#include "CompDesign.h"

#include <atomic>

#include <juce_dsp/juce_dsp.h>

// Feed-forward guitar compressor. The plugin wrapper owns parameters, state and meters.
class CompCore
{
public:
    CompCore() = default;

    void setParameters (std::atomic<float>* mode, std::atomic<float>* squeezeAmount,
                        std::atomic<float>* blendAmount, std::atomic<float>* level) noexcept;

    void prepare (double sampleRate, int samplesPerBlock, juce::uint32 numChannels);
    void reset();

    void updateParameters();
    void clearDynamics() noexcept;
    void process (juce::AudioBuffer<float>& buffer);

    float getEnvelopeDb() const noexcept { return envelopeDb; }

private:
    float advanceEnvelope (float meanSquare, const CompDesign::ModeSettings& settings, const CompDesign::SqueezeLaw& law) noexcept;

    std::atomic<float>* modeParam    = nullptr;
    std::atomic<float>* squeezeParam = nullptr;
    std::atomic<float>* blendParam   = nullptr;
    std::atomic<float>* levelParam   = nullptr;

    juce::dsp::StateVariableTPTFilter<float> sidechain;

    juce::SmoothedValue<float> modeMix  { 0.0f };
    juce::SmoothedValue<float> squeeze  { CompDesign::defaultSqueeze };
    juce::SmoothedValue<float> blend    { CompDesign::defaultBlend };
    juce::SmoothedValue<float> levelDb  { CompDesign::defaultLevelDb };

    double preparedSampleRate = 48000.0;
    float appliedCutoffHz = -1.0f;
    float envelopeDb = 0.0f;
    float peakDb = CompDesign::detectorFloorDb;
    float power = 0.0f;
    float releaseMs = CompDesign::strumSettings.releaseSlowMs;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CompCore)
};
