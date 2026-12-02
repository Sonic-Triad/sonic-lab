#pragma once

#include "OverdriveDesign.h"

#include <atomic>

#include <juce_dsp/juce_dsp.h>

// 4x-oversampled soft clip. The plugin wrapper owns parameters, state and meters.
class OverdriveCore
{
public:
    OverdriveCore() = default;

    void setParameters (std::atomic<float>* drive, std::atomic<float>* tone, std::atomic<float>* level) noexcept;

    void prepare (double sampleRate, int samplesPerBlock, juce::uint32 numChannels);
    void releaseResources();
    void reset();
    int getLatencySamples() const noexcept { return latencySamples; }

    void updateParameters();
    void process (juce::dsp::AudioBlock<float>& block);

private:
    static constexpr size_t oversamplingFactorLog2 = 2;

    std::atomic<float>* driveParam = nullptr;
    std::atomic<float>* toneParam  = nullptr;
    std::atomic<float>* levelParam = nullptr;

    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;

    juce::dsp::StateVariableTPTFilter<float> inputHighPass;
    juce::dsp::Gain<float> driveGain;
    juce::dsp::StateVariableTPTFilter<float> dcBlocker;
    juce::dsp::StateVariableTPTFilter<float> toneFilter;
    juce::dsp::Gain<float> outputGain;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> toneCutoff { 4000.0f };

    int latencySamples = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OverdriveCore)
};
