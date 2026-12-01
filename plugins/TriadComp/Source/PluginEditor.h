#pragma once

#include "GainReductionMeter.h"
#include "PluginProcessor.h"

class CompAudioProcessorEditor final : public juce::AudioProcessorEditor
{
public:
    explicit CompAudioProcessorEditor (CompAudioProcessor&);
    ~CompAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;

    SpectrumAnalyzer& getAnalyzer() { return analyzer; }

private:
    class ModeSwitch final : public juce::Component,
                             private juce::Timer
    {
    public:
        explicit ModeSwitch (CompAudioProcessor&);

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;

    private:
        void timerCallback() override;

        juce::AudioParameterChoice& parameter;
        int displayedIndex = 0;
    };

    struct Knob
    {
        Knob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId,
              const juce::String& name, const juce::String& suffix);

        juce::Slider slider;
        juce::Label label;
        juce::AudioProcessorValueTreeState::SliderAttachment attachment;
    };

    TriadLookAndFeel lookAndFeel;
    TriadHeader header;

    SpectrumAnalyzer analyzer;
    GainReductionMeter meter;
    ModeSwitch mode;
    Knob squeeze, blend, level;

    juce::Rectangle<int> controlsArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CompAudioProcessorEditor)
};
