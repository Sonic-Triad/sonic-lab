#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <atomic>

static_assert (std::atomic<float>::is_always_lock_free,
               "tapped BPM is read on the audio thread");

namespace
{
    constexpr double smoothSeconds = 0.02;

    bool treeHasParameter (const juce::ValueTree& tree, const char* id)
    {
        for (const auto& child : tree)
            if (child.getProperty ("id").toString() == id)
                return true;

        return false;
    }

    int divisionIndex (float raw) noexcept
    {
        return juce::jlimit (DelayDesign::divisionEighth,
                             DelayDesign::divisionQuarter,
                             juce::roundToInt (raw));
    }
}

DelayAudioProcessor::DelayAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", createParameterLayout())
{
    divisionParam = apvts.getRawParameterValue (DelayDesign::divisionId);
    feedbackParam = apvts.getRawParameterValue (DelayDesign::feedbackId);
    mixParam      = apvts.getRawParameterValue (DelayDesign::mixId);
    toneParam     = apvts.getRawParameterValue (DelayDesign::toneId);
    modParam      = apvts.getRawParameterValue (DelayDesign::modId);
    stackParam    = apvts.getRawParameterValue (DelayDesign::stackId);
    syncParam     = apvts.getRawParameterValue (DelayDesign::syncId);
}

juce::AudioProcessorValueTreeState::ParameterLayout DelayAudioProcessor::createParameterLayout()
{
    using namespace juce;

    auto percent = AudioParameterFloatAttributes()
                       .withLabel ("%")
                       .withStringFromValueFunction ([] (float value, int)
                                                     {
                                                         return String (roundToInt (value * 100.0f));
                                                     });

    auto hertz = AudioParameterFloatAttributes()
                     .withLabel ("Hz")
                     .withStringFromValueFunction ([] (float value, int)
                                                   {
                                                       return String (roundToInt (value));
                                                   });

    auto coefficient = AudioParameterFloatAttributes()
                           .withStringFromValueFunction ([] (float value, int)
                                                         {
                                                             return String (value, 2);
                                                         });

    return {
        std::make_unique<AudioParameterChoice> (ParameterID { DelayDesign::divisionId, 1 }, "Division",
                                                StringArray { "1/8", "Dotted 1/8", "1/4" },
                                                DelayDesign::defaultDivision),
        std::make_unique<AudioParameterFloat> (ParameterID { DelayDesign::feedbackId, 1 }, "Feedback",
                                               NormalisableRange<float> (DelayDesign::minFeedback, DelayDesign::maxFeedback),
                                               DelayDesign::defaultFeedback, coefficient),
        std::make_unique<AudioParameterFloat> (ParameterID { DelayDesign::mixId, 1 }, "Mix",
                                               NormalisableRange<float> (0.0f, 1.0f),
                                               DelayDesign::defaultMix, percent),
        std::make_unique<AudioParameterFloat> (ParameterID { DelayDesign::toneId, 1 }, "Tone",
                                               DelayDesign::toneRange(),
                                               DelayDesign::defaultToneHz, hertz),
        std::make_unique<AudioParameterFloat> (ParameterID { DelayDesign::modId, 1 }, "Modulation",
                                               NormalisableRange<float> (0.0f, 1.0f),
                                               DelayDesign::defaultMod, percent),
        std::make_unique<AudioParameterBool> (ParameterID { DelayDesign::stackId, 1 }, "Stack", false),
        std::make_unique<AudioParameterBool> (ParameterID { DelayDesign::syncId, 1 }, "Sync", true,
                                              AudioParameterBoolAttributes().withAutomatable (false))
    };
}

void DelayAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    preparedSampleRate = sampleRate;
    maxDelaySamples = static_cast<float> (std::ceil (DelayDesign::maxDelaySeconds * sampleRate));
    jumpSamples = static_cast<float> (DelayDesign::jumpSeconds * sampleRate);
    const auto fadeSamples = juce::jmax (1.0, DelayDesign::crossfadeSeconds * sampleRate);
    fadeStep = static_cast<float> (1.0 / fadeSamples);

    const auto numChannels = static_cast<juce::uint32> (juce::jmax (getTotalNumInputChannels(), getTotalNumOutputChannels()));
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
    const auto primary = static_cast<float> (DelayDesign::delaySeconds (primaryBeats, readBpm()) * sampleRate);
    const auto dotted = static_cast<float> (DelayDesign::delaySeconds (0.75f, readBpm()) * sampleRate);
    settleClocks (primary, dotted);

    setLatencySamples (0);
    reset();
    settleClocks (primary, dotted);
}

void DelayAudioProcessor::releaseResources()
{
}

