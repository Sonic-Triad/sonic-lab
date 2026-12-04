#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <atomic>

static_assert (std::atomic<float>::is_always_lock_free,
               "tapped BPM is read on the audio thread");

namespace
{
    constexpr double bypassFadeSeconds = 0.02;

    bool treeHasParameter (const juce::ValueTree& tree, const char* id)
    {
        for (const auto& child : tree)
            if (child.getProperty ("id").toString() == id)
                return true;

        return false;
    }

    bool engaged (const std::atomic<float>* param) noexcept
    {
        return param == nullptr || param->load() < 0.5f;
    }
}

RigAudioProcessor::RigAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", createParameterLayout())
{
    overdrive.setParameters (apvts.getRawParameterValue (RigIds::odDrive),
                             apvts.getRawParameterValue (RigIds::odTone),
                             apvts.getRawParameterValue (RigIds::odLevel));
    eq.setParameters (apvts.getRawParameterValue (RigIds::eqLowCut),
                      apvts.getRawParameterValue (RigIds::eqBody),
                      apvts.getRawParameterValue (RigIds::eqMidFreq),
                      apvts.getRawParameterValue (RigIds::eqMidGain),
                      apvts.getRawParameterValue (RigIds::eqAir),
                      apvts.getRawParameterValue (RigIds::eqLevel));
    comp.setParameters (apvts.getRawParameterValue (RigIds::compMode),
                        apvts.getRawParameterValue (RigIds::compSqueeze),
                        apvts.getRawParameterValue (RigIds::compBlend),
                        apvts.getRawParameterValue (RigIds::compLevel));
    delay.setParameters (apvts.getRawParameterValue (RigIds::dlyDivision),
                         apvts.getRawParameterValue (RigIds::dlyFeedback),
                         apvts.getRawParameterValue (RigIds::dlyMix),
                         apvts.getRawParameterValue (RigIds::dlyTone),
                         apvts.getRawParameterValue (RigIds::dlyMod),
                         apvts.getRawParameterValue (RigIds::dlyStack));

    syncParam       = apvts.getRawParameterValue (RigIds::dlySync);
    odBypassParam   = apvts.getRawParameterValue (RigIds::odBypass);
    eqBypassParam   = apvts.getRawParameterValue (RigIds::eqBypass);
    compBypassParam = apvts.getRawParameterValue (RigIds::compBypass);
    dlyBypassParam  = apvts.getRawParameterValue (RigIds::dlyBypass);
    orderParam      = apvts.getRawParameterValue (RigIds::rigOrder);
}

