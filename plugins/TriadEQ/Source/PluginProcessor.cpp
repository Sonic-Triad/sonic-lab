#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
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
    core.setParameters (apvts.getRawParameterValue (EqDesign::lowCutId),
                        apvts.getRawParameterValue (EqDesign::bodyId),
                        apvts.getRawParameterValue (EqDesign::midFreqId),
                        apvts.getRawParameterValue (EqDesign::midGainId),
                        apvts.getRawParameterValue (EqDesign::airId),
                        apvts.getRawParameterValue (EqDesign::levelId));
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
    core.prepare (sampleRate, samplesPerBlock, numChannels);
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

void EqAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    for (auto i = getTotalNumInputChannels(); i < getTotalNumOutputChannels(); ++i)
        buffer.clear (i, 0, buffer.getNumSamples());

    core.updateParameters();

    juce::dsp::AudioBlock<float> block (buffer);
    inputTap.push (block);
    core.process (block);
    outputTap.push (block);
}

void EqAudioProcessor::reset()
{
    core.reset();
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
