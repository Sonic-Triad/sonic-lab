#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <triad_dsp/CompCore.h>
#include <triad_dsp/DelayCore.h>
#include <triad_dsp/EqCore.h>
#include <triad_dsp/OverdriveCore.h>
#include <triad_shared/triad_shared.h>

// Prefixed parameter ids for the fixed Overdrive > EQ > Comp > Delay chain.
namespace RigIds
{
    inline constexpr const char* odDrive  = "od_drive";
    inline constexpr const char* odTone   = "od_tone";
    inline constexpr const char* odLevel  = "od_level";
    inline constexpr const char* odBypass = "od_bypass";

    inline constexpr const char* eqLowCut  = "eq_lowCut";
    inline constexpr const char* eqBody    = "eq_body";
    inline constexpr const char* eqMidFreq = "eq_midFreq";
    inline constexpr const char* eqMidGain = "eq_midGain";
    inline constexpr const char* eqAir     = "eq_air";
    inline constexpr const char* eqLevel   = "eq_level";
    inline constexpr const char* eqBypass  = "eq_bypass";

    inline constexpr const char* compMode    = "comp_mode";
    inline constexpr const char* compSqueeze = "comp_squeeze";
    inline constexpr const char* compBlend   = "comp_blend";
    inline constexpr const char* compLevel   = "comp_level";
    inline constexpr const char* compBypass  = "comp_bypass";

    inline constexpr const char* dlyDivision = "dly_division";
    inline constexpr const char* dlyFeedback = "dly_feedback";
    inline constexpr const char* dlyMix      = "dly_mix";
    inline constexpr const char* dlyTone     = "dly_tone";
    inline constexpr const char* dlyMod      = "dly_mod";
    inline constexpr const char* dlyStack    = "dly_stack";
    inline constexpr const char* dlySync     = "dly_sync";
    inline constexpr const char* dlyBypass   = "dly_bypass";

    // Non-automatable. 0 Overdrive > EQ > Comp > Delay,
    // 1 Comp > Overdrive > EQ > Delay, 2 Overdrive > Comp > EQ > Delay.
    // Delay stays last. Missing from a saved state means 0.
    inline constexpr const char* rigOrder = "rig_order";
    inline constexpr int orderDefault     = 0;
    inline constexpr int orderCompFirst   = 1;
    inline constexpr int orderEqAfterComp = 2;

    // Not a parameter. Stored on the plugin state tree, same role as Delay's tappedBpm.
    inline constexpr const char* tappedBpmProperty = "dly_tappedBpm";
}

class RigAudioProcessor final : public juce::AudioProcessor
{
public:
    RigAudioProcessor();
    ~RigAudioProcessor() override = default;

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

    // Lock-free stereo output peaks, after the whole chain. The UI exchanges
    // each peak back to zero. Clip stays set until the meter is clicked.
    float takeOutputPeak (int channel) noexcept;
    bool isOutputClipping() const noexcept;
    void resetOutputClip() noexcept;

    juce::AudioProcessorValueTreeState apvts;

    SpectrumTap inputTap, outputTap;
    GainReductionTap gainReductionTap;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    void render (juce::AudioBuffer<float>& buffer, bool hostBypass);
    void runOverdrive (juce::AudioBuffer<float>& buffer, juce::dsp::AudioBlock<float>& block);
    void runEq (juce::AudioBuffer<float>& buffer, juce::dsp::AudioBlock<float>& block);
    void runComp (juce::AudioBuffer<float>& buffer);
    void applyOrderGain (juce::AudioBuffer<float>& buffer);
    void publishOutputPeaks (const juce::AudioBuffer<float>& buffer) noexcept;
    void commitOrderChange();
    int readOrder() const noexcept;
    double readBpm() const noexcept;
    void alignInput (const juce::AudioBuffer<float>& input, juce::AudioBuffer<float>& delayed);
    static void applyBypassMix (juce::AudioBuffer<float>& wet, const juce::AudioBuffer<float>& dry,
                                juce::SmoothedValue<float>& bypassMix);
    static bool fullyBypassed (const juce::SmoothedValue<float>& bypassMix) noexcept;

    std::atomic<float>* syncParam = nullptr;
    std::atomic<float>* odBypassParam = nullptr;
    std::atomic<float>* eqBypassParam = nullptr;
    std::atomic<float>* compBypassParam = nullptr;
    std::atomic<float>* dlyBypassParam = nullptr;
    std::atomic<float>* orderParam = nullptr;

    int appliedOrder = RigIds::orderDefault;

    std::atomic<float> tappedBpm { static_cast<float> (DelayDesign::fallbackBpm) };
    mutable std::atomic<float> appliedBpm { static_cast<float> (DelayDesign::fallbackBpm) };
    std::atomic<float> outputPeak[2] { 0.0f, 0.0f };
    std::atomic<bool> outputClip { false };

    OverdriveCore overdrive;
    EqCore eq;
    CompCore comp;
    DelayCore delay;

    // Dry path delayed by the oversampler latency so bypass stays time-aligned.
    juce::AudioBuffer<float> latencyLine;
    juce::AudioBuffer<float> alignedDry;
    juce::AudioBuffer<float> eqInput;
    juce::AudioBuffer<float> compInput;
    int latencyWrite = 0;
    int latencySamples = 0;

    juce::SmoothedValue<float> odBypassMix { 0.0f };
    juce::SmoothedValue<float> eqBypassMix { 0.0f };
    juce::SmoothedValue<float> compBypassMix { 0.0f };
    juce::SmoothedValue<float> orderGain { 1.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RigAudioProcessor)
};
