#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <triad_shared/triad_shared.h>

#include "CompDesign.h"

class CompAudioProcessor final : public juce::AudioProcessor
{
public:
    CompAudioProcessor();
    ~CompAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    using AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.5; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    SpectrumTap inputTap, outputTap;
    GainReductionTap gainReductionTap;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    void updateParameters();
    void clearDynamics() noexcept;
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

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CompAudioProcessor)
};
