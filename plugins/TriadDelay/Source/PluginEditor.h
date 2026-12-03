#pragma once

#include "PluginProcessor.h"

#include <array>

class DelayAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                           private juce::Timer
{
public:
    explicit DelayAudioProcessorEditor (DelayAudioProcessor&);
    ~DelayAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;

    SpectrumAnalyzer& getAnalyzer() { return analyzer; }

private:
    void timerCallback() override;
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

    // Host follows the playhead. Tap uses the BPM published by the pad.
    class SyncSwitch final : public juce::Component,
                             private juce::Timer
    {
    public:
        explicit SyncSwitch (DelayAudioProcessor&);

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;

    private:
        void timerCallback() override;

        juce::AudioParameterBool& parameter;
        bool host = true;
    };

    // Quarter-note tap. Timestamps stay here; only the finished BPM crosses to the processor.
    class TapPad final : public juce::Component,
                         private juce::Timer
    {
    public:
        explicit TapPad (DelayAudioProcessor&);

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;

    private:
        void timerCallback() override;

        DelayAudioProcessor& processor;
        juce::AudioParameterBool& sync;
        std::array<double, DelayDesign::tapHistory> times {};
        int count = 0;
        double lastMs = 0.0;
        double blinkUntilMs = 0.0;
        float shownBpm = static_cast<float> (DelayDesign::fallbackBpm);
        bool blinking = false;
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
    SyncSwitch sync;
    TapPad tap;
    Knob division, feedback, mix, tone, modulation;
    juce::Label delayTime;

    juce::Rectangle<int> controlsArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DelayAudioProcessorEditor)
};
