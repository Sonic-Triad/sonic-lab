#include "PluginEditor.h"
#include <triad_dsp/EqDesign.h>

namespace
{
    constexpr int editorWidth  = 720;
    constexpr int editorHeight = 640;
    constexpr int margin       = 20;
    constexpr int headerHeight = 72;

    constexpr float minFreq = 20.0f;
    constexpr float maxFreq = 20000.0f;
    constexpr float curveRangeDb = 18.0f;
}

EqAudioProcessorEditor::Knob::Knob (juce::AudioProcessorValueTreeState& state,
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

EqAudioProcessorEditor::ResponseCurve::ResponseCurve (EqAudioProcessor& p)
    : processor (p)
{
    setInterceptsMouseClicks (false, false);
    startTimerHz (30);
}

void EqAudioProcessorEditor::ResponseCurve::timerCallback()
{
    repaint();
}

void EqAudioProcessorEditor::ResponseCurve::paint (juce::Graphics& g)
{
    auto sampleRate = processor.getSampleRate();

    if (sampleRate <= 0.0)
        sampleRate = 48000.0;

    const auto load = [] (std::atomic<float>* param) { return param != nullptr ? param->load() : 0.0f; };

    const EqDesign::MagnitudeCurve response (sampleRate,
                                             load (processor.apvts.getRawParameterValue (EqDesign::lowCutId)),
                                             load (processor.apvts.getRawParameterValue (EqDesign::bodyId)),
                                             load (processor.apvts.getRawParameterValue (EqDesign::midFreqId)),
                                             load (processor.apvts.getRawParameterValue (EqDesign::midGainId)),
                                             load (processor.apvts.getRawParameterValue (EqDesign::airId)),
                                             load (processor.apvts.getRawParameterValue (EqDesign::levelId)));

    const auto plot = getLocalBounds().toFloat().reduced (1.0f);
    const auto columns = juce::roundToInt (plot.getWidth());

    if (columns <= 0 || plot.getHeight() <= 1.0f)
        return;

    juce::Graphics::ScopedSaveState state (g);

    juce::Path clip;
    clip.addRoundedRectangle (plot, 8.0f);
    g.reduceClipRegion (clip);

    const auto& colours = triadPalette (*this);
    const auto midY = plot.getCentreY();
    g.setColour (colours.eqZero);
    g.drawHorizontalLine (juce::roundToInt (midY), plot.getX(), plot.getRight());

    const auto ratio = maxFreq / minFreq;
    juce::Path path;

    for (int x = 0; x <= columns; ++x)
    {
        const auto proportion = static_cast<float> (x) / static_cast<float> (columns);
        const auto freq = minFreq * std::pow (ratio, proportion);
        const auto db = juce::jlimit (-curveRangeDb, curveRangeDb, response.decibelsAt (freq));
        const auto y = juce::jmap (db, curveRangeDb, -curveRangeDb, plot.getY(), plot.getBottom());
        const juce::Point<float> point { plot.getX() + static_cast<float> (x), y };

        if (x == 0)
            path.startNewSubPath (point);
        else
            path.lineTo (point);
    }

    g.setColour (colours.eqHalo);
    g.strokePath (path, juce::PathStrokeType (3.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (colours.goldLight);
    g.strokePath (path, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

EqAudioProcessorEditor::EqAudioProcessorEditor (EqAudioProcessor& p)
    : AudioProcessorEditor (&p),
      header ("EQ", "Low cut  /  body, mid, air", margin),
      analyzer (p.inputTap, p.outputTap, [&p] { return p.getSampleRate(); }),
      curve (p),
      lowCut  (p.apvts, EqDesign::lowCutId,  "Low Cut",  " Hz"),
      body    (p.apvts, EqDesign::bodyId,    "Body",     " dB"),
      midFreq (p.apvts, EqDesign::midFreqId, "Mid Freq", " Hz"),
      mid     (p.apvts, EqDesign::midGainId, "Mid",      " dB"),
      air     (p.apvts, EqDesign::airId,     "Air",      " dB"),
      level   (p.apvts, EqDesign::levelId,   "Level",    " dB")
{
    addAndMakeVisible (header);
    addAndMakeVisible (analyzer);
    addAndMakeVisible (curve);

    for (auto* knob : { &lowCut, &body, &midFreq, &mid, &air, &level })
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

EqAudioProcessorEditor::~EqAudioProcessorEditor()
{
    setLookAndFeel (nullptr);
}

void EqAudioProcessorEditor::lookAndFeelChanged()
{
    const auto dim = triadPalette (*this).textDim;

    for (auto* knob : { &lowCut, &body, &midFreq, &mid, &air, &level })
        knob->label.setColour (juce::Label::textColourId, dim);

    juce::Component::lookAndFeelChanged();
}

void EqAudioProcessorEditor::paint (juce::Graphics& g)
{
    using namespace juce;

    const auto& colours = triadPalette (*this);
    const auto bounds = getLocalBounds().toFloat();

    g.setGradientFill (ColourGradient (colours.editorTop, 0.0f, 0.0f,
                                       colours.editorBottom, 0.0f, bounds.getBottom(), false));
    g.fillAll();

    const auto panel = controlsArea.toFloat().reduced (static_cast<float> (margin), 0.0f).withTrimmedBottom (static_cast<float> (margin));
    g.setColour (colours.panel);
    g.fillRoundedRectangle (panel, 10.0f);
    g.setColour (colours.panelEdge);
    g.drawRoundedRectangle (panel.reduced (0.5f), 10.0f, 1.0f);
}

void EqAudioProcessorEditor::resized()
{
    auto area = getLocalBounds();

    header.setBounds (area.removeFromTop (headerHeight));
    area.removeFromTop (margin - 4);

    analyzer.setBounds (area.removeFromTop (220).reduced (margin, 0));
    curve.setBounds (analyzer.getBounds());
    area.removeFromTop (margin - 4);

    controlsArea = area;

    auto rows = controlsArea.reduced (margin, 0).withTrimmedBottom (margin);
    const auto rowHeight = rows.getHeight() / 2;

    auto layoutRow = [] (juce::Rectangle<int> row, Knob& a, Knob& b, Knob& c)
    {
        row = row.reduced (24, 6);
        const auto columnWidth = row.getWidth() / 3;

        for (auto* knob : { &a, &b, &c })
        {
            auto column = row.removeFromLeft (columnWidth).reduced (12, 0);
            knob->label.setBounds (column.removeFromTop (18));
            knob->slider.setBounds (column);
        }
    };

    layoutRow (rows.removeFromTop (rowHeight), lowCut, body, midFreq);
    layoutRow (rows, mid, air, level);
}
