#include "PluginProcessor.h"
#include "PluginEditor.h"

CompAudioProcessor::CompAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", createParameterLayout())
{
    modeParam    = apvts.getRawParameterValue (CompDesign::modeId);
    squeezeParam = apvts.getRawParameterValue (CompDesign::squeezeId);
    blendParam   = apvts.getRawParameterValue (CompDesign::blendId);
    levelParam   = apvts.getRawParameterValue (CompDesign::levelId);
}

juce::AudioProcessorValueTreeState::ParameterLayout CompAudioProcessor::createParameterLayout()
{
    using namespace juce;

    auto percent = AudioParameterFloatAttributes()
                       .withLabel ("%")
                       .withStringFromValueFunction ([] (float value, int) { return String (roundToInt (value * 100.0f)); });

    auto decibels = AudioParameterFloatAttributes()
                        .withLabel ("dB")
                        .withStringFromValueFunction ([] (float value, int) { return String (value, 1); });

    return {
        std::make_unique<AudioParameterChoice> (ParameterID { CompDesign::modeId, 1 }, "Mode",
                                                StringArray { "Strum", "Sustain" }, 0),
        std::make_unique<AudioParameterFloat> (ParameterID { CompDesign::squeezeId, 1 }, "Squeeze",
                                               NormalisableRange<float> (0.0f, 1.0f), CompDesign::defaultSqueeze, percent),
        std::make_unique<AudioParameterFloat> (ParameterID { CompDesign::blendId, 1 }, "Blend",
                                               NormalisableRange<float> (0.0f, 1.0f), CompDesign::defaultBlend, percent),
        std::make_unique<AudioParameterFloat> (ParameterID { CompDesign::levelId, 1 }, "Level",
                                               NormalisableRange<float> (CompDesign::minLevelDb, CompDesign::maxLevelDb),
                                               CompDesign::defaultLevelDb, decibels)
    };
}

void CompAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    preparedSampleRate = sampleRate;

    const auto numChannels = static_cast<juce::uint32> (juce::jmax (getTotalNumInputChannels(), getTotalNumOutputChannels(), 1));
    const juce::dsp::ProcessSpec spec { sampleRate, static_cast<juce::uint32> (samplesPerBlock), numChannels };

    sidechain.setType (juce::dsp::StateVariableTPTFilterType::highpass);
    sidechain.setResonance (0.7071067811865476f);
    sidechain.prepare (spec);

    modeMix.reset (sampleRate, CompDesign::smoothSeconds);
    squeeze.reset (sampleRate, CompDesign::smoothSeconds);
    blend.reset (sampleRate, CompDesign::smoothSeconds);
    levelDb.reset (sampleRate, CompDesign::smoothSeconds);

    modeMix.setCurrentAndTargetValue (modeParam->load());
    squeeze.setCurrentAndTargetValue (squeezeParam->load());
    blend.setCurrentAndTargetValue (blendParam->load());
    levelDb.setCurrentAndTargetValue (levelParam->load());

    releaseMs = CompDesign::settingsFor (modeMix.getCurrentValue()).releaseSlowMs;
    appliedCutoffHz = -1.0f;

    updateParameters();
    reset();
}

void CompAudioProcessor::releaseResources()
{
    reset();
}

bool CompAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();

    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    return out == layouts.getMainInputChannelSet();
}

void CompAudioProcessor::updateParameters()
{
    modeMix.setTargetValue (modeParam->load());
    squeeze.setTargetValue (squeezeParam->load());
    blend.setTargetValue (blendParam->load());
    levelDb.setTargetValue (levelParam->load());
}

void CompAudioProcessor::clearDynamics() noexcept
{
    envelopeDb = 0.0f;
    peakDb = CompDesign::detectorFloorDb;
    power = 0.0f;
    sidechain.reset();
}