juce::AudioProcessorValueTreeState::ParameterLayout RigAudioProcessor::createParameterLayout()
{
    using namespace juce;

    auto percent = AudioParameterFloatAttributes()
                       .withLabel ("%")
                       .withStringFromValueFunction ([] (float value, int) { return String (roundToInt (value * 100.0f)); });

    auto decibels = AudioParameterFloatAttributes()
                        .withLabel ("dB")
                        .withStringFromValueFunction ([] (float value, int) { return String (value, 1); });

    auto hertz = AudioParameterFloatAttributes()
                     .withLabel ("Hz")
                     .withStringFromValueFunction ([] (float value, int) { return String (roundToInt (value)); });

    auto coefficient = AudioParameterFloatAttributes()
                           .withStringFromValueFunction ([] (float value, int) { return String (value, 2); });

    auto gain = NormalisableRange<float> (EqDesign::minGainDb, EqDesign::maxGainDb);

    return {
        std::make_unique<AudioParameterFloat> (ParameterID { RigIds::odDrive, 1 }, "OD Drive",
                                               NormalisableRange<float> (0.0f, 1.0f), 0.5f, percent),
        std::make_unique<AudioParameterFloat> (ParameterID { RigIds::odTone, 1 }, "OD Tone",
                                               NormalisableRange<float> (0.0f, 1.0f), 0.5f, percent),
        std::make_unique<AudioParameterFloat> (ParameterID { RigIds::odLevel, 1 }, "OD Level",
                                               NormalisableRange<float> (-24.0f, 12.0f), 0.0f, decibels),
        std::make_unique<AudioParameterBool> (ParameterID { RigIds::odBypass, 1 }, "OD Bypass", false),

        std::make_unique<AudioParameterFloat> (ParameterID { RigIds::eqLowCut, 1 }, "EQ Low Cut",
                                               EqDesign::hertzRange (EqDesign::minLowCutHz, EqDesign::maxLowCutHz),
                                               EqDesign::defaultLowCutHz, hertz),
        std::make_unique<AudioParameterFloat> (ParameterID { RigIds::eqBody, 1 }, "EQ Body",
                                               gain, 0.0f, decibels),
        std::make_unique<AudioParameterFloat> (ParameterID { RigIds::eqMidFreq, 1 }, "EQ Mid Freq",
                                               EqDesign::hertzRange (EqDesign::minMidHz, EqDesign::maxMidHz),
                                               EqDesign::defaultMidHz, hertz),
        std::make_unique<AudioParameterFloat> (ParameterID { RigIds::eqMidGain, 1 }, "EQ Mid",
                                               gain, 0.0f, decibels),
        std::make_unique<AudioParameterFloat> (ParameterID { RigIds::eqAir, 1 }, "EQ Air",
                                               gain, 0.0f, decibels),
        std::make_unique<AudioParameterFloat> (ParameterID { RigIds::eqLevel, 1 }, "EQ Level",
                                               gain, 0.0f, decibels),
        std::make_unique<AudioParameterBool> (ParameterID { RigIds::eqBypass, 1 }, "EQ Bypass", false),

        std::make_unique<AudioParameterChoice> (ParameterID { RigIds::compMode, 1 }, "Comp Mode",
                                                StringArray { "Strum", "Sustain" }, 0),
        std::make_unique<AudioParameterFloat> (ParameterID { RigIds::compSqueeze, 1 }, "Comp Squeeze",
                                               NormalisableRange<float> (0.0f, 1.0f), CompDesign::defaultSqueeze, percent),
        std::make_unique<AudioParameterFloat> (ParameterID { RigIds::compBlend, 1 }, "Comp Blend",
                                               NormalisableRange<float> (0.0f, 1.0f), CompDesign::defaultBlend, percent),
        std::make_unique<AudioParameterFloat> (ParameterID { RigIds::compLevel, 1 }, "Comp Level",
                                               NormalisableRange<float> (CompDesign::minLevelDb, CompDesign::maxLevelDb),
                                               CompDesign::defaultLevelDb, decibels),
        std::make_unique<AudioParameterBool> (ParameterID { RigIds::compBypass, 1 }, "Comp Bypass", false),

        std::make_unique<AudioParameterChoice> (ParameterID { RigIds::dlyDivision, 1 }, "Delay Division",
                                                StringArray { "1/8", "Dotted 1/8", "1/4" },
                                                DelayDesign::defaultDivision),
        std::make_unique<AudioParameterFloat> (ParameterID { RigIds::dlyFeedback, 1 }, "Delay Feedback",
                                               NormalisableRange<float> (DelayDesign::minFeedback, DelayDesign::maxFeedback),
                                               DelayDesign::defaultFeedback, coefficient),
        std::make_unique<AudioParameterFloat> (ParameterID { RigIds::dlyMix, 1 }, "Delay Mix",
                                               NormalisableRange<float> (0.0f, 1.0f),
                                               DelayDesign::defaultMix, percent),
        std::make_unique<AudioParameterFloat> (ParameterID { RigIds::dlyTone, 1 }, "Delay Tone",
                                               DelayDesign::toneRange(),
                                               DelayDesign::defaultToneHz, hertz),
        std::make_unique<AudioParameterFloat> (ParameterID { RigIds::dlyMod, 1 }, "Delay Modulation",
                                               NormalisableRange<float> (0.0f, 1.0f),
                                               DelayDesign::defaultMod, percent),
        std::make_unique<AudioParameterBool> (ParameterID { RigIds::dlyStack, 1 }, "Delay Stack", false),
        std::make_unique<AudioParameterBool> (ParameterID { RigIds::dlySync, 1 }, "Delay Sync", true,
                                              AudioParameterBoolAttributes().withAutomatable (false)),
        std::make_unique<AudioParameterBool> (ParameterID { RigIds::dlyBypass, 1 }, "Delay Bypass", false),
        std::make_unique<AudioParameterChoice> (ParameterID { RigIds::rigOrder, 1 }, "Chain Order",
                                                StringArray { "Overdrive > EQ > Comp > Delay",
                                                              "Comp > Overdrive > EQ > Delay",
                                                              "Overdrive > Comp > EQ > Delay" },
                                                RigIds::orderDefault,
                                                AudioParameterChoiceAttributes().withAutomatable (false))
    };
}

void RigAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const auto numChannels = static_cast<juce::uint32> (juce::jmax (getTotalNumInputChannels(), getTotalNumOutputChannels(), 1));

    overdrive.prepare (sampleRate, samplesPerBlock, numChannels);
    overdrive.reset();
    eq.prepare (sampleRate, samplesPerBlock, numChannels);
    eq.reset();
    comp.prepare (sampleRate, samplesPerBlock, numChannels);
    comp.reset();
    gainReductionTap.reset();

    const auto primaryBpm = readBpm();
    const auto dottedBpm = readBpm();
    delay.prepare (sampleRate, samplesPerBlock, numChannels, primaryBpm, dottedBpm);

    latencySamples = overdrive.getLatencySamples();
    setLatencySamples (latencySamples);
    latencyWrite = 0;

    const auto channels = static_cast<int> (numChannels);

    if (latencySamples > 0)
        latencyLine.setSize (channels, latencySamples, false, true, false);
    else
        latencyLine.setSize (0, 0);

    latencyLine.clear();
    alignedDry.setSize (channels, samplesPerBlock, false, true, false);
    eqInput.setSize (channels, samplesPerBlock, false, true, false);
    compInput.setSize (channels, samplesPerBlock, false, true, false);

    odBypassMix.reset (sampleRate, bypassFadeSeconds);
    eqBypassMix.reset (sampleRate, bypassFadeSeconds);
    compBypassMix.reset (sampleRate, bypassFadeSeconds);
    orderGain.reset (sampleRate, bypassFadeSeconds);
    odBypassMix.setCurrentAndTargetValue (engaged (odBypassParam) ? 0.0f : 1.0f);
    eqBypassMix.setCurrentAndTargetValue (engaged (eqBypassParam) ? 0.0f : 1.0f);
    compBypassMix.setCurrentAndTargetValue (engaged (compBypassParam) ? 0.0f : 1.0f);
    orderGain.setCurrentAndTargetValue (1.0f);
    appliedOrder = readOrder();
}

void RigAudioProcessor::releaseResources()
{
    overdrive.releaseResources();
}

void RigAudioProcessor::reset()
{
    overdrive.reset();
    eq.reset();
    comp.reset();
    gainReductionTap.reset();
    delay.reset();
    latencyLine.clear();
    latencyWrite = 0;
    odBypassMix.setCurrentAndTargetValue (odBypassMix.getTargetValue());
    eqBypassMix.setCurrentAndTargetValue (eqBypassMix.getTargetValue());
    compBypassMix.setCurrentAndTargetValue (compBypassMix.getTargetValue());
    appliedOrder = readOrder();
    orderGain.setCurrentAndTargetValue (1.0f);
    outputPeak[0].store (0.0f, std::memory_order_relaxed);
    outputPeak[1].store (0.0f, std::memory_order_relaxed);
    outputClip.store (false, std::memory_order_relaxed);
}

bool RigAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& output = layouts.getMainOutputChannelSet();

    if (output != juce::AudioChannelSet::mono() && output != juce::AudioChannelSet::stereo())
        return false;

    return output == layouts.getMainInputChannelSet();
}

double RigAudioProcessor::readBpm() const noexcept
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

void RigAudioProcessor::setTappedBpm (float bpm) noexcept
{
    tappedBpm.store (static_cast<float> (DelayDesign::clampBpm (bpm)), std::memory_order_relaxed);
}

float RigAudioProcessor::getAppliedBpm() const noexcept
{
    return appliedBpm.load (std::memory_order_relaxed);
}

float RigAudioProcessor::takeOutputPeak (int channel) noexcept
{
    const auto index = juce::jlimit (0, 1, channel);
    return outputPeak[index].exchange (0.0f, std::memory_order_relaxed);
}

bool RigAudioProcessor::isOutputClipping() const noexcept
{
    return outputClip.load (std::memory_order_relaxed);
}

void RigAudioProcessor::resetOutputClip() noexcept
{
    outputClip.store (false, std::memory_order_relaxed);
}

void RigAudioProcessor::publishOutputPeaks (const juce::AudioBuffer<float>& buffer) noexcept
{
    const auto numChannels = buffer.getNumChannels();
    const auto numSamples = buffer.getNumSamples();
    float peak[2] { 0.0f, 0.0f };
    auto clipped = false;

    for (int channel = 0; channel < juce::jmin (2, numChannels); ++channel)
    {
        const auto* samples = buffer.getReadPointer (channel);

        for (int index = 0; index < numSamples; ++index)
        {
            const auto magnitude = std::abs (samples[index]);
            peak[channel] = juce::jmax (peak[channel], magnitude);
            clipped = clipped || magnitude >= 1.0f;
        }
    }

    if (numChannels == 1)
        peak[1] = peak[0];

    for (int channel = 0; channel < 2; ++channel)
    {
        auto previous = outputPeak[channel].load (std::memory_order_relaxed);

        while (peak[channel] > previous
               && ! outputPeak[channel].compare_exchange_weak (previous, peak[channel], std::memory_order_relaxed))
        {
        }
    }

    if (clipped)
        outputClip.store (true, std::memory_order_relaxed);
}

