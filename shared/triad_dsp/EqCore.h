#pragma once

#include "EqDesign.h"

#include <atomic>

#include <juce_dsp/juce_dsp.h>

// Guitar channel EQ. The plugin wrapper owns parameters, state and meters.
class EqCore
{
public:
    EqCore() = default;

    void setParameters (std::atomic<float>* lowCut, std::atomic<float>* bodyGain, std::atomic<float>* midFreq,
                        std::atomic<float>* midGain, std::atomic<float>* airGain, std::atomic<float>* level) noexcept;

    void prepare (double sampleRate, int samplesPerBlock, juce::uint32 numChannels);
    void reset();

    void updateParameters();
    void process (juce::dsp::AudioBlock<float>& block);

private:
    void updateIirCoefficients (float bodyGainDb, float midFreqHz, float midGainDb, float airGainDb);

    using FloatFilter = juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>,
                                                       juce::dsp::IIR::Coefficients<float>>;

    std::atomic<float>* lowCutParam  = nullptr;
    std::atomic<float>* bodyParam    = nullptr;
    std::atomic<float>* midFreqParam = nullptr;
    std::atomic<float>* midGainParam = nullptr;
    std::atomic<float>* airParam     = nullptr;
    std::atomic<float>* levelParam   = nullptr;

    juce::dsp::StateVariableTPTFilter<float> highPass;
    FloatFilter body;
    FloatFilter mid;
    FloatFilter air;
    juce::dsp::Gain<float> outputGain;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> lowCutHz { 80.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> bodyDb { 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> midHz { 1000.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> midDb { 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> airDb { 0.0f };

    double preparedSampleRate = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EqCore)
};
