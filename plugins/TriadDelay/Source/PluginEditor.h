#pragma once

#include "PluginProcessor.h"

class DelayAudioProcessorEditor final : public juce::AudioProcessorEditor
{
public:
    explicit DelayAudioProcessorEditor (DelayAudioProcessor&);
    ~DelayAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    SpectrumAnalyzer& getAnalyzer() { return analyzer; }

private:
    class StackSwitch final : public juce::Component,
                              private juce::Timer
    {
    public:
        explicit StackSwitch (DelayAudioProcessor&);

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;

    private:
        void timerCallback() override;

        juce::AudioParameterBool& parameter;
        bool displayed = false;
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
    StackSwitch stack;
    Knob division, feedback, mix, tone, modulation;

    juce::Rectangle<int> controlsArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DelayAudioProcessorEditor)
};
