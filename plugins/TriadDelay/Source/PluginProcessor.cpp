#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <atomic>

static_assert (std::atomic<float>::is_always_lock_free,
               "tapped BPM is read on the audio thread");

namespace
{
    bool treeHasParameter (const juce::ValueTree& tree, const char* id)
    {
        for (const auto& child : tree)
            if (child.getProperty ("id").toString() == id)
                return true;

        return false;
    }
}

DelayAudioProcessor::DelayAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", createParameterLayout())
{
    core.setParameters (apvts.getRawParameterValue (DelayDesign::divisionId),
                        apvts.getRawParameterValue (DelayDesign::feedbackId),
                        apvts.getRawParameterValue (DelayDesign::mixId),
                        apvts.getRawParameterValue (DelayDesign::toneId),
                        apvts.getRawParameterValue (DelayDesign::modId),
                        apvts.getRawParameterValue (DelayDesign::stackId));
    syncParam = apvts.getRawParameterValue (DelayDesign::syncId);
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
    const auto numChannels = static_cast<juce::uint32> (juce::jmax (getTotalNumInputChannels(), getTotalNumOutputChannels()));
    const auto primaryBpm = readBpm();
    const auto dottedBpm = readBpm();
    core.prepare (sampleRate, samplesPerBlock, numChannels, primaryBpm, dottedBpm);
    setLatencySamples (0);
}

void DelayAudioProcessor::releaseResources()
{
}

void DelayAudioProcessor::reset()
{
    core.reset();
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

void DelayAudioProcessor::render (juce::AudioBuffer<float>& buffer, bool bypassing)
{
    juce::ScopedNoDenormals noDenormals;

    const auto numSamples = buffer.getNumSamples();

    for (int channel = getTotalNumInputChannels(); channel < getTotalNumOutputChannels(); ++channel)
        buffer.clear (channel, 0, numSamples);

    juce::dsp::AudioBlock<float> block (buffer);
    inputTap.push (block);
    core.updateTargets (bypassing);
    core.process (buffer, readBpm());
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
