#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <triad_shared/triad_shared.h>

#include "DelayDesign.h"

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
    static constexpr int numTaps = 2;

    using DelayLine = juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Lagrange3rd>;

    struct TapClock
    {
        float base = 0.0f;
        float from = 0.0f;
        float to   = 0.0f;
        float fade = 1.0f;
        bool fading = false;
    };

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    void render (juce::AudioBuffer<float>& buffer, bool bypassing);
    void updateTargets (bool bypassing);
    double readBpm() const noexcept;
    void settleClocks (float primarySamples, float dottedSamples) noexcept;
    void advanceClock (TapClock& clock, float targetSamples) noexcept;
    float nextLfo() noexcept;
    float clampDelay (float samples) const noexcept;

    std::atomic<float>* divisionParam = nullptr;
    std::atomic<float>* feedbackParam = nullptr;
    std::atomic<float>* mixParam      = nullptr;
    std::atomic<float>* toneParam     = nullptr;
    std::atomic<float>* modParam      = nullptr;
    std::atomic<float>* stackParam    = nullptr;
    std::atomic<float>* syncParam     = nullptr;

    std::atomic<float> tappedBpm { static_cast<float> (DelayDesign::fallbackBpm) };
    mutable std::atomic<float> appliedBpm { static_cast<float> (DelayDesign::fallbackBpm) };

    std::array<DelayLine, numTaps> delays;
    std::array<juce::dsp::StateVariableTPTFilter<float>, numTaps> highPass;
    std::array<juce::dsp::StateVariableTPTFilter<float>, numTaps> lowPass;
    std::array<TapClock, numTaps> clocks;

    juce::SmoothedValue<float> feedback { DelayDesign::defaultFeedback };
    juce::SmoothedValue<float> mix      { DelayDesign::defaultMix };
    juce::SmoothedValue<float> toneHz   { DelayDesign::defaultToneHz };
    juce::SmoothedValue<float> modDepth { DelayDesign::defaultMod };
    juce::SmoothedValue<float> stackMix { 0.0f };
    juce::SmoothedValue<float> inputGain { 1.0f };

    double preparedSampleRate = 48000.0;
    float maxDelaySamples = 2.0f;
    float jumpSamples = 1.0f;
    float fadeStep = 1.0f;
    float lfoPhase = 0.0f;
    bool toneIsSmoothing = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DelayAudioProcessor)
};