void DelayAudioProcessor::reset()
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

bool DelayAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& output = layouts.getMainOutputChannelSet();

    if (output != juce::AudioChannelSet::mono() && output != juce::AudioChannelSet::stereo())
        return false;

    return output == layouts.getMainInputChannelSet();
}

double DelayAudioProcessor::readBpm() const noexcept
{
    double bpm = DelayDesign::fallbackBpm;

    if (syncParam->load (std::memory_order_relaxed) < 0.5f)
        bpm = static_cast<double> (tappedBpm.load (std::memory_order_relaxed));
    else if (auto* head = getPlayHead())
        if (const auto position = head->getPosition())
            if (const auto hostBpm = position->getBpm())
                bpm = *hostBpm;

    bpm = DelayDesign::clampBpm (bpm);
    appliedBpm.store (static_cast<float> (bpm), std::memory_order_relaxed);
    return bpm;
}

void DelayAudioProcessor::setTappedBpm (float bpm) noexcept
{
    tappedBpm.store (static_cast<float> (DelayDesign::clampBpm (bpm)), std::memory_order_relaxed);
}

float DelayAudioProcessor::getAppliedBpm() const noexcept
{
    return appliedBpm.load (std::memory_order_relaxed);
}

void DelayAudioProcessor::settleClocks (float primarySamples, float dottedSamples) noexcept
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

void DelayAudioProcessor::advanceClock (TapClock& clock, float targetSamples) noexcept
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

float DelayAudioProcessor::nextLfo() noexcept
{
    lfoPhase += DelayDesign::modRateHz / static_cast<float> (preparedSampleRate);

    if (lfoPhase >= 1.0f)
        lfoPhase -= 1.0f;

    const auto triangle = lfoPhase < 0.5f ? lfoPhase * 4.0f - 1.0f
                                          : 3.0f - lfoPhase * 4.0f;
    const auto depthSeconds = modDepth.getNextValue() * DelayDesign::modDepthSeconds;
    return triangle * static_cast<float> (depthSeconds * preparedSampleRate);
}

float DelayAudioProcessor::clampDelay (float samples) const noexcept
{
    return juce::jlimit (1.0f, maxDelaySamples, samples);
}

void DelayAudioProcessor::updateTargets (bool bypassing)
{
    feedback.setTargetValue (juce::jlimit (DelayDesign::minFeedback, DelayDesign::maxFeedback, feedbackParam->load()));
    mix.setTargetValue (juce::jlimit (0.0f, 1.0f, mixParam->load()));
    toneHz.setTargetValue (toneParam->load());
    modDepth.setTargetValue (juce::jlimit (0.0f, 1.0f, modParam->load()));
    stackMix.setTargetValue (stackParam->load() >= 0.5f ? 1.0f : 0.0f);
    inputGain.setTargetValue (bypassing ? 0.0f : 1.0f);
    toneIsSmoothing = toneHz.isSmoothing();
}

void DelayAudioProcessor::render (juce::AudioBuffer<float>& buffer, bool bypassing)
{
    juce::ScopedNoDenormals noDenormals;

    const auto numChannels = buffer.getNumChannels();
    const auto numSamples = buffer.getNumSamples();

    for (int channel = getTotalNumInputChannels(); channel < getTotalNumOutputChannels(); ++channel)
        buffer.clear (channel, 0, numSamples);

    juce::dsp::AudioBlock<float> block (buffer);
    inputTap.push (block);
    updateTargets (bypassing);

    const auto bpm = readBpm();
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

    outputTap.push (block);
}

void DelayAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    render (buffer, false);
}

void DelayAudioProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    render (buffer, true);
}

juce::AudioProcessorEditor* DelayAudioProcessor::createEditor()
{
    return new DelayAudioProcessorEditor (*this);
}

void DelayAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty (DelayDesign::tappedBpmProperty,
                       tappedBpm.load (std::memory_order_relaxed),
                       nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void DelayAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            const auto stored = static_cast<double> (tree.getProperty (DelayDesign::tappedBpmProperty,
                                                                       DelayDesign::fallbackBpm));
            tappedBpm.store (static_cast<float> (DelayDesign::clampBpm (stored)), std::memory_order_relaxed);

            // Presets saved before Sync have no PARAM child. Force Host so they stay on the playhead.
            const auto hasSync = treeHasParameter (tree, DelayDesign::syncId);
            apvts.replaceState (tree);

            if (! hasSync)
                if (auto* parameter = apvts.getParameter (DelayDesign::syncId))
                    parameter->setValueNotifyingHost (1.0f);
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DelayAudioProcessor();
}
