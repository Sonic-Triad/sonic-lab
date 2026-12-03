#pragma once

#include "PluginProcessor.h"

#include <array>
#include <initializer_list>

class RigAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                         private juce::Timer
{
public:
    explicit RigAudioProcessorEditor (RigAudioProcessor&);
    ~RigAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;

    SpectrumAnalyzer& getAnalyzer() { return analyzer; }

private:
    struct Knob
    {
        Knob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId,
              const juce::String& name, const juce::String& suffix, int textBoxWidth,
              int textBoxHeight = 16, bool emphasis = false);

        juce::Slider slider;
        juce::Label label;
        juce::AudioProcessorValueTreeState::SliderAttachment attachment;
    };

    class BypassPill final : public juce::Component,
                             private juce::Timer
    {
    public:
        BypassPill (juce::AudioProcessorValueTreeState&, const char* paramId);

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;

    private:
        void timerCallback() override;

        juce::AudioParameterBool& parameter;
        bool bypassed = false;
    };

    // Two-way switch. leftRaw and rightRaw are the parameter's real values.
    class Segment final : public juce::Component,
                          private juce::Timer
    {
    public:
        Segment (juce::AudioProcessorValueTreeState&, const char* paramId,
                 juce::String leftText, juce::String rightText, float leftRaw, float rightRaw);

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;

    private:
        void timerCallback() override;
        bool leftSelected() const noexcept;

        juce::RangedAudioParameter& parameter;
        juce::String leftText, rightText;
        float leftNorm = 0.0f;
        float rightNorm = 1.0f;
        float shown = 0.0f;
    };

    class TapPad final : public juce::Component,
                         private juce::Timer
    {
    public:
        explicit TapPad (RigAudioProcessor&);

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;

    private:
        void timerCallback() override;

        RigAudioProcessor& processor;
        juce::AudioParameterBool& sync;
        std::array<double, DelayDesign::tapHistory> times {};
        int count = 0;
        double lastMs = 0.0;
        double blinkUntilMs = 0.0;
        float shownBpm = static_cast<float> (DelayDesign::fallbackBpm);
        bool blinking = false;
    };

    class ResponseCurve final : public juce::Component,
                                private juce::Timer
    {
    public:
        explicit ResponseCurve (RigAudioProcessor&);

        void paint (juce::Graphics&) override;

    private:
        void timerCallback() override;

        RigAudioProcessor& processor;
    };

    class OutputMeter final : public juce::Component,
                             private juce::Timer
    {
    public:
        explicit OutputMeter (RigAudioProcessor&);

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;

    private:
        void timerCallback() override;
        void ingest();

        RigAudioProcessor& processor;
        float levelDb[2] { -48.0f, -48.0f };
        float holdDb[2] { -48.0f, -48.0f };
        juce::uint32 holdMs[2] { 0, 0 };
        bool clipped = false;
    };

    class Cell final : public juce::Component
    {
    public:
        Cell (juce::String number, juce::String title, juce::AudioProcessorValueTreeState&, const char* bypassId);

        void paint (juce::Graphics&) override;
        void resized() override;
        void setNumber (juce::String next);

        juce::Rectangle<int> content() const noexcept { return contentArea; }

    private:
        juce::String number, title;
        BypassPill bypass;
        juce::Rectangle<int> contentArea;
    };

    void placeKnobs (juce::Rectangle<int> row, std::initializer_list<Knob*> knobs, int labelHeight = 15);
    void timerCallback() override;
    void styleOrderBox();

    TriadLookAndFeel lookAndFeel;
    TriadHeader header;
    SpectrumAnalyzer analyzer;
    OutputMeter outputMeter;
    juce::Label orderLabel;
    juce::ComboBox orderBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> orderAttachment;

    Cell overdriveCell, eqCell, compCell, delayCell;
    ResponseCurve curve;
    GainReductionMeter meter;
    Segment mode, stack, sync;
    TapPad tap;

    Knob odDrive, odTone, odLevel;
    Knob eqLowCut, eqBody, eqMidFreq, eqMid, eqAir, eqLevel;
    Knob squeeze, blend, level;
    Knob division, feedback, mix, tone, modulation;
    juce::Label delayTime;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RigAudioProcessorEditor)
};
