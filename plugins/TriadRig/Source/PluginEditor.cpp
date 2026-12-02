#include "PluginEditor.h"

#include <cmath>

namespace
{
    constexpr int editorWidth  = 980;
    constexpr int editorHeight = 720;
    constexpr int margin       = 16;
    constexpr int headerHeight = 72;

    constexpr float minFreq = 20.0f;
    constexpr float maxFreq = 20000.0f;
    constexpr float curveRangeDb = 18.0f;
}

RigAudioProcessorEditor::Knob::Knob (juce::AudioProcessorValueTreeState& state,
                                    const juce::String& paramId,
                                    const juce::String& name,
                                    const juce::String& suffix,
                                    int textBoxWidth)
    : slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow),
      attachment (state, paramId, slider)
{
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, textBoxWidth, 16);
    slider.setTextValueSuffix (suffix);
    slider.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);

    label.setText (name.toUpperCase(), juce::dontSendNotification);
    label.setFont (juce::FontOptions (11.0f, juce::Font::bold).withKerningFactor (0.12f));
    label.setColour (juce::Label::textColourId, TriadTheme::get().palette().textDim);
    label.setJustificationType (juce::Justification::centred);
}

RigAudioProcessorEditor::BypassPill::BypassPill (juce::AudioProcessorValueTreeState& state, const char* paramId)
    : parameter (*dynamic_cast<juce::AudioParameterBool*> (state.getParameter (paramId)))
{
    bypassed = parameter.get();
    startTimerHz (30);
}

void RigAudioProcessorEditor::BypassPill::timerCallback()
{
    const auto on = parameter.get();

    if (on != bypassed)
    {
        bypassed = on;
        repaint();
    }
}

void RigAudioProcessorEditor::BypassPill::mouseDown (const juce::MouseEvent&)
{
    const auto next = ! parameter.get();

    parameter.beginChangeGesture();
    parameter.setValueNotifyingHost (next ? 1.0f : 0.0f);
    parameter.endChangeGesture();

    bypassed = next;
    repaint();
}

void RigAudioProcessorEditor::BypassPill::paint (juce::Graphics& g)
{
    const auto& colours = triadPalette (*this);
    const auto bounds = getLocalBounds().toFloat();

    g.setColour (colours.modeTrack);
    g.fillRoundedRectangle (bounds, 8.0f);

    if (bypassed)
    {
        g.setColour (colours.gold.withAlpha (0.18f));
        g.fillRoundedRectangle (bounds.reduced (2.0f), 6.0f);
        g.setColour (colours.gold.withAlpha (0.85f));
        g.drawRoundedRectangle (bounds.reduced (2.0f), 6.0f, 1.0f);
    }

    g.setFont (juce::FontOptions (11.0f, juce::Font::bold).withKerningFactor (0.14f));
    g.setColour (bypassed ? colours.goldLight : colours.modeOff);
    g.drawText ("BYPASS", bounds, juce::Justification::centred);
}

RigAudioProcessorEditor::Segment::Segment (juce::AudioProcessorValueTreeState& state, const char* paramId,
                                          juce::String left, juce::String right, float leftRaw, float rightRaw)
    : parameter (*dynamic_cast<juce::RangedAudioParameter*> (state.getParameter (paramId))),
      leftText (std::move (left)),
      rightText (std::move (right)),
      leftNorm (parameter.convertTo0to1 (leftRaw)),
      rightNorm (parameter.convertTo0to1 (rightRaw)),
      shown (parameter.getValue())
{
    startTimerHz (30);
}

bool RigAudioProcessorEditor::Segment::leftSelected() const noexcept
{
    return std::abs (shown - leftNorm) <= std::abs (shown - rightNorm);
}

void RigAudioProcessorEditor::Segment::timerCallback()
{
    const auto value = parameter.getValue();

    if (std::abs (value - shown) > 0.001f)
    {
        shown = value;
        repaint();
    }
}

