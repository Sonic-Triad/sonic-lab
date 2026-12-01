#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Branded title bar shared by every Sonic Lab plugin: Triad logo on the left,
// product name and a short subtitle on the right, accent hairline underneath,
// and a sun/moon button that switches the shared light/dark theme.
class TriadHeader final : public juce::Component
{
public:
    TriadHeader (juce::String title, juce::String subtitle, int horizontalPadding = 20);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class ThemeButton final : public juce::Button
    {
    public:
        ThemeButton();

        void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    };

    juce::String title, subtitle;
    int padding;
    juce::Image darkLogo, lightLogo;
    ThemeButton themeButton;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TriadHeader)
};
