#include "DelayCore.h"

#include <cmath>

void DelayCore::setParameters (std::atomic<float>* division, std::atomic<float>* feedbackAmount, std::atomic<float>* mixAmount,
                               std::atomic<float>* tone, std::atomic<float>* mod, std::atomic<float>* stack) noexcept
{
    divisionParam = division;
    feedbackParam = feedbackAmount;
    mixParam      = mixAmount;
    toneParam     = tone;
    modParam      = mod;
    stackParam    = stack;
}

int DelayCore::divisionIndex (float raw) noexcept
{
    return juce::jlimit (DelayDesign::divisionEighth,
                         DelayDesign::divisionQuarter,
                         juce::roundToInt (raw));
}

void DelayCore::prepare (double sampleRate, int samplesPerBlock, juce::uint32 numChannels, double primaryBpm, double dottedBpm)
{
    constexpr double smoothSeconds = 0.02;

    preparedSampleRate = sampleRate;
    maxDelaySamples = static_cast<float> (std::ceil (DelayDesign::maxDelaySeconds * sampleRate));
    jumpSamples = static_cast<float> (DelayDesign::jumpSeconds * sampleRate);
    const auto fadeSamples = juce::jmax (1.0, DelayDesign::crossfadeSeconds * sampleRate);
    fadeStep = static_cast<float> (1.0 / fadeSamples);

    const juce::dsp::ProcessSpec spec { sampleRate, static_cast<juce::uint32> (samplesPerBlock), numChannels };
    const auto maximum = static_cast<int> (maxDelaySamples) + 8;

    for (int tap = 0; tap < numTaps; ++tap)
    {
        delays[(size_t) tap].prepare (spec);
        delays[(size_t) tap].setMaximumDelayInSamples (maximum);

        highPass[(size_t) tap].setType (juce::dsp::StateVariableTPTFilterType::highpass);
        highPass[(size_t) tap].setResonance (DelayDesign::filterQ);
        highPass[(size_t) tap].setCutoffFrequency (DelayDesign::highPassHz);
        highPass[(size_t) tap].prepare (spec);

        lowPass[(size_t) tap].setType (juce::dsp::StateVariableTPTFilterType::lowpass);
        lowPass[(size_t) tap].setResonance (DelayDesign::filterQ);
        lowPass[(size_t) tap].prepare (spec);
    }

    feedback.reset (sampleRate, smoothSeconds);
    mix.reset (sampleRate, smoothSeconds);
    toneHz.reset (sampleRate, smoothSeconds);
    modDepth.reset (sampleRate, smoothSeconds);
    stackMix.reset (sampleRate, smoothSeconds);
    inputGain.reset (sampleRate, 0.015);

    feedback.setCurrentAndTargetValue (feedbackParam->load());
    mix.setCurrentAndTargetValue (mixParam->load());
    toneHz.setCurrentAndTargetValue (toneParam->load());
    modDepth.setCurrentAndTargetValue (modParam->load());
    stackMix.setCurrentAndTargetValue (stackParam->load() >= 0.5f ? 1.0f : 0.0f);
    inputGain.setCurrentAndTargetValue (1.0f);

    const auto stacked = stackParam->load() >= 0.5f;
    const auto primaryBeats = stacked ? 0.5f : DelayDesign::beatsForDivision (divisionIndex (divisionParam->load()));
    const auto primary = static_cast<float> (DelayDesign::delaySeconds (primaryBeats, primaryBpm) * sampleRate);
    const auto dotted = static_cast<float> (DelayDesign::delaySeconds (0.75f, dottedBpm) * sampleRate);
    settleClocks (primary, dotted);

    reset();
    settleClocks (primary, dotted);
}

void DelayCore::reset()
{
    for (auto& line : delays)
        line.reset();

    for (auto& filter : highPass)
        filter.reset();

    for (auto& filter : lowPass)
        filter.reset();

    lfoPhase = 0.0f;
    toneIsSmoothing = false;
}

void DelayCore::settleClocks (float primarySamples, float dottedSamples) noexcept
{
    const float bases[numTaps] = { primarySamples, dottedSamples };

    for (int tap = 0; tap < numTaps; ++tap)
    {
        auto& clock = clocks[(size_t) tap];
        clock.base = clock.from = clock.to = bases[tap];
        clock.fade = 1.0f;
        clock.fading = false;
    }
}

void DelayCore::advanceClock (TapClock& clock, float targetSamples) noexcept
{
    if (! clock.fading)
    {
        if (std::abs (targetSamples - clock.base) > jumpSamples)
        {
            clock.from = clock.base;
            clock.to = targetSamples;
            clock.fade = 0.0f;
            clock.fading = true;
        }
        else
        {
            clock.base = clock.from = clock.to = targetSamples;
        }

        return;
    }

    clock.to = targetSamples;
    clock.fade += fadeStep;

    if (clock.fade >= 1.0f)
    {
        clock.fade = 1.0f;
        clock.base = clock.from = clock.to = targetSamples;
        clock.fading = false;
    }
}

