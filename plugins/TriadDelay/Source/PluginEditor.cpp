#include "PluginEditor.h"

namespace
{
    constexpr int editorWidth  = 720;
    constexpr int editorHeight = 560;
    constexpr int margin       = 20;
    constexpr int headerHeight = 72;
}

DelayAudioProcessorEditor::Knob::Knob (juce::AudioProcessorValueTreeState& state,
                                      const juce::String& paramId,
                                      const juce::String& name,
                                      const juce::String& suffix)
    : slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow),
      attachment (state, paramId, slider)
{
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 92, 22);
    slider.setTextValueSuffix (suffix);
    slider.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);

    label.setText (name.toUpperCase(), juce::dontSendNotification);
    label.setFont (juce::FontOptions (13.0f, juce::Font::bold).withKerningFactor (0.18f));
    label.setColour (juce::Label::textColourId, TriadColours::textDim);
    label.setJustificationType (juce::Justification::centred);
}

DelayAudioProcessorEditor::StackSwitch::StackSwitch (DelayAudioProcessor& delayProcessor)
    : parameter (*dynamic_cast<juce::AudioParameterBool*> (delayProcessor.apvts.getParameter (DelayDesign::stackId)))
{
    displayed = parameter.get();
    startTimerHz (30);
}

void DelayAudioProcessorEditor::StackSwitch::timerCallback()
{
    const auto on = parameter.get();

    if (on != displayed)
    {
        displayed = on;
        repaint();
    }
}

void DelayAudioProcessorEditor::StackSwitch::mouseDown (const juce::MouseEvent& event)
{
    const auto on = event.position.x >= static_cast<float> (getWidth()) * 0.5f;

    if (on == displayed)
        return;

    parameter.beginChangeGesture();
    parameter.setValueNotifyingHost (on ? 1.0f : 0.0f);
    parameter.endChangeGesture();

    displayed = on;
    repaint();
}

void DelayAudioProcessorEditor::StackSwitch::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const auto inset = bounds.reduced (3.0f);
    const auto halfWidth = inset.getWidth() * 0.5f;
    const auto selected = inset.withWidth (halfWidth)
                               .withX (displayed ? inset.getX() + halfWidth : inset.getX());

    g.setColour (TriadColours::panelEdge);
    g.fillRoundedRectangle (bounds, 8.0f);

    g.setColour (TriadColours::gold.withAlpha (0.18f));
    g.fillRoundedRectangle (selected, 6.0f);
    g.setColour (TriadColours::gold.withAlpha (0.85f));
    g.drawRoundedRectangle (selected, 6.0f, 1.0f);

    g.setFont (juce::FontOptions (12.0f, juce::Font::bold).withKerningFactor (0.16f));

    auto drawLabel = [&] (bool on, const juce::String& text)
    {
        const auto area = bounds.withWidth (bounds.getWidth() * 0.5f)
                                .withX (on ? bounds.getCentreX() : bounds.getX());
        g.setColour (on == displayed ? TriadColours::goldLight : TriadColours::textDim);
        g.drawText (text, area, juce::Justification::centred);
    };

    drawLabel (false, "SINGLE");
    drawLabel (true, "STACK");
}

DelayAudioProcessorEditor::DelayAudioProcessorEditor (DelayAudioProcessor& delayProcessor)
    : AudioProcessorEditor (&delayProcessor),
      header ("Delay", "Dotted eighth  /  host tempo", margin),
      analyzer (delayProcessor.inputTap, delayProcessor.outputTap, [&delayProcessor] { return delayProcessor.getSampleRate(); }),
      stack (delayProcessor),
      division   (delayProcessor.apvts, DelayDesign::divisionId, "Division",   ""),
      feedback   (delayProcessor.apvts, DelayDesign::feedbackId, "Feedback",   ""),
      mix        (delayProcessor.apvts, DelayDesign::mixId,      "Mix",        "%"),
      tone       (delayProcessor.apvts, DelayDesign::toneId,     "Tone",       " Hz"),
      modulation (delayProcessor.apvts, DelayDesign::modId,      "Modulation", "%")
{
    addAndMakeVisible (header);
    addAndMakeVisible (analyzer);
    addAndMakeVisible (stack);

    for (auto* knob : { &division, &feedback, &mix, &tone, &modulation })
    {
        addAndMakeVisible (knob->slider);
        addAndMakeVisible (knob->label);
    }

    // After adding children, so the look-and-feel change reaches them and the
    // sliders rebuild their text boxes with our colours
    setLookAndFeel (&lookAndFeel);

    setSize (editorWidth, editorHeight);
}

DelayAudioProcessorEditor::~DelayAudioProcessorEditor()
{
    setLookAndFeel (nullptr);
}

void DelayAudioProcessorEditor::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();

    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1a1917), 0.0f, 0.0f,
                                             juce::Colour (0xff0e0e0d), 0.0f, bounds.getBottom(), false));
    g.fillAll();

    const auto panel = controlsArea.toFloat().reduced (static_cast<float> (margin), 0.0f).withTrimmedBottom (static_cast<float> (margin));
    g.setColour (TriadColours::panel);
    g.fillRoundedRectangle (panel, 10.0f);
    g.setColour (TriadColours::panelEdge);
    g.drawRoundedRectangle (panel.reduced (0.5f), 10.0f, 1.0f);
}

void DelayAudioProcessorEditor::resized()
{
    auto area = getLocalBounds();

    header.setBounds (area.removeFromTop (headerHeight));
    area.removeFromTop (margin - 4);

    analyzer.setBounds (area.removeFromTop (200).reduced (margin, 0));
    area.removeFromTop (8);

    controlsArea = area;

    auto inner = controlsArea.reduced (margin, 0).withTrimmedBottom (margin);
    auto stackRow = inner.removeFromTop (44);
    stack.setBounds (stackRow.withSizeKeepingCentre (280, 32));

    auto knobs = inner.reduced (8, 6);
    const auto columnWidth = knobs.getWidth() / 5;

    for (auto* knob : { &division, &feedback, &mix, &tone, &modulation })
    {
        auto column = knobs.removeFromLeft (columnWidth).reduced (6, 0);
        knob->label.setBounds (column.removeFromTop (20));
        knob->slider.setBounds (column);
    }
}
