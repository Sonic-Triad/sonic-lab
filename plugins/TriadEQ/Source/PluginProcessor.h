#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <triad_shared/triad_shared.h>

class EqAudioProcessor final : public juce::AudioProcessor
{
public:
    EqAudioProcessor();
    ~EqAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    // Dry input and final output, read by the editor's spectrum analyzer
    SpectrumTap inputTap, outputTap;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    void updateParameters();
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

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EqAudioProcessor)
};