void RigAudioProcessorEditor::Segment::mouseDown (const juce::MouseEvent& event)
{
    const auto chooseLeft = event.position.x < static_cast<float> (getWidth()) * 0.5f;
    const auto next = chooseLeft ? leftNorm : rightNorm;

    if (std::abs (next - shown) < 0.001f)
        return;

    parameter.beginChangeGesture();
    parameter.setValueNotifyingHost (next);
    parameter.endChangeGesture();

    shown = next;
    repaint();
}

void RigAudioProcessorEditor::Segment::paint (juce::Graphics& g)
{
    const auto& colours = triadPalette (*this);
    const auto bounds = getLocalBounds().toFloat();
    const auto inset = bounds.reduced (3.0f);
    const auto halfWidth = inset.getWidth() * 0.5f;
    const auto onLeft = leftSelected();
    const auto selected = inset.withWidth (halfWidth)
                               .withX (onLeft ? inset.getX() : inset.getX() + halfWidth);

    g.setColour (colours.modeTrack);
    g.fillRoundedRectangle (bounds, 8.0f);
    g.setColour (colours.gold.withAlpha (0.18f));
    g.fillRoundedRectangle (selected, 6.0f);
    g.setColour (colours.gold.withAlpha (0.85f));
    g.drawRoundedRectangle (selected, 6.0f, 1.0f);

    g.setFont (juce::FontOptions (11.0f, juce::Font::bold).withKerningFactor (0.12f));

    auto drawLabel = [&] (bool isLeft, const juce::String& text)
    {
        const auto area = bounds.withWidth (bounds.getWidth() * 0.5f)
                                .withX (isLeft ? bounds.getX() : bounds.getCentreX());
        g.setColour (isLeft == onLeft ? colours.goldLight : colours.modeOff);
        g.drawText (text, area, juce::Justification::centred);
    };

    drawLabel (true, leftText);
    drawLabel (false, rightText);
}

RigAudioProcessorEditor::TapPad::TapPad (RigAudioProcessor& rig)
    : processor (rig),
      sync (*dynamic_cast<juce::AudioParameterBool*> (rig.apvts.getParameter (RigIds::dlySync)))
{
    shownBpm = processor.getAppliedBpm();
    startTimerHz (30);
}

void RigAudioProcessorEditor::TapPad::timerCallback()
{
    const auto now = juce::Time::getMillisecondCounterHiRes();
    const auto lit = now < blinkUntilMs;
    const auto bpm = processor.getAppliedBpm();

    if (lit != blinking || std::abs (bpm - shownBpm) > 0.05f)
    {
        blinking = lit;
        shownBpm = bpm;
        repaint();
    }
}

void RigAudioProcessorEditor::TapPad::mouseDown (const juce::MouseEvent&)
{
    const auto now = juce::Time::getMillisecondCounterHiRes();
    blinkUntilMs = now + 100.0;
    blinking = true;

    if (count == 0 || now - lastMs > DelayDesign::tapResetMs)
    {
        count = 1;
        times[0] = now;
    }
    else
    {
        if (count < DelayDesign::tapHistory)
        {
            times[static_cast<size_t> (count)] = now;
            ++count;
        }
        else
        {
            for (int index = 1; index < DelayDesign::tapHistory; ++index)
                times[static_cast<size_t> (index - 1)] = times[static_cast<size_t> (index)];

            times[DelayDesign::tapHistory - 1] = now;
        }

        auto sum = 0.0;

        for (int index = 1; index < count; ++index)
            sum += times[static_cast<size_t> (index)] - times[static_cast<size_t> (index - 1)];

        const auto meanSeconds = (sum / static_cast<double> (count - 1)) / 1000.0;
        processor.setTappedBpm (static_cast<float> (DelayDesign::clampBpm (60.0 / meanSeconds)));

        if (sync.get())
        {
            sync.beginChangeGesture();
            sync.setValueNotifyingHost (0.0f);
            sync.endChangeGesture();
        }
    }

    lastMs = now;
    repaint();
}

