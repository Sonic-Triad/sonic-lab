#pragma once

#include "DelayDesign.h"

#include <array>
#include <atomic>

#include <juce_dsp/juce_dsp.h>

// Host-synced guitar delay. BPM is supplied by the wrapper, which owns the playhead.
class DelayCore
{
public:
    DelayCore() = default;

    void setParameters (std::atomic<float>* division, std::atomic<float>* feedbackAmount, std::atomic<float>* mixAmount,
                        std::atomic<float>* tone, std::atomic<float>* mod, std::atomic<float>* stack) noexcept;

    // primaryBpm sizes the main tap. dottedBpm sizes the stacked dotted-eighth tap.
    // The wrapper reads the playhead once for each, in that order.
    void prepare (double sampleRate, int samplesPerBlock, juce::uint32 numChannels, double primaryBpm, double dottedBpm);
    void reset();

    void updateTargets (bool bypassing);
    void process (juce::AudioBuffer<float>& buffer, double bpm);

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

    static int divisionIndex (float raw) noexcept;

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

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DelayCore)
};
