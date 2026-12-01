#include "TriadTheme.h"

namespace
{
    TriadPalette makeDark()
    {
        TriadPalette palette;
        palette.background     = juce::Colour (0xff121212);
        palette.panel          = juce::Colour (0xff1b1b1b);
        palette.panelEdge      = juce::Colour (0xff2c2a26);
        palette.gold           = juce::Colour (0xffc7a954);
        palette.goldLight      = juce::Colour (0xffe2cb7d);
        palette.goldDark       = juce::Colour (0xff9c7a2c);
        palette.text           = juce::Colour (0xffece6d6);
        palette.textDim        = juce::Colour (0xff8c867a);
        palette.editorTop      = juce::Colour (0xff1a1917);
        palette.editorBottom   = juce::Colour (0xff0e0e0d);
        palette.knobTop        = juce::Colour (0xff34322d);
        palette.knobBottom     = juce::Colour (0xff1a1917);
        palette.knobRim        = juce::Colours::white.withAlpha (0.08f);
        palette.arcTrack       = juce::Colour (0xff2c2a26);
        palette.plotTop        = juce::Colour (0xff1d1c19);
        palette.plotBottom     = juce::Colour (0xff141413);
        palette.grid           = juce::Colours::white.withAlpha (0.05f);
        palette.inputFill      = juce::Colours::white.withAlpha (0.06f);
        palette.inputStroke    = juce::Colours::white.withAlpha (0.35f);
        palette.inputKey       = juce::Colours::white.withAlpha (0.5f);
        palette.eqZero         = juce::Colours::white.withAlpha (0.16f);
        palette.eqHalo         = juce::Colours::black.withAlpha (0.45f);
        palette.modeTrack      = juce::Colour (0xff2c2a26);
        palette.modeOff        = juce::Colour (0xff8c867a);
        palette.meterTrack     = juce::Colours::white.withAlpha (0.08f);
        palette.ledIdle        = juce::Colour (0xff8c867a).withAlpha (0.35f);
        palette.hairlineAlpha  = 0.45f;
        return palette;
    }

    TriadPalette makeLight()
    {
        TriadPalette palette;
        palette.background     = juce::Colour (0xfff8fafd);
        palette.panel          = juce::Colour (0xffffffff);
        palette.panelEdge      = juce::Colour (0xffa4b2c4);
        palette.gold           = juce::Colour (0xff3d4f5e);
        palette.goldLight      = juce::Colour (0xff162331);
        palette.goldDark       = juce::Colour (0xff07121f);
        palette.text           = juce::Colour (0xff243242);
        palette.textDim        = juce::Colour (0xff586b81);
        palette.editorTop      = juce::Colour (0xfff8fafd);
        palette.editorBottom   = juce::Colour (0xfff1f5fa);
        palette.knobTop        = juce::Colour (0xffffffff);
        palette.knobBottom     = juce::Colour (0xffe2e8f0);
        palette.knobRim        = juce::Colour (0xff3d4f5e).withAlpha (0.45f);
        palette.arcTrack       = juce::Colour (0xff76889c);
        palette.plotTop        = juce::Colour (0xfff1f5fa);
        palette.plotBottom     = juce::Colour (0xffe2e8f0);
        palette.grid           = juce::Colour (0xff243242).withAlpha (0.12f);
        palette.inputFill      = juce::Colour (0xff586b81).withAlpha (0.18f);
        palette.inputStroke    = juce::Colour (0xff586b81);
        palette.inputKey       = juce::Colour (0xff586b81);
        palette.eqZero         = juce::Colour (0xffa4b2c4);
        palette.eqHalo         = juce::Colour (0xfff8fafd);
        palette.modeTrack      = juce::Colour (0xffe2e8f0);
        palette.modeOff        = juce::Colour (0xff3d4f5e);
        palette.meterTrack     = juce::Colour (0xffa4b2c4);
        palette.ledIdle        = juce::Colour (0xff586b81);
        palette.hairlineAlpha  = 0.7f;
        return palette;
    }
}

const TriadPalette& TriadPalette::dark()
{
    static const TriadPalette palette = makeDark();
    return palette;
}

const TriadPalette& TriadPalette::light()
{
    static const TriadPalette palette = makeLight();
    return palette;
}

TriadTheme& TriadTheme::get()
{
    static TriadTheme theme;
    return theme;
}

TriadTheme::TriadTheme()
{
    juce::PropertiesFile::Options options;
    options.applicationName     = "Sonic Lab";
    options.filenameSuffix      = ".settings";
    options.folderName          = "Triad";
    options.osxLibrarySubFolder = "Application Support";
    options.storageFormat       = juce::PropertiesFile::storeAsXML;

    settings = std::make_unique<juce::PropertiesFile> (options);
    light = settings->getValue ("theme", "dark") == "light";
}

TriadTheme::~TriadTheme() = default;

void TriadTheme::store()
{
    if (! persist || settings == nullptr)
        return;

    settings->setValue ("theme", light ? "light" : "dark");
    settings->saveIfNeeded();
}

void TriadTheme::toggle()
{
    light = ! light;
    store();
    sendChangeMessage();
}

void TriadTheme::setSnapshotTheme (bool shouldBeLight)
{
    persist = false;

    if (light == shouldBeLight)
        return;

    light = shouldBeLight;
    sendChangeMessage();
}