void RigAudioProcessorEditor::TapPad::paint (juce::Graphics& g)
{
    const auto& colours = triadPalette (*this);
    const auto bounds = getLocalBounds().toFloat();

    g.setColour (colours.modeTrack);
    g.fillRoundedRectangle (bounds, 8.0f);
    g.setColour (sync.get() ? colours.gold.withAlpha (0.45f)
                            : colours.gold.withAlpha (0.85f));
    g.drawRoundedRectangle (bounds.reduced (0.5f), 8.0f, 1.0f);

    const auto led = juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ 12.0f, bounds.getCentreY() });

    if (blinking)
        g.setColour (colours.goldLight);
    else if (! sync.get())
        g.setColour (colours.gold);
    else
        g.setColour (colours.ledIdle);

    g.fillEllipse (led);

    g.setFont (juce::FontOptions (11.0f, juce::Font::bold).withKerningFactor (0.12f));
    g.setColour (colours.goldLight);

    auto text = bounds.withTrimmedLeft (18.0f).withTrimmedRight (4.0f);
    g.drawText ("TAP", text.removeFromLeft (text.getWidth() * 0.42f), juce::Justification::centredLeft);
    g.drawText (juce::String (juce::roundToInt (shownBpm)), text, juce::Justification::centredRight);
}

RigAudioProcessorEditor::ResponseCurve::ResponseCurve (RigAudioProcessor& rig)
    : processor (rig)
{
    setInterceptsMouseClicks (false, false);
    startTimerHz (30);
}

void RigAudioProcessorEditor::ResponseCurve::timerCallback()
{
    repaint();
}

