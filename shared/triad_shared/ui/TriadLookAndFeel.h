#pragma once

#include "TriadTheme.h"

#include <juce_gui_basics/juce_gui_basics.h>

// Shared styling for every Sonic Lab plugin. The active palette comes from TriadTheme.
class TriadLookAndFeel final : public juce::LookAndFeel_V4,
                               private juce::ChangeListener
{
public:
    TriadLookAndFeel();
    ~TriadLookAndFeel() override;

    const TriadPalette& palette() const noexcept { return *active; }

    // The editor that setLookAndFeel'd this object. JUCE 8 does not keep that
    // list on the look-and-feel, so the theme callback needs it to repaint.
    void attach (juce::Component& editor) noexcept { host = &editor; }

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                           juce::Slider&) override;

    juce::Label* createSliderTextBox (juce::Slider&) override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void applyPalette();

    const TriadPalette* active = &TriadPalette::dark();
    juce::WeakReference<juce::Component> host;
};

inline const TriadPalette& triadPalette (const juce::Component& component)
{
    if (auto* lookAndFeel = dynamic_cast<TriadLookAndFeel*> (&component.getLookAndFeel()))
        return lookAndFeel->palette();

    return TriadPalette::dark();
}
