#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Both plugin palettes. Dark is the original gold-on-charcoal. Light is the
// triad.tech slate. Fields that used to be literals (washes, knob metal, plot
// backgrounds) live here so a theme can change them without a second code path.
struct TriadPalette
{
    juce::Colour background, panel, panelEdge;
    juce::Colour gold, goldLight, goldDark;
    juce::Colour text, textDim;

    juce::Colour editorTop, editorBottom;
    juce::Colour knobTop, knobBottom, knobRim;
    juce::Colour arcTrack;

    juce::Colour plotTop, plotBottom;
    juce::Colour grid, inputFill, inputStroke, inputKey;

    juce::Colour eqZero, eqHalo;
    juce::Colour modeTrack, modeOff;
    juce::Colour meterTrack;
    juce::Colour ledIdle;
    float hairlineAlpha = 0.45f;

    static const TriadPalette& dark();
    static const TriadPalette& light();
};

// Process-wide theme. Not an automatable parameter and not stored in a preset:
// every Triad plugin reads the same PropertiesFile, and open editors in this
// process follow the broadcaster.
class TriadTheme : public juce::ChangeBroadcaster
{
public:
    static TriadTheme& get();

    ~TriadTheme() override;

    bool isLight() const noexcept { return light; }
    const TriadPalette& palette() const noexcept { return light ? TriadPalette::light() : TriadPalette::dark(); }

    void toggle();

    // Snapshot tool only. Does not write the shared properties file.
    void setSnapshotTheme (bool shouldBeLight);

private:
    TriadTheme();

    void store();

    bool light = false;
    bool persist = true;
    std::unique_ptr<juce::PropertiesFile> settings;
};
