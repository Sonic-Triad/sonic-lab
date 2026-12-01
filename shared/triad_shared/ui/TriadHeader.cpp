#include "TriadHeader.h"
#include "TriadLookAndFeel.h"

#include <TriadAssets.h>

namespace
{
    // UISwitch is 51x31. This is that shape, shortened to sit in the 72 px header.
    constexpr int trackWidth = 44;
    constexpr int trackHeight = 26;
    constexpr int labelSlot = 40;
    constexpr int labelGap = 8;
    constexpr int switchWidth = labelSlot + labelGap + trackWidth + labelGap + labelSlot;
    constexpr int switchHeight = trackHeight + 4;
    constexpr double slideMs = 200.0;
}

TriadHeader::ThemeSwitch::ThemeSwitch()
    : juce::Button ("Theme")
{
    setWantsKeyboardFocus (false);
    setMouseClickGrabsKeyboardFocus (false);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);

    const auto light = TriadTheme::get().isLight();
    shown = target = light ? 1.0f : 0.0f;
    setTooltip (light ? "Dark theme" : "Light theme");
}

void TriadHeader::ThemeSwitch::setLight (bool light, bool animate)
{
    const auto next = light ? 1.0f : 0.0f;

    if (std::abs (target - next) < 0.001f)
        return;

    target = next;
    setTooltip (light ? "Dark theme" : "Light theme");

    if (! animate)
    {
        shown = target;
        stopTimer();
        repaint();
        return;
    }

    animFrom = shown;
    animStartMs = juce::Time::getMillisecondCounterHiRes();
    startTimerHz (60);
}

void TriadHeader::ThemeSwitch::timerCallback()
{
    const auto elapsed = juce::Time::getMillisecondCounterHiRes() - animStartMs;
    const auto t = juce::jlimit (0.0, 1.0, elapsed / slideMs);
    const auto eased = 1.0 - std::pow (1.0 - t, 3.0);
    shown = animFrom + (target - animFrom) * static_cast<float> (eased);

    if (t >= 1.0)
    {
        shown = target;
        stopTimer();
    }

    repaint();
}

void TriadHeader::ThemeSwitch::clicked()
{
    setLight (! TriadTheme::get().isLight(), true);
    TriadTheme::get().toggle();
}

void TriadHeader::ThemeSwitch::lookAndFeelChanged()
{
    // Another editor in this process may have flipped the shared theme.
    setLight (TriadTheme::get().isLight(), isShowing());
    juce::Button::lookAndFeelChanged();
}

void TriadHeader::ThemeSwitch::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    using namespace juce;

    const auto& colours = triadPalette (*this);
    const auto lightTheme = TriadTheme::get().isLight();
    auto bounds = getLocalBounds().toFloat();

    auto leftSlot = bounds.removeFromLeft ((float) labelSlot);
    bounds.removeFromLeft ((float) labelGap);
    const auto track = bounds.removeFromLeft ((float) trackWidth).withSizeKeepingCentre ((float) trackWidth, (float) trackHeight);
    bounds.removeFromLeft ((float) labelGap);
    auto rightSlot = bounds;

    // On is light. The active word takes the accent; the other stays quiet.
    const auto on = target > 0.5f;
    g.setFont (FontOptions (10.0f, Font::bold).withKerningFactor (0.16f));
    g.setColour (on ? colours.textDim : colours.gold);
    g.drawText ("DARK", leftSlot, Justification::centredRight);
    g.setColour (on ? colours.gold : colours.textDim);
    g.drawText ("LIGHT", rightSlot, Justification::centredLeft);

    // Off grey follows the theme behind the control. On fills with that theme's accent.
    const auto offTrack = lightTheme ? Colour (0xffe9e9eb) : Colour (0xff48484a);
    const auto onTrack = lightTheme ? Colour (0xff3d4f5e) : colours.gold;
    const auto trackColour = offTrack.interpolatedWith (onTrack, shown);

    g.setColour (trackColour);
    g.fillRoundedRectangle (track, track.getHeight() * 0.5f);

    if (shown < 0.98f)
    {
        const auto rim = lightTheme ? Colour (0xffd1d1d6) : Colour (0xff636366);
        g.setColour (rim.withAlpha (1.0f - shown));
        g.drawRoundedRectangle (track.reduced (0.5f), track.getHeight() * 0.5f - 0.5f, 1.0f);
    }

    constexpr float inset = 2.0f;
    const auto thumb = (float) trackHeight - inset * 2.0f;
    const auto travel = track.getWidth() - thumb - inset * 2.0f;
    const auto x = track.getX() + inset + travel * shown;
    auto knob = Rectangle<float> (thumb, thumb).withPosition (x, track.getCentreY() - thumb * 0.5f);

    if (down)
        knob = knob.reduced (0.6f);

    g.setColour (Colours::black.withAlpha (0.16f));
    g.fillEllipse (knob.translated (0.0f, 1.4f).expanded (0.9f));
    g.setColour (Colours::black.withAlpha (0.10f));
    g.fillEllipse (knob.translated (0.0f, 0.7f).expanded (0.35f));

    g.setColour (Colours::white);
    g.fillEllipse (knob);
    g.setColour (Colours::black.withAlpha (highlighted ? 0.10f : 0.06f));
    g.drawEllipse (knob.reduced (0.4f), 0.6f);
}

