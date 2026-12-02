#include "PluginProcessor.h"
#include "PluginEditor.h"

CompAudioProcessor::CompAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", createParameterLayout())
{
    core.setParameters (apvts.getRawParameterValue (CompDesign::modeId),
                        apvts.getRawParameterValue (CompDesign::squeezeId),
                        apvts.getRawParameterValue (CompDesign::blendId),
                        apvts.getRawParameterValue (CompDesign::levelId));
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
    const auto numChannels = static_cast<juce::uint32> (juce::jmax (getTotalNumInputChannels(), getTotalNumOutputChannels(), 1));
    core.prepare (sampleRate, samplesPerBlock, numChannels);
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

void CompAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    for (auto i = getTotalNumInputChannels(); i < getTotalNumOutputChannels(); ++i)
        buffer.clear (i, 0, buffer.getNumSamples());

    core.updateParameters();

    juce::dsp::AudioBlock<float> block (buffer);
    inputTap.push (block);
    core.process (buffer);
    outputTap.push (block);
    gainReductionTap.pushDb (core.getEnvelopeDb());
}

void CompAudioProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    for (auto i = getTotalNumInputChannels(); i < getTotalNumOutputChannels(); ++i)
        buffer.clear (i, 0, buffer.getNumSamples());

    juce::dsp::AudioBlock<float> block (buffer);
    inputTap.push (block);
    outputTap.push (block);

    core.clearDynamics();
    gainReductionTap.pushDb (0.0f);
}

void CompAudioProcessor::reset()
{
    core.reset();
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