void RigAudioProcessor::alignInput (const juce::AudioBuffer<float>& input, juce::AudioBuffer<float>& delayed)
{
    const auto numSamples = input.getNumSamples();
    const auto numChannels = juce::jmin (input.getNumChannels(), delayed.getNumChannels());

    if (latencySamples <= 0)
    {
        for (int channel = 0; channel < numChannels; ++channel)
            delayed.copyFrom (channel, 0, input, channel, 0, numSamples);

        return;
    }

    for (int index = 0; index < numSamples; ++index)
    {
        for (int channel = 0; channel < numChannels; ++channel)
        {
            delayed.setSample (channel, index, latencyLine.getSample (channel, latencyWrite));
            latencyLine.setSample (channel, latencyWrite, input.getSample (channel, index));
        }

        latencyWrite = (latencyWrite + 1) % latencySamples;
    }
}

void RigAudioProcessor::applyBypassMix (juce::AudioBuffer<float>& wet, const juce::AudioBuffer<float>& dry,
                                        juce::SmoothedValue<float>& bypassMix)
{
    const auto numSamples = wet.getNumSamples();
    const auto numChannels = juce::jmin (wet.getNumChannels(), dry.getNumChannels());

    for (int index = 0; index < numSamples; ++index)
    {
        const auto mix = bypassMix.getNextValue();

        if (mix <= 0.0f)
            continue;

        for (int channel = 0; channel < numChannels; ++channel)
        {
            const auto drySample = dry.getSample (channel, index);
            const auto wetSample = wet.getSample (channel, index);
            wet.setSample (channel, index, wetSample + (drySample - wetSample) * mix);
        }
    }
}

bool RigAudioProcessor::fullyBypassed (const juce::SmoothedValue<float>& bypassMix) noexcept
{
    return ! bypassMix.isSmoothing() && bypassMix.getCurrentValue() >= 0.999f;
}

int RigAudioProcessor::readOrder() const noexcept
{
    if (orderParam == nullptr)
        return RigIds::orderDefault;

    return juce::jlimit (RigIds::orderDefault, RigIds::orderEqAfterComp,
                         juce::roundToInt (orderParam->load()));
}

void RigAudioProcessor::runOverdrive (juce::AudioBuffer<float>& buffer, juce::dsp::AudioBlock<float>& block)
{
    alignInput (buffer, alignedDry);
    overdrive.updateParameters();
    overdrive.process (block);
    applyBypassMix (buffer, alignedDry, odBypassMix);
}

void RigAudioProcessor::runEq (juce::AudioBuffer<float>& buffer, juce::dsp::AudioBlock<float>& block)
{
    if (! fullyBypassed (eqBypassMix))
    {
        const auto numChannels = buffer.getNumChannels();
        const auto numSamples = buffer.getNumSamples();

        for (int channel = 0; channel < numChannels; ++channel)
            eqInput.copyFrom (channel, 0, buffer, channel, 0, numSamples);

        eq.updateParameters();
        eq.process (block);
        applyBypassMix (buffer, eqInput, eqBypassMix);
    }

    if (fullyBypassed (eqBypassMix))
        eq.reset();
}

void RigAudioProcessor::runComp (juce::AudioBuffer<float>& buffer)
{
    const auto numChannels = buffer.getNumChannels();
    const auto numSamples = buffer.getNumSamples();

    if (compInput.getNumChannels() < numChannels || compInput.getNumSamples() < numSamples)
        compInput.setSize (numChannels, numSamples, false, false, true);

    if (! fullyBypassed (compBypassMix))
    {
        for (int channel = 0; channel < numChannels; ++channel)
            compInput.copyFrom (channel, 0, buffer, channel, 0, numSamples);

        comp.updateParameters();
        comp.process (buffer);
        gainReductionTap.pushDb (comp.getEnvelopeDb());
        applyBypassMix (buffer, compInput, compBypassMix);
    }

    if (fullyBypassed (compBypassMix))
    {
        comp.clearDynamics();
        gainReductionTap.pushDb (0.0f);
    }
}