void RigAudioProcessorEditor::ResponseCurve::paint (juce::Graphics& g)
{
    auto sampleRate = processor.getSampleRate();

    if (sampleRate <= 0.0)
        sampleRate = 48000.0;

    const auto load = [&] (const char* id)
    {
        if (auto* param = processor.apvts.getRawParameterValue (id))
            return param->load();

        return 0.0f;
    };

    const EqDesign::MagnitudeCurve response (sampleRate,
                                             load (RigIds::eqLowCut),
                                             load (RigIds::eqBody),
                                             load (RigIds::eqMidFreq),
                                             load (RigIds::eqMidGain),
                                             load (RigIds::eqAir),
                                             load (RigIds::eqLevel));

    const auto plot = getLocalBounds().toFloat().reduced (1.0f);
    const auto columns = juce::roundToInt (plot.getWidth());

    if (columns <= 0 || plot.getHeight() <= 1.0f)
        return;

    juce::Graphics::ScopedSaveState state (g);
    juce::Path clip;
    clip.addRoundedRectangle (plot, 6.0f);
    g.reduceClipRegion (clip);

    const auto& colours = triadPalette (*this);
    g.setColour (colours.plotTop);
    g.fillRoundedRectangle (plot, 6.0f);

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
    g.strokePath (path, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (colours.goldLight);
    g.strokePath (path, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

RigAudioProcessorEditor::Cell::Cell (juce::String cellNumber, juce::String cellTitle,
                                    juce::AudioProcessorValueTreeState& state, const char* bypassId)
    : number (std::move (cellNumber)),
      title (std::move (cellTitle)),
      bypass (state, bypassId)
{
    addAndMakeVisible (bypass);
}

void RigAudioProcessorEditor::Cell::paint (juce::Graphics& g)
{
    const auto& colours = triadPalette (*this);
    const auto bounds = getLocalBounds().toFloat();

    g.setColour (colours.panel);
    g.fillRoundedRectangle (bounds, 10.0f);
    g.setColour (colours.panelEdge);
    g.drawRoundedRectangle (bounds.reduced (0.5f), 10.0f, 1.0f);

    auto row = getLocalBounds().reduced (12, 8).removeFromTop (28);
    row.removeFromRight (92);

    g.setFont (juce::FontOptions (13.0f, juce::Font::bold).withKerningFactor (0.08f));
    g.setColour (colours.goldLight);
    g.drawText (number, row.removeFromLeft (16), juce::Justification::centredLeft);

    g.setColour (colours.text);
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold).withKerningFactor (0.14f));
    g.drawText (title, row, juce::Justification::centredLeft);
}

void RigAudioProcessorEditor::Cell::resized()
{
    auto area = getLocalBounds().reduced (12, 8);
    auto headerRow = area.removeFromTop (28);
    bypass.setBounds (headerRow.removeFromRight (84).reduced (0, 2));
    area.removeFromTop (6);
    contentArea = area;
}

void RigAudioProcessorEditor::placeKnobs (juce::Rectangle<int> row, std::initializer_list<Knob*> knobs)
{
    if (knobs.size() == 0)
        return;

    const auto columnWidth = row.getWidth() / static_cast<int> (knobs.size());

    for (auto* knob : knobs)
    {
        auto column = row.removeFromLeft (columnWidth).reduced (3, 0);
        knob->label.setBounds (column.removeFromTop (15));
        knob->slider.setBounds (column);
    }
}

RigAudioProcessorEditor::RigAudioProcessorEditor (RigAudioProcessor& rig)
    : AudioProcessorEditor (&rig),
      header ("Rig", "Overdrive, EQ, comp, delay", margin),
      analyzer (rig.inputTap, rig.outputTap, [&rig] { return rig.getSampleRate(); }),
      overdriveCell ("1", "OVERDRIVE", rig.apvts, RigIds::odBypass),
      eqCell ("2", "EQ", rig.apvts, RigIds::eqBypass),
      compCell ("3", "COMP", rig.apvts, RigIds::compBypass),
      delayCell ("4", "DELAY", rig.apvts, RigIds::dlyBypass),
      curve (rig),
      meter (rig.gainReductionTap),
      mode (rig.apvts, RigIds::compMode, "STRUM", "SUSTAIN", 0.0f, 1.0f),
      stack (rig.apvts, RigIds::dlyStack, "SINGLE", "STACK", 0.0f, 1.0f),
      sync (rig.apvts, RigIds::dlySync, "HOST", "TAP", 1.0f, 0.0f),
      tap (rig),
      odDrive (rig.apvts, RigIds::odDrive, "Drive", "%", 64),
      odTone (rig.apvts, RigIds::odTone, "Tone", "%", 64),
      odLevel (rig.apvts, RigIds::odLevel, "Level", " dB", 64),
      eqLowCut (rig.apvts, RigIds::eqLowCut, "Low Cut", " Hz", 64),
      eqBody (rig.apvts, RigIds::eqBody, "Body", " dB", 64),
      eqMidFreq (rig.apvts, RigIds::eqMidFreq, "Mid Freq", " Hz", 64),
      eqMid (rig.apvts, RigIds::eqMidGain, "Mid", " dB", 64),
      eqAir (rig.apvts, RigIds::eqAir, "Air", " dB", 64),
      eqLevel (rig.apvts, RigIds::eqLevel, "Level", " dB", 64),
      squeeze (rig.apvts, RigIds::compSqueeze, "Squeeze", "%", 64),
      blend (rig.apvts, RigIds::compBlend, "Blend", "%", 64),
      level (rig.apvts, RigIds::compLevel, "Level", " dB", 64),
      division (rig.apvts, RigIds::dlyDivision, "Division", "", 58),
      feedback (rig.apvts, RigIds::dlyFeedback, "Feedback", "", 58),
      mix (rig.apvts, RigIds::dlyMix, "Mix", "%", 58),
      tone (rig.apvts, RigIds::dlyTone, "Tone", " Hz", 58),
      modulation (rig.apvts, RigIds::dlyMod, "Mod", "%", 58)
{
    addAndMakeVisible (header);
    addAndMakeVisible (analyzer);

    for (auto* cell : { &overdriveCell, &eqCell, &compCell, &delayCell })
        addAndMakeVisible (cell);

    addAndMakeVisible (curve);
    addAndMakeVisible (meter);
    addAndMakeVisible (mode);
    addAndMakeVisible (stack);
    addAndMakeVisible (sync);
    addAndMakeVisible (tap);

    for (auto* knob : { &odDrive, &odTone, &odLevel,
                        &eqLowCut, &eqBody, &eqMidFreq, &eqMid, &eqAir, &eqLevel,
                        &squeeze, &blend, &level,
                        &division, &feedback, &mix, &tone, &modulation })
    {
        addAndMakeVisible (knob->slider);
        addAndMakeVisible (knob->label);
    }

    setLookAndFeel (&lookAndFeel);
    lookAndFeel.attach (*this);
    setSize (editorWidth, editorHeight);
}

RigAudioProcessorEditor::~RigAudioProcessorEditor()
{
    setLookAndFeel (nullptr);
}

void RigAudioProcessorEditor::lookAndFeelChanged()
{
    const auto dim = triadPalette (*this).textDim;

    for (auto* knob : { &odDrive, &odTone, &odLevel,
                        &eqLowCut, &eqBody, &eqMidFreq, &eqMid, &eqAir, &eqLevel,
                        &squeeze, &blend, &level,
                        &division, &feedback, &mix, &tone, &modulation })
        knob->label.setColour (juce::Label::textColourId, dim);

    juce::Component::lookAndFeelChanged();
}

void RigAudioProcessorEditor::paint (juce::Graphics& g)
{
    const auto& colours = triadPalette (*this);
    const auto bounds = getLocalBounds().toFloat();

    g.setGradientFill (juce::ColourGradient (colours.editorTop, 0.0f, 0.0f,
                                             colours.editorBottom, 0.0f, bounds.getBottom(), false));
    g.fillAll();
}

void RigAudioProcessorEditor::resized()
{
    auto area = getLocalBounds();
    header.setBounds (area.removeFromTop (headerHeight));
    area.removeFromTop (8);
    analyzer.setBounds (area.removeFromTop (128).reduced (margin, 0));
    area.removeFromTop (8);

    auto grid = area.reduced (margin, 0).withTrimmedBottom (margin);
    constexpr int gap = 10;
    const auto rowHeight = (grid.getHeight() - gap) / 2;
    auto top = grid.removeFromTop (rowHeight);
    grid.removeFromTop (gap);

    const auto topColumn = (top.getWidth() - gap) / 2;
    overdriveCell.setBounds (top.removeFromLeft (topColumn));
    top.removeFromLeft (gap);
    eqCell.setBounds (top);

    const auto bottomColumn = (grid.getWidth() - gap) / 2;
    compCell.setBounds (grid.removeFromLeft (bottomColumn));
    grid.removeFromLeft (gap);
    delayCell.setBounds (grid);

    auto inCell = [] (const Cell& cell)
    {
        return cell.content().translated (cell.getX(), cell.getY());
    };

    placeKnobs (inCell (overdriveCell), { &odDrive, &odTone, &odLevel });

    auto eqArea = inCell (eqCell);
    curve.setBounds (eqArea.removeFromTop (56));
    eqArea.removeFromTop (4);
    const auto eqRow = eqArea.getHeight() / 2;
    placeKnobs (eqArea.removeFromTop (eqRow), { &eqLowCut, &eqBody, &eqMidFreq });
    placeKnobs (eqArea, { &eqMid, &eqAir, &eqLevel });

    auto compArea = inCell (compCell);
    mode.setBounds (compArea.removeFromTop (30).reduced (36, 0));
    compArea.removeFromTop (6);
    meter.setBounds (compArea.removeFromTop (40));
    compArea.removeFromTop (4);
    placeKnobs (compArea, { &squeeze, &blend, &level });

    auto delayArea = inCell (delayCell);
    auto switchRow = delayArea.removeFromTop (32);
    const auto switchGap = 6;
    const auto tapWidth = 108;
    const auto remaining = switchRow.getWidth() - tapWidth - switchGap * 2;
    const auto stackWidth = remaining * 3 / 5;
    stack.setBounds (switchRow.removeFromLeft (stackWidth));
    switchRow.removeFromLeft (switchGap);
    sync.setBounds (switchRow.removeFromLeft (remaining - stackWidth));
    switchRow.removeFromLeft (switchGap);
    tap.setBounds (switchRow);
    delayArea.removeFromTop (4);
    placeKnobs (delayArea, { &division, &feedback, &mix, &tone, &modulation });
}
