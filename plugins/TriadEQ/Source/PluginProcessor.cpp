#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "EqDesign.h"

namespace
{
    constexpr double smoothSeconds = 0.05;

    juce::NormalisableRange<float> gainRange()
    {
        return { EqDesign::minGainDb, EqDesign::maxGainDb };
    }
}

EqAudioProcessor::EqAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", createParameterLayout())
{
    lowCutParam  = apvts.getRawParameterValue (EqDesign::lowCutId);
    bodyParam    = apvts.getRawParameterValue (EqDesign::bodyId);
    midFreqParam = apvts.getRawParameterValue (EqDesign::midFreqId);
    midGainParam = apvts.getRawParameterValue (EqDesign::midGainId);
    airParam     = apvts.getRawParameterValue (EqDesign::airId);
    levelParam   = apvts.getRawParameterValue (EqDesign::levelId);
}

juce::AudioProcessorValueTreeState::ParameterLayout EqAudioProcessor::createParameterLayout()
{
    using namespace juce;

    auto hertz = AudioParameterFloatAttributes()
                     .withLabel ("Hz")
                     .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)); });

    auto decibels = AudioParameterFloatAttributes()
                        .withLabel ("dB")
                        .withStringFromValueFunction ([] (float v, int) { return String (v, 1); });

    return {
        std::make_unique<AudioParameterFloat> (ParameterID { EqDesign::lowCutId, 1 }, "Low Cut",
                                               EqDesign::hertzRange (EqDesign::minLowCutHz, EqDesign::maxLowCutHz),
                                               EqDesign::defaultLowCutHz, hertz),
        std::make_unique<AudioParameterFloat> (ParameterID { EqDesign::bodyId, 1 }, "Body",
                                               gainRange(), 0.0f, decibels),
        std::make_unique<AudioParameterFloat> (ParameterID { EqDesign::midFreqId, 1 }, "Mid Freq",
                                               EqDesign::hertzRange (EqDesign::minMidHz, EqDesign::maxMidHz),
                                               EqDesign::defaultMidHz, hertz),
        std::make_unique<AudioParameterFloat> (ParameterID { EqDesign::midGainId, 1 }, "Mid",
                                               gainRange(), 0.0f, decibels),
        std::make_unique<AudioParameterFloat> (ParameterID { EqDesign::airId, 1 }, "Air",
                                               gainRange(), 0.0f, decibels),
        std::make_unique<AudioParameterFloat> (ParameterID { EqDesign::levelId, 1 }, "Level",
                                               gainRange(), 0.0f, decibels)
    };
}

void EqAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const auto numChannels = static_cast<juce::uint32> (juce::jmax (getTotalNumInputChannels(), getTotalNumOutputChannels()));
    const juce::dsp::ProcessSpec spec { sampleRate, static_cast<juce::uint32> (samplesPerBlock), numChannels };

    lowCutHz.reset (sampleRate, smoothSeconds);
    bodyDb.reset (sampleRate, smoothSeconds);
    midHz.reset (sampleRate, smoothSeconds);
    midDb.reset (sampleRate, smoothSeconds);
    airDb.reset (sampleRate, smoothSeconds);

    lowCutHz.setCurrentAndTargetValue (lowCutParam->load());
    bodyDb.setCurrentAndTargetValue (bodyParam->load());
    midHz.setCurrentAndTargetValue (midFreqParam->load());
    midDb.setCurrentAndTargetValue (midGainParam->load());
    airDb.setCurrentAndTargetValue (airParam->load());

    highPass.setType (juce::dsp::StateVariableTPTFilterType::highpass);
    highPass.setResonance (EqDesign::butterworthQ);
    highPass.setCutoffFrequency (EqDesign::clampFrequency (sampleRate, lowCutHz.getCurrentValue()));
    highPass.prepare (spec);

    updateIirCoefficients (bodyDb.getCurrentValue(), midHz.getCurrentValue(),
                           midDb.getCurrentValue(), airDb.getCurrentValue());

    body.prepare (spec);
    mid.prepare (spec);
    air.prepare (spec);

    outputGain.setRampDurationSeconds (smoothSeconds);
    outputGain.prepare (spec);
    outputGain.setGainDecibels (levelParam->load());

    updateParameters();
    reset();
}

void EqAudioProcessor::releaseResources()
{
    reset();
}

bool EqAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();

    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    return out == layouts.getMainInputChannelSet();
}

void EqAudioProcessor::updateParameters()
{
    lowCutHz.setTargetValue (lowCutParam->load());
    bodyDb.setTargetValue (bodyParam->load());
    midHz.setTargetValue (midFreqParam->load());
    midDb.setTargetValue (midGainParam->load());
    airDb.setTargetValue (airParam->load());
    outputGain.setGainDecibels (levelParam->load());
}

void EqAudioProcessor::updateIirCoefficients (float bodyGainDb, float midFreqHz, float midGainDb, float airGainDb)
{
    const auto sampleRate = getSampleRate();

    if (sampleRate <= 0.0)
        return;

    // Assign into the existing coefficient object. After prepare() the array
    // has spare capacity, so this does not allocate on the audio thread.
    *body.state = EqDesign::bodyCoefficients (sampleRate, bodyGainDb);
    *mid.state  = EqDesign::midCoefficients (sampleRate, midFreqHz, midGainDb);
    *air.state  = EqDesign::airCoefficients (sampleRate, airGainDb);
}

void EqAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    for (auto i = getTotalNumInputChannels(); i < getTotalNumOutputChannels(); ++i)
        buffer.clear (i, 0, buffer.getNumSamples());

    updateParameters();

    juce::dsp::AudioBlock<float> block (buffer);
    juce::dsp::ProcessContextReplacing<float> context (block);

    inputTap.push (block);

    const auto numSamples = block.getNumSamples();

    if (lowCutHz.isSmoothing())
    {
        const auto sampleRate = getSampleRate();

        for (size_t i = 0; i < numSamples; ++i)
        {
            highPass.setCutoffFrequency (EqDesign::clampFrequency (sampleRate, lowCutHz.getNextValue()));

            for (size_t ch = 0; ch < block.getNumChannels(); ++ch)
                block.setSample (static_cast<int> (ch), static_cast<int> (i),
                                 highPass.processSample (static_cast<int> (ch), block.getSample (static_cast<int> (ch), static_cast<int> (i))));
        }
    }
    else
    {
        highPass.setCutoffFrequency (EqDesign::clampFrequency (getSampleRate(), lowCutHz.getTargetValue()));
        highPass.process (context);
    }

    updateIirCoefficients (bodyDb.skip (static_cast<int> (numSamples)),
                           midHz.skip (static_cast<int> (numSamples)),
                           midDb.skip (static_cast<int> (numSamples)),
                           airDb.skip (static_cast<int> (numSamples)));

    body.process (context);
    mid.process (context);
    air.process (context);
    outputGain.process (context);

    outputTap.push (block);
}

void EqAudioProcessor::reset()
{
    highPass.reset();
    body.reset();
    mid.reset();
    air.reset();
    outputGain.reset();
}

juce::AudioProcessorEditor* EqAudioProcessor::createEditor()
{
    return new EqAudioProcessorEditor (*this);
}

void EqAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void EqAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new EqAudioProcessor();
}