TriadHeader::TriadHeader (juce::String titleText, juce::String subtitleText, int horizontalPadding)
    : title (std::move (titleText)),
      subtitle (std::move (subtitleText)),
      padding (horizontalPadding),
      darkLogo (juce::ImageCache::getFromMemory (TriadAssets::triad_logo_png, TriadAssets::triad_logo_pngSize)),
      lightLogo (juce::ImageCache::getFromMemory (TriadAssets::triad_logo_light_png, TriadAssets::triad_logo_light_pngSize))
{
    // The bar itself is not a control. The second flag keeps the switch live.
    setInterceptsMouseClicks (false, true);
    addAndMakeVisible (themeSwitch);
}

void TriadHeader::paint (juce::Graphics& g)
{
    using namespace juce;

    const auto& colours = triadPalette (*this);
    const auto& logo = TriadTheme::get().isLight() && lightLogo.isValid() ? lightLogo : darkLogo;

    const auto bounds = getLocalBounds().toFloat();
    auto area = bounds.reduced ((float) padding, 0.0f);

    if (logo.isValid())
    {
        const auto logoHeight = 30.0f;
        const auto logoWidth  = logoHeight * (float) logo.getWidth() / (float) logo.getHeight();
        g.drawImage (logo, area.removeFromLeft (logoWidth).withSizeKeepingCentre (logoWidth, logoHeight),
                     RectanglePlacement::centred);
    }

    auto titleArea = area.removeFromRight (260.0f);
    g.setColour (colours.gold);
    g.setFont (FontOptions (20.0f, Font::bold).withKerningFactor (0.25f));
    g.drawText (title.toUpperCase(), titleArea.removeFromTop (titleArea.getHeight() * 0.58f), Justification::bottomRight);

    g.setColour (colours.textDim);
    g.setFont (FontOptions (11.0f).withKerningFactor (0.12f));
    g.drawText (subtitle.toUpperCase(), titleArea.withTrimmedTop (3.0f), Justification::topRight);

    // Hairline that fades out at both ends
    const auto left  = (float) padding;
    const auto right = bounds.getRight() - (float) padding;

    ColourGradient line (colours.gold.withAlpha (0.0f), left, 0.0f,
                         colours.gold.withAlpha (0.0f), right, 0.0f, false);
    line.addColour (0.5, colours.gold.withAlpha (colours.hairlineAlpha));
    g.setGradientFill (line);
    g.fillRect (Rectangle<float> (left, bounds.getBottom() - 1.0f, right - left, 1.0f));
}

void TriadHeader::resized()
{
    float logoWidth = 0.0f;

    if (darkLogo.isValid())
        logoWidth = 30.0f * (float) darkLogo.getWidth() / (float) darkLogo.getHeight();

    const auto contentLeft = padding + (int) std::ceil (logoWidth) + 16;
    const auto contentRight = getWidth() - padding - 260 - 12;
    const auto available = juce::jmax (switchWidth, contentRight - contentLeft);
    const auto x = contentLeft + (available - switchWidth) / 2;

    themeSwitch.setBounds (x, (getHeight() - switchHeight) / 2, switchWidth, switchHeight);
}
