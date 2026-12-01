#include "TriadHeader.h"
#include "TriadLookAndFeel.h"

#include <TriadAssets.h>

namespace
{
    void paintSun (juce::Graphics& g, juce::Rectangle<float> bounds)
    {
        const auto centre = bounds.getCentre();
        const auto radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.26f;
        g.fillEllipse (juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (centre));

        const auto inner = radius + 2.2f;
        const auto outer = radius + 5.4f;

        for (int ray = 0; ray < 8; ++ray)
        {
            const auto angle = juce::MathConstants<float>::twoPi * static_cast<float> (ray) / 8.0f;
            const auto dx = std::cos (angle);
            const auto dy = std::sin (angle);
            g.drawLine (centre.x + dx * inner, centre.y + dy * inner,
                        centre.x + dx * outer, centre.y + dy * outer, 1.4f);
        }
    }

    void paintMoon (juce::Graphics& g, juce::Rectangle<float> bounds)
    {
        const auto radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.40f;
        const auto body = juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (bounds.getCentre());

        juce::Path moon;
        moon.addEllipse (body);
        moon.addEllipse (body.translated (radius * 0.62f, -radius * 0.18f));
        moon.setUsingNonZeroWinding (false);
        g.fillPath (moon);
    }
}

TriadHeader::ThemeButton::ThemeButton()
    : juce::Button ("Theme")
{
    setWantsKeyboardFocus (false);
    setMouseClickGrabsKeyboardFocus (false);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void TriadHeader::ThemeButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto light = TriadTheme::get().isLight();
    setTooltip (light ? "Dark theme" : "Light theme");

    const auto alpha = down ? 1.0f : highlighted ? 0.92f : 0.78f;
    g.setColour (triadPalette (*this).gold.withAlpha (alpha));

    const auto bounds = getLocalBounds().toFloat().reduced (5.0f);

    // Show the theme a click will switch to.
    if (light)
        paintMoon (g, bounds);
    else
        paintSun (g, bounds);
}

TriadHeader::TriadHeader (juce::String titleText, juce::String subtitleText, int horizontalPadding)
    : title (std::move (titleText)),
      subtitle (std::move (subtitleText)),
      padding (horizontalPadding),
      darkLogo (juce::ImageCache::getFromMemory (TriadAssets::triad_logo_png, TriadAssets::triad_logo_pngSize)),
      lightLogo (juce::ImageCache::getFromMemory (TriadAssets::triad_logo_light_png, TriadAssets::triad_logo_light_pngSize))
{
    // The bar itself is not a control. The second flag keeps the theme button live.
    setInterceptsMouseClicks (false, true);

    themeButton.onClick = [] { TriadTheme::get().toggle(); };
    addAndMakeVisible (themeButton);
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
    constexpr int button = 32;
    const auto titleLeft = getWidth() - padding - 260;
    themeButton.setBounds (titleLeft - button - 6, (getHeight() - button) / 2, button, button);
}
