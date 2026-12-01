#pragma once

#include "PluginProcessor.h"

class EqAudioProcessorEditor final : public juce::AudioProcessorEditor
{
public:
    explicit EqAudioProcessorEditor (EqAudioProcessor&);
    ~EqAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;

    SpectrumAnalyzer& getAnalyzer() { return analyzer; }

private:
    class ResponseCurve : public juce::Component,
                          private juce::Timer
    {
    public:
        explicit ResponseCurve (EqAudioProcessor&);

        void paint (juce::Graphics&) override;

    private:
        void timerCallback() override;

        EqAudioProcessor& processor;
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
    ResponseCurve curve;
    Knob lowCut, body, midFreq, mid, air, level;

    juce::Rectangle<int> controlsArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EqAudioProcessorEditor)
};