float DelayCore::nextLfo() noexcept
{
    lfoPhase += DelayDesign::modRateHz / static_cast<float> (preparedSampleRate);

    if (lfoPhase >= 1.0f)
        lfoPhase -= 1.0f;

    const auto triangle = lfoPhase < 0.5f ? lfoPhase * 4.0f - 1.0f
                                          : 3.0f - lfoPhase * 4.0f;
    const auto depthSeconds = modDepth.getNextValue() * DelayDesign::modDepthSeconds;
    return triangle * static_cast<float> (depthSeconds * preparedSampleRate);
}

float DelayCore::clampDelay (float samples) const noexcept
{
    return juce::jlimit (1.0f, maxDelaySamples, samples);
}

void DelayCore::updateTargets (bool bypassing)
{
    feedback.setTargetValue (juce::jlimit (DelayDesign::minFeedback, DelayDesign::maxFeedback, feedbackParam->load()));
    mix.setTargetValue (juce::jlimit (0.0f, 1.0f, mixParam->load()));
    toneHz.setTargetValue (toneParam->load());
    modDepth.setTargetValue (juce::jlimit (0.0f, 1.0f, modParam->load()));
    stackMix.setTargetValue (stackParam->load() >= 0.5f ? 1.0f : 0.0f);
    inputGain.setTargetValue (bypassing ? 0.0f : 1.0f);
    toneIsSmoothing = toneHz.isSmoothing();
}

void DelayCore::process (juce::AudioBuffer<float>& buffer, double bpm)
{
    const auto numChannels = buffer.getNumChannels();
    const auto numSamples = buffer.getNumSamples();

    const auto stacked = stackParam->load() >= 0.5f;
    const auto primaryBeats = stacked ? 0.5f : DelayDesign::beatsForDivision (divisionIndex (divisionParam->load()));
    const auto primary = static_cast<float> (DelayDesign::delaySeconds (primaryBeats, bpm) * preparedSampleRate);
    const auto dotted = static_cast<float> (DelayDesign::delaySeconds (0.75f, bpm) * preparedSampleRate);
    const float targets[numTaps] = { primary, dotted };

    if (! toneIsSmoothing)
    {
        const auto cutoff = toneHz.getTargetValue();

        for (auto& filter : lowPass)
            filter.setCutoffFrequency (cutoff);
    }

    for (int index = 0; index < numSamples; ++index)
    {
        const auto lfo = nextLfo();
        const auto feedbackGain = juce::jlimit (DelayDesign::minFeedback, DelayDesign::maxFeedback, feedback.getNextValue());
        const auto wetGain = mix.getNextValue();
        const auto stack = stackMix.getNextValue();
        const auto drive = inputGain.getNextValue();

        if (toneIsSmoothing)
        {
            const auto cutoff = toneHz.getNextValue();

            for (auto& filter : lowPass)
                filter.setCutoffFrequency (cutoff);
        }

        for (int tap = 0; tap < numTaps; ++tap)
            advanceClock (clocks[(size_t) tap], targets[tap]);

        for (int channel = 0; channel < numChannels; ++channel)
        {
            const auto dry = buffer.getSample (channel, index);
            float voices[numTaps];

            for (int tap = 0; tap < numTaps; ++tap)
            {
                const auto& clock = clocks[(size_t) tap];
                const auto older = clampDelay (clock.from + lfo);
                const auto newer = clampDelay (clock.to + lfo);
                const auto fromSample = delays[(size_t) tap].popSample (channel, older, false);
                const auto toSample = delays[(size_t) tap].popSample (channel, newer, true);
                const auto delayed = clock.fading ? fromSample + (toSample - fromSample) * clock.fade
                                                  : fromSample;
                const auto filtered = lowPass[(size_t) tap].processSample (channel,
                                                                           highPass[(size_t) tap].processSample (channel, delayed));
                voices[tap] = filtered;
                delays[(size_t) tap].pushSample (channel, dry * drive + DelayDesign::softLimit (filtered * feedbackGain));
            }

            const auto lean = channel == 0 ? DelayDesign::stackLean : 1.0f - DelayDesign::stackLean;
            const auto stackedWet = lean * voices[0] + (1.0f - lean) * voices[1];
            const auto wet = voices[0] + (stackedWet - voices[0]) * stack;
            buffer.setSample (channel, index, dry + wet * wetGain);
        }
    }
}
