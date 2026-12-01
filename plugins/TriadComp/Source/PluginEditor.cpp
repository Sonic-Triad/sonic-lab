#include "PluginEditor.h"

namespace
{
    constexpr int editorWidth  = 720;
    constexpr int editorHeight = 560;
    constexpr int margin       = 20;
    constexpr int headerHeight = 72;
}

CompAudioProcessorEditor::Knob::Knob (juce::AudioProcessorValueTreeState& state,
                                      const juce::String& paramId,
                                      const juce::String& name,
                                      const juce::String& suffix)
    : slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow),
      attachment (state, paramId, slider)
{
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 22);
    slider.setTextValueSuffix (suffix);
    slider.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);

    label.setText (name.toUpperCase(), juce::dontSendNotification);
    label.setFont (juce::FontOptions (13.0f, juce::Font::bold).withKerningFactor (0.18f));
    label.setColour (juce::Label::textColourId, TriadTheme::get().palette().textDim);
    label.setJustificationType (juce::Justification::centred);
}

CompAudioProcessorEditor::ModeSwitch::ModeSwitch (CompAudioProcessor& p)
    : parameter (*dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter (CompDesign::modeId)))
{
    displayedIndex = parameter.getIndex();
    startTimerHz (30);
}

void CompAudioProcessorEditor::ModeSwitch::timerCallback()
{
    const auto index = parameter.getIndex();

    if (index != displayedIndex)
    {
        displayedIndex = index;
        repaint();
    }
}

void CompAudioProcessorEditor::ModeSwitch::mouseDown (const juce::MouseEvent& event)
{
    const auto index = event.position.x >= static_cast<float> (getWidth()) * 0.5f ? 1 : 0;

    if (index == displayedIndex)
        return;

    parameter.beginChangeGesture();
    parameter.setValueNotifyingHost (parameter.convertTo0to1 (static_cast<float> (index)));
    parameter.endChangeGesture();

    displayedIndex = index;
    repaint();
}

void CompAudioProcessorEditor::ModeSwitch::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const auto inset = bounds.reduced (3.0f);
    const auto halfWidth = inset.getWidth() * 0.5f;
    const auto selected = inset.withWidth (halfWidth)
                               .withX (displayedIndex == 0 ? inset.getX() : inset.getX() + halfWidth);

    const auto& colours = triadPalette (*this);
    g.setColour (colours.modeTrack);
    g.fillRoundedRectangle (bounds, 8.0f);

    g.setColour (colours.gold.withAlpha (0.18f));
    g.fillRoundedRectangle (selected, 6.0f);
    g.setColour (colours.gold.withAlpha (0.85f));
    g.drawRoundedRectangle (selected, 6.0f, 1.0f);

    g.setFont (juce::FontOptions (12.0f, juce::Font::bold).withKerningFactor (0.16f));

    auto drawLabel = [&] (int index, const juce::String& text)
    {
        const auto area = bounds.withWidth (bounds.getWidth() * 0.5f)
                                .withX (index == 0 ? bounds.getX() : bounds.getCentreX());
        g.setColour (index == displayedIndex ? colours.goldLight : colours.modeOff);
        g.drawText (text, area, juce::Justification::centred);
    };

    drawLabel (0, "STRUM");
    drawLabel (1, "SUSTAIN");
}

CompAudioProcessorEditor::CompAudioProcessorEditor (CompAudioProcessor& p)
    : AudioProcessorEditor (&p),
      header ("Comp", "Strum  /  sustain", margin),
      analyzer (p.inputTap, p.outputTap, [&p] { return p.getSampleRate(); }),
      meter (p.gainReductionTap),
      mode (p),
      squeeze (p.apvts, CompDesign::squeezeId, "Squeeze", "%"),
      blend   (p.apvts, CompDesign::blendId,   "Blend",   "%"),
      level   (p.apvts, CompDesign::levelId,   "Level",   " dB")
{
    addAndMakeVisible (header);
    addAndMakeVisible (analyzer);
    addAndMakeVisible (meter);
    addAndMakeVisible (mode);

    for (auto* knob : { &squeeze, &blend, &level })
    {
        addAndMakeVisible (knob->slider);
        addAndMakeVisible (knob->label);
    }

    // After adding children, so the look-and-feel change reaches them and the
    // sliders rebuild their text boxes with our colours
    setLookAndFeel (&lookAndFeel);
    lookAndFeel.attach (*this);

    setSize (editorWidth, editorHeight);
}

CompAudioProcessorEditor::~CompAudioProcessorEditor()
{
    setLookAndFeel (nullptr);
}

void CompAudioProcessorEditor::lookAndFeelChanged()
{
    const auto dim = triadPalette (*this).textDim;

    for (auto* knob : { &squeeze, &blend, &level })
        knob->label.setColour (juce::Label::textColourId, dim);

    juce::Component::lookAndFeelChanged();
}

void CompAudioProcessorEditor::paint (juce::Graphics& g)
{
    const auto& colours = triadPalette (*this);
    const auto bounds = getLocalBounds().toFloat();

    g.setGradientFill (juce::ColourGradient (colours.editorTop, 0.0f, 0.0f,
                                             colours.editorBottom, 0.0f, bounds.getBottom(), false));
    g.fillAll();

    const auto panel = controlsArea.toFloat().reduced (static_cast<float> (margin), 0.0f).withTrimmedBottom (static_cast<float> (margin));
    g.setColour (colours.panel);
    g.fillRoundedRectangle (panel, 10.0f);
    g.setColour (colours.panelEdge);
    g.drawRoundedRectangle (panel.reduced (0.5f), 10.0f, 1.0f);
}

void CompAudioProcessorEditor::resized()
{
    auto area = getLocalBounds();

    header.setBounds (area.removeFromTop (headerHeight));
    area.removeFromTop (margin - 4);

    analyzer.setBounds (area.removeFromTop (200).reduced (margin, 0));
    area.removeFromTop (8);

    meter.setBounds (area.removeFromTop (40).reduced (margin, 0));
    area.removeFromTop (12);

    controlsArea = area;

    auto inner = controlsArea.reduced (margin, 0).withTrimmedBottom (margin);
    auto modeRow = inner.removeFromTop (44);
    mode.setBounds (modeRow.withSizeKeepingCentre (300, 32));

    auto knobs = inner.reduced (24, 6);
    const auto columnWidth = knobs.getWidth() / 3;

    for (auto* knob : { &squeeze, &blend, &level })
    {
        auto column = knobs.removeFromLeft (columnWidth).reduced (16, 0);
        knob->label.setBounds (column.removeFromTop (20));
        knob->slider.setBounds (column);
    }
}
