#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <triad_dsp/CompCore.h>
#include <triad_shared/triad_shared.h>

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

    CompCore core;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CompAudioProcessor)
};