float CompAudioProcessor::advanceEnvelope (float meanSquare, const CompDesign::ModeSettings& settings, const CompDesign::SqueezeLaw& law) noexcept
{
    const auto rmsAlpha = CompDesign::onePoleAlpha (preparedSampleRate, settings.rmsMs);
    power += rmsAlpha * (meanSquare - power);
    power = juce::jmax (0.0f, power);

    const auto detectorDb = juce::Decibels::gainToDecibels (std::sqrt (power), CompDesign::detectorFloorDb);
    const auto peakAlpha = CompDesign::onePoleAlpha (preparedSampleRate, CompDesign::peakHoldMs);

    if (detectorDb >= peakDb)
        peakDb = detectorDb;
    else
        peakDb += peakAlpha * (detectorDb - peakDb);

    const auto dip = juce::jmax (0.0f, peakDb - detectorDb);
    const auto dipMix = juce::jlimit (0.0f, 1.0f, dip / CompDesign::dipForFastReleaseDb);
    const auto releaseTarget = juce::jmap (dipMix, settings.releaseSlowMs, settings.releaseFastMs);
    const auto releaseFollow = CompDesign::onePoleAlpha (preparedSampleRate, CompDesign::releaseSmoothMs);

    releaseMs += releaseFollow * (releaseTarget - releaseMs);
    releaseMs = juce::jmax (CompDesign::minReleaseMs, releaseMs);

    const auto targetDb = CompDesign::softKneeGainDb (detectorDb, law.thresholdDb, law.ratio, settings.kneeDb);
    const auto follow = CompDesign::onePoleAlpha (preparedSampleRate,
                                                  targetDb < envelopeDb ? settings.attackMs : releaseMs);

    envelopeDb += follow * (targetDb - envelopeDb);
    envelopeDb = juce::jmin (0.0f, envelopeDb);
    return envelopeDb;
}

void CompAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    for (auto i = getTotalNumInputChannels(); i < getTotalNumOutputChannels(); ++i)
        buffer.clear (i, 0, buffer.getNumSamples());

    updateParameters();

    // No lookahead and no oversampling, so the reported latency stays 0.
    juce::dsp::AudioBlock<float> block (buffer);
    inputTap.push (block);

    const auto numChannels = juce::jmin (buffer.getNumChannels(), 2);
    const auto numSamples = buffer.getNumSamples();

    float* channels[2] = { nullptr, nullptr };

    for (int channel = 0; channel < numChannels; ++channel)
        channels[channel] = buffer.getWritePointer (channel);

    for (int sample = 0; sample < numSamples; ++sample)
    {
        const auto modeNow = modeMix.getNextValue();
        const auto squeezeNow = squeeze.getNextValue();
        const auto blendNow = blend.getNextValue();
        const auto levelNow = levelDb.getNextValue();

        const auto settings = CompDesign::settingsFor (modeNow);
        const auto law = CompDesign::squeezeLaw (squeezeNow);
        const auto makeup = CompDesign::makeupDbFor (law.thresholdDb, law.ratio, settings.kneeDb);
        const auto cutoff = CompDesign::clampFrequency (preparedSampleRate, settings.hpfHz);

        if (std::abs (cutoff - appliedCutoffHz) > 0.01f)
        {
            sidechain.setCutoffFrequency (cutoff);
            appliedCutoffHz = cutoff;
        }

        float dry[2] = { 0.0f, 0.0f };
        float sumSquares = 0.0f;

        for (int channel = 0; channel < numChannels; ++channel)
        {
            dry[channel] = channels[channel][sample];
            const auto side = sidechain.processSample (channel, dry[channel]);
            sumSquares += side * side;
        }

        const auto meanSquare = numChannels > 0 ? sumSquares / static_cast<float> (numChannels) : 0.0f;
        const auto reductionDb = advanceEnvelope (meanSquare, settings, law);
        const auto compGain = juce::Decibels::decibelsToGain (reductionDb + makeup);
        const auto levelGain = juce::Decibels::decibelsToGain (levelNow);

        for (int channel = 0; channel < numChannels; ++channel)
        {
            const auto wet = dry[channel] * compGain;
            const auto mixed = dry[channel] * (1.0f - blendNow) + wet * blendNow;
            channels[channel][sample] = CompDesign::applyCeiling (mixed * levelGain);
        }
    }

    sidechain.snapToZero();
    outputTap.push (block);
    gainReductionTap.pushDb (envelopeDb);
}

void CompAudioProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    for (auto i = getTotalNumInputChannels(); i < getTotalNumOutputChannels(); ++i)
        buffer.clear (i, 0, buffer.getNumSamples());

    juce::dsp::AudioBlock<float> block (buffer);
    inputTap.push (block);
    outputTap.push (block);

    clearDynamics();
    gainReductionTap.pushDb (0.0f);
}

void CompAudioProcessor::reset()
{
    appliedCutoffHz = -1.0f;
    clearDynamics();
    gainReductionTap.reset();
}

juce::AudioProcessorEditor* CompAudioProcessor::createEditor()
{
    return new CompAudioProcessorEditor (*this);
}

void CompAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void CompAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new CompAudioProcessor();
}
