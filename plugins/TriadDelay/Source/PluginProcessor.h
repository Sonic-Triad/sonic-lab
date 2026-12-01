#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <triad_dsp/DelayCore.h>
#include <triad_shared/triad_shared.h>

class DelayAudioProcessor final : public juce::AudioProcessor
{
public:
    DelayAudioProcessor();
    ~DelayAudioProcessor() override = default;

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
    double getTailLengthSeconds() const override { return DelayDesign::tailSeconds; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // Message thread only. The audio thread reads the atomic from readBpm().
    void setTappedBpm (float bpm) noexcept;
    float getAppliedBpm() const noexcept;

    juce::AudioProcessorValueTreeState apvts;

    SpectrumTap inputTap, outputTap;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    void render (juce::AudioBuffer<float>& buffer, bool bypassing);
    double readBpm() const noexcept;

    std::atomic<float>* syncParam = nullptr;

    std::atomic<float> tappedBpm { static_cast<float> (DelayDesign::fallbackBpm) };
    mutable std::atomic<float> appliedBpm { static_cast<float> (DelayDesign::fallbackBpm) };

    DelayCore core;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DelayAudioProcessor)
};
