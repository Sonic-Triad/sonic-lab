#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Branded title bar shared by every Sonic Lab plugin: Triad logo on the left,
// product name and a short subtitle on the right, accent hairline underneath,
// and an iOS-style switch for the shared theme. On is light.
class TriadHeader final : public juce::Component
{
public:
    TriadHeader (juce::String title, juce::String subtitle, int horizontalPadding = 20);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class ThemeSwitch final : public juce::Button,
                              private juce::Timer
    {
    public:
        ThemeSwitch();

        using juce::Button::clicked;

        void paintButton (juce::Graphics&, bool highlighted, bool down) override;
        void clicked() override;
        void lookAndFeelChanged() override;

    private:
        void timerCallback() override;
        void setLight (bool light, bool animate);

        float shown = 0.0f;
        float target = 0.0f;
        float animFrom = 0.0f;
        double animStartMs = 0.0;
    };

    juce::String title, subtitle;
    int padding;
    juce::Image darkLogo, lightLogo;
    ThemeSwitch themeSwitch;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TriadHeader)
};
