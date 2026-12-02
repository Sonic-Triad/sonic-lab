#include "TriadLookAndFeel.h"

TriadLookAndFeel::TriadLookAndFeel()
{
    TriadTheme::get().addChangeListener (this);
    applyPalette();
}

TriadLookAndFeel::~TriadLookAndFeel()
{
    TriadTheme::get().removeChangeListener (this);
}

void TriadLookAndFeel::changeListenerCallback (juce::ChangeBroadcaster*)
{
    applyPalette();
}

void TriadLookAndFeel::applyPalette()
{
    active = &TriadTheme::get().palette();
    const auto& theme = *active;

    setColour (juce::Slider::textBoxTextColourId, theme.text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxHighlightColourId, theme.gold.withAlpha (0.4f));
    setColour (juce::Label::textColourId, theme.text);
    setColour (juce::TextEditor::textColourId, theme.text);
    setColour (juce::TextEditor::highlightColourId, theme.gold.withAlpha (0.4f));
    setColour (juce::CaretComponent::caretColourId, theme.gold);

    if (host != nullptr)
        host->sendLookAndFeelChange();
}

void TriadLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                         float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                                         juce::Slider& slider)
{
    using namespace juce;

    const auto& theme = palette();
    const bool emphasis = static_cast<bool> (slider.getProperties().getWithDefault ("triadEmphasis", false));

    const auto bounds = Rectangle<int> (x, y, width, height).toFloat().reduced (emphasis ? 3.0f : 4.0f);
    const auto radius = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto centre = bounds.getCentre();
    const auto angle  = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

    // Value arc: dim track behind the accent fill. Emphasised knobs use a thicker, brighter arc.
    const auto arcRadius = radius - (emphasis ? 4.5f : 3.0f);
    const auto arcWidth  = emphasis ? 6.5f : 4.0f;

    Path track;
    track.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
    g.setColour (theme.arcTrack);
    g.strokePath (track, PathStrokeType (arcWidth, PathStrokeType::curved, PathStrokeType::rounded));

    Path value;
    value.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, rotaryStartAngle, angle, true);

    if (emphasis)
    {
        g.setColour (theme.gold.withAlpha (0.95f));
        g.strokePath (value, PathStrokeType (arcWidth, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (theme.goldLight);
        g.strokePath (value, PathStrokeType (2.6f, PathStrokeType::curved, PathStrokeType::rounded));
    }
    else
    {
        g.setGradientFill (ColourGradient (theme.goldLight, centre.x - radius, centre.y - radius,
                                           theme.goldDark, centre.x + radius, centre.y + radius, false));
        g.strokePath (value, PathStrokeType (arcWidth, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // Knob body with a soft top-down sheen
    const auto knobRadius = arcRadius - 9.0f;
    const auto knob = Rectangle<float> (knobRadius * 2.0f, knobRadius * 2.0f).withCentre (centre);

    g.setColour (Colours::black.withAlpha (0.45f));
    g.fillEllipse (knob.translated (0.0f, 3.0f).expanded (1.0f));

    g.setGradientFill (ColourGradient (theme.knobTop, centre.x, knob.getY(),
                                       theme.knobBottom, centre.x, knob.getBottom(), false));
    g.fillEllipse (knob);

    g.setColour (slider.isMouseOverOrDragging() ? theme.gold.withAlpha (0.6f) : theme.knobRim);
    g.drawEllipse (knob.reduced (0.5f), 1.0f);

    // Pointer
    Path pointer;
    const auto pointerLength = knobRadius * 0.55f;
    pointer.addRoundedRectangle (-1.5f, -knobRadius + 5.0f, 3.0f, pointerLength, 1.5f);
    g.setColour (theme.goldLight);
    g.fillPath (pointer, AffineTransform::rotation (angle).translated (centre));
}

juce::Label* TriadLookAndFeel::createSliderTextBox (juce::Slider& slider)
{
    auto* label = LookAndFeel_V4::createSliderTextBox (slider);
    const bool emphasis = static_cast<bool> (slider.getProperties().getWithDefault ("triadEmphasis", false));
    label->setFont (juce::FontOptions (emphasis ? 16.0f : 14.0f));
    return label;
}