void RigAudioProcessor::applyOrderGain (juce::AudioBuffer<float>& buffer)
{
    const auto numSamples = buffer.getNumSamples();
    const auto numChannels = buffer.getNumChannels();

    for (int index = 0; index < numSamples; ++index)
    {
        const auto gain = orderGain.getNextValue();

        if (gain >= 0.999f)
            continue;

        for (int channel = 0; channel < numChannels; ++channel)
            buffer.setSample (channel, index, buffer.getSample (channel, index) * gain);
    }
}

void RigAudioProcessor::commitOrderChange()
{
    overdrive.reset();
    eq.reset();
    comp.reset();
    gainReductionTap.reset();
    delay.reset();
    latencyLine.clear();
    latencyWrite = 0;
    appliedOrder = readOrder();
    orderGain.setTargetValue (1.0f);
}

void RigAudioProcessor::render (juce::AudioBuffer<float>& buffer, bool hostBypass)
{
    juce::ScopedNoDenormals noDenormals;

    const auto numSamples = buffer.getNumSamples();
    const auto numChannels = buffer.getNumChannels();

    for (int channel = getTotalNumInputChannels(); channel < getTotalNumOutputChannels(); ++channel)
        buffer.clear (channel, 0, numSamples);

    if (alignedDry.getNumChannels() < numChannels || alignedDry.getNumSamples() < numSamples)
        alignedDry.setSize (numChannels, numSamples, false, false, true);

    if (eqInput.getNumChannels() < numChannels || eqInput.getNumSamples() < numSamples)
        eqInput.setSize (numChannels, numSamples, false, false, true);

    juce::dsp::AudioBlock<float> block (buffer);
    inputTap.push (block);

    if (hostBypass)
    {
        odBypassMix.setCurrentAndTargetValue (1.0f);
        eqBypassMix.setCurrentAndTargetValue (1.0f);
        compBypassMix.setCurrentAndTargetValue (1.0f);
        orderGain.setCurrentAndTargetValue (1.0f);
    }
    else
    {
        odBypassMix.setTargetValue (engaged (odBypassParam) ? 0.0f : 1.0f);
        eqBypassMix.setTargetValue (engaged (eqBypassParam) ? 0.0f : 1.0f);
        compBypassMix.setTargetValue (engaged (compBypassParam) ? 0.0f : 1.0f);

        if (readOrder() != appliedOrder)
            orderGain.setTargetValue (0.0f);
    }

    const auto compFirst = appliedOrder == RigIds::orderCompFirst;
    const auto eqAfterComp = appliedOrder == RigIds::orderEqAfterComp;

    if (compFirst)
        runComp (buffer);

    runOverdrive (buffer, block);

    if (eqAfterComp)
        runComp (buffer);

    runEq (buffer, block);

    if (! compFirst && ! eqAfterComp)
        runComp (buffer);

    const auto delayBypassed = hostBypass || ! engaged (dlyBypassParam);
    delay.updateTargets (delayBypassed);
    delay.process (buffer, readBpm());

    applyOrderGain (buffer);

    if (! hostBypass && readOrder() != appliedOrder && ! orderGain.isSmoothing() && orderGain.getCurrentValue() <= 0.001f)
        commitOrderChange();

    publishOutputPeaks (buffer);
    outputTap.push (block);
}

void RigAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    render (buffer, false);
}

void RigAudioProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    render (buffer, true);
}

juce::AudioProcessorEditor* RigAudioProcessor::createEditor()
{
    return new RigAudioProcessorEditor (*this);
}

void RigAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty (RigIds::tappedBpmProperty,
                       tappedBpm.load (std::memory_order_relaxed),
                       nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void RigAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            const auto stored = static_cast<double> (tree.getProperty (RigIds::tappedBpmProperty,
                                                                       DelayDesign::fallbackBpm));
            tappedBpm.store (static_cast<float> (DelayDesign::clampBpm (stored)), std::memory_order_relaxed);

            const auto hasSync = treeHasParameter (tree, RigIds::dlySync);
            const auto hasOrder = treeHasParameter (tree, RigIds::rigOrder);
            apvts.replaceState (tree);

            if (! hasSync)
                if (auto* parameter = apvts.getParameter (RigIds::dlySync))
                    parameter->setValueNotifyingHost (1.0f);

            if (! hasOrder)
                if (auto* parameter = apvts.getParameter (RigIds::rigOrder))
                    parameter->setValueNotifyingHost (0.0f);
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new RigAudioProcessor();
}
