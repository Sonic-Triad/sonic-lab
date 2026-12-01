#include "PluginProcessor.h"
#include "PluginEditor.h"

OverdriveAudioProcessor::OverdriveAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", createParameterLayout())
{
    core.setParameters (apvts.getRawParameterValue (OverdriveDesign::driveId),
                        apvts.getRawParameterValue (OverdriveDesign::toneId),
                        apvts.getRawParameterValue (OverdriveDesign::levelId));
}

juce::AudioProcessorValueTreeState::ParameterLayout OverdriveAudioProcessor::createParameterLayout()
{
    using namespace juce;

    auto percent = AudioParameterFloatAttributes()
                       .withLabel ("%")
                       .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)); });

    auto decibels = AudioParameterFloatAttributes()
                        .withLabel ("dB")
                        .withStringFromValueFunction ([] (float v, int) { return String (v, 1); });

    return {
        std::make_unique<AudioParameterFloat> (ParameterID { OverdriveDesign::driveId, 1 }, "Drive",
                                               NormalisableRange<float> (0.0f, 1.0f), 0.5f, percent),
        std::make_unique<AudioParameterFloat> (ParameterID { OverdriveDesign::toneId, 1 }, "Tone",
                                               NormalisableRange<float> (0.0f, 1.0f), 0.5f, percent),
        std::make_unique<AudioParameterFloat> (ParameterID { OverdriveDesign::levelId, 1 }, "Level",
                                               NormalisableRange<float> (-24.0f, 12.0f), 0.0f, decibels)
    };
}

void OverdriveAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const auto numChannels = (juce::uint32) juce::jmax (getTotalNumInputChannels(), getTotalNumOutputChannels());
    core.prepare (sampleRate, samplesPerBlock, numChannels);
    setLatencySamples (core.getLatencySamples());
    reset();
}

void OverdriveAudioProcessor::releaseResources()
{
    core.releaseResources();
}

bool OverdriveAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();

    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    return out == layouts.getMainInputChannelSet();
}

void OverdriveAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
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

void OverdriveAudioProcessor::reset()
{
    core.reset();
}

juce::AudioProcessorEditor* OverdriveAudioProcessor::createEditor()
{
    return new OverdriveAudioProcessorEditor (*this);
}

void OverdriveAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void OverdriveAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new OverdriveAudioProcessor();
}
