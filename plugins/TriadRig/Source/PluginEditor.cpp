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
                                    int textBoxWidth,
                                    int textBoxHeight,
                                    bool emphasis)
    : slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow),
      attachment (state, paramId, slider)
{
    if (emphasis)
        slider.getProperties().set ("triadEmphasis", true);

    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, textBoxWidth, textBoxHeight);
    slider.setTextValueSuffix (suffix);
    slider.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);

    label.setText (name.toUpperCase(), juce::dontSendNotification);
    label.setFont (juce::FontOptions (emphasis ? 12.5f : 11.0f, juce::Font::bold).withKerningFactor (0.12f));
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

RigAudioProcessorEditor::OutputMeter::OutputMeter (RigAudioProcessor& rig)
    : processor (rig)
{
    startTimerHz (30);
}

void RigAudioProcessorEditor::OutputMeter::timerCallback()
{
    repaint();
}

void RigAudioProcessorEditor::OutputMeter::ingest()
{
    const auto now = juce::Time::getMillisecondCounter();

    for (int channel = 0; channel < 2; ++channel)
    {
        const auto db = juce::jlimit (-48.0f, 0.0f,
                                      juce::Decibels::gainToDecibels (processor.takeOutputPeak (channel), -48.0f));

        if (db > levelDb[channel])
            levelDb[channel] = db;
        else
            levelDb[channel] = juce::jmax (db, levelDb[channel] - 2.4f);

        if (db >= holdDb[channel])
        {
            holdDb[channel] = db;
            holdMs[channel] = now;
        }
        else if (now - holdMs[channel] > 1000)
            holdDb[channel] = juce::jmax (db, holdDb[channel] - 1.2f);
    }

    clipped = processor.isOutputClipping();
}

void RigAudioProcessorEditor::OutputMeter::mouseDown (const juce::MouseEvent&)
{
    processor.resetOutputClip();
    clipped = false;
    repaint();
}

void RigAudioProcessorEditor::OutputMeter::paint (juce::Graphics& g)
{
    ingest();

    const auto& colours = triadPalette (*this);
    const auto bounds = getLocalBounds().toFloat();
    const auto plot = bounds.reduced (1.0f);

    g.setGradientFill (juce::ColourGradient (colours.plotTop, 0.0f, plot.getY(),
                                             colours.plotBottom, 0.0f, plot.getBottom(), false));
    g.fillRoundedRectangle (plot, 8.0f);

    auto content = plot.reduced (10.0f, 4.0f);
    auto clipArea = content.removeFromRight (46.0f);
    content.removeFromRight (6.0f);
    auto valueArea = content.removeFromRight (44.0f);
    content.removeFromRight (6.0f);

    const auto rowHeight = content.getHeight() * 0.5f;
    const auto louder = juce::jmax (levelDb[0], levelDb[1]);

    for (int channel = 0; channel < 2; ++channel)
    {
        auto row = content.removeFromTop (rowHeight).reduced (0.0f, 1.0f);
        g.setColour (colours.textDim);
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold).withKerningFactor (0.08f));
        g.drawText (channel == 0 ? "L" : "R", row.removeFromLeft (14.0f), juce::Justification::centredLeft);

        const auto track = row.withSizeKeepingCentre (row.getWidth(), 5.0f);
        g.setColour (colours.meterTrack);
        g.fillRoundedRectangle (track, 2.0f);

        const auto amount = (levelDb[channel] + 48.0f) / 48.0f;

        if (amount > 0.0f)
        {
            auto filled = track;
            filled.setWidth (track.getWidth() * amount);
            g.setGradientFill (juce::ColourGradient (colours.goldLight, filled.getX(), filled.getY(),
                                                     colours.goldDark, filled.getRight(), filled.getBottom(), false));
            g.fillRoundedRectangle (filled, 2.0f);
        }

        const auto holdX = track.getX() + track.getWidth() * ((holdDb[channel] + 48.0f) / 48.0f);
        g.setColour (colours.goldLight);
        g.fillRect (holdX - 1.0f, track.getY() - 1.0f, 2.0f, track.getHeight() + 2.0f);
    }

    g.setColour (clipped ? colours.goldLight : colours.ledIdle);
    g.fillRoundedRectangle (clipArea.reduced (1.0f), 5.0f);
    g.setColour (clipped ? colours.plotBottom : colours.textDim);
    g.setFont (juce::FontOptions (10.0f, juce::Font::bold).withKerningFactor (0.1f));
    g.drawText ("CLIP", clipArea, juce::Justification::centred);

    g.setColour (colours.text);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText (juce::String (louder, 1), valueArea, juce::Justification::centredRight);

    g.setColour (colours.panelEdge);
    g.drawRoundedRectangle (plot, 8.0f, 1.0f);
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

void RigAudioProcessorEditor::Cell::setNumber (juce::String next)
{
    if (number == next)
        return;

    number = std::move (next);
    repaint();
}

void RigAudioProcessorEditor::Cell::resized()
{
    auto area = getLocalBounds().reduced (12, 8);
    auto headerRow = area.removeFromTop (28);
    bypass.setBounds (headerRow.removeFromRight (84).reduced (0, 2));
    area.removeFromTop (6);
    contentArea = area;
}

void RigAudioProcessorEditor::placeKnobs (juce::Rectangle<int> row, std::initializer_list<Knob*> knobs, int labelHeight)
{
    if (knobs.size() == 0)
        return;

    const auto columnWidth = row.getWidth() / static_cast<int> (knobs.size());

    for (auto* knob : knobs)
    {
        auto column = row.removeFromLeft (columnWidth).reduced (2, 0);
        knob->label.setBounds (column.removeFromTop (labelHeight));
        knob->slider.setBounds (column);
    }
}

RigAudioProcessorEditor::RigAudioProcessorEditor (RigAudioProcessor& rig)
    : AudioProcessorEditor (&rig),
      header ("Rig", "Overdrive, EQ, comp, delay", margin),
      analyzer (rig.inputTap, rig.outputTap, [&rig] { return rig.getSampleRate(); }),
      outputMeter (rig),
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
      eqLowCut (rig.apvts, RigIds::eqLowCut, "Low Cut", " Hz", 96, 22, true),
      eqBody (rig.apvts, RigIds::eqBody, "Body", " dB", 96, 22, true),
      eqMidFreq (rig.apvts, RigIds::eqMidFreq, "Mid Freq", " Hz", 96, 22, true),
      eqMid (rig.apvts, RigIds::eqMidGain, "Mid", " dB", 96, 22, true),
      eqAir (rig.apvts, RigIds::eqAir, "Air", " dB", 96, 22, true),
      eqLevel (rig.apvts, RigIds::eqLevel, "Level", " dB", 96, 22, true),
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
    addAndMakeVisible (outputMeter);

    orderLabel.setText ("CHAIN", juce::dontSendNotification);
    orderLabel.setFont (juce::FontOptions (12.0f, juce::Font::bold).withKerningFactor (0.14f));
    orderLabel.setJustificationType (juce::Justification::centredRight);
    orderBox.addItem ("Overdrive  >  EQ  >  Comp  >  Delay", 1);
    orderBox.addItem ("Comp  >  Overdrive  >  EQ  >  Delay", 2);
    orderBox.addItem ("Overdrive  >  Comp  >  EQ  >  Delay", 3);
    orderBox.setScrollWheelEnabled (false);
    addAndMakeVisible (orderLabel);
    addAndMakeVisible (orderBox);

    for (auto* cell : { &overdriveCell, &eqCell, &compCell, &delayCell })
        addAndMakeVisible (cell);

    addAndMakeVisible (curve);
    addAndMakeVisible (meter);
    addAndMakeVisible (mode);
    addAndMakeVisible (stack);
    addAndMakeVisible (sync);
    addAndMakeVisible (tap);
    addAndMakeVisible (delayTime);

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
    orderAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (rig.apvts, RigIds::rigOrder, orderBox);
    setSize (editorWidth, editorHeight);
    startTimerHz (30);
    timerCallback();
}

RigAudioProcessorEditor::~RigAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void RigAudioProcessorEditor::styleOrderBox()
{
    const auto& colours = triadPalette (*this);
    orderLabel.setColour (juce::Label::textColourId, colours.textDim);
    orderBox.setColour (juce::ComboBox::backgroundColourId, colours.panel);
    orderBox.setColour (juce::ComboBox::textColourId, colours.text);
    orderBox.setColour (juce::ComboBox::outlineColourId, colours.panelEdge);
    orderBox.setColour (juce::ComboBox::arrowColourId, colours.goldLight);
    orderBox.setColour (juce::PopupMenu::backgroundColourId, colours.panel);
    orderBox.setColour (juce::PopupMenu::textColourId, colours.text);
    orderBox.setColour (juce::PopupMenu::highlightedBackgroundColourId, colours.gold.withAlpha (0.25f));
    orderBox.setColour (juce::PopupMenu::highlightedTextColourId, colours.goldLight);
}

void RigAudioProcessorEditor::timerCallback()
{
    auto& rig = static_cast<RigAudioProcessor&> (*getAudioProcessor());
    auto* choice = dynamic_cast<juce::AudioParameterChoice*> (rig.apvts.getParameter (RigIds::rigOrder));
    const auto index = choice != nullptr ? juce::jlimit (0, 2, choice->getIndex()) : 0;

    static constexpr const char* numbers[3][4] = {
        { "1", "2", "3", "4" },
        { "2", "3", "1", "4" },
        { "1", "3", "2", "4" }
    };

    overdriveCell.setNumber (numbers[index][0]);
    eqCell.setNumber (numbers[index][1]);
    compCell.setNumber (numbers[index][2]);
    delayCell.setNumber (numbers[index][3]);

    const auto divisionValue = rig.apvts.getRawParameterValue (RigIds::dlyDivision);
    const auto stackValue = rig.apvts.getRawParameterValue (RigIds::dlyStack);
    const auto ms = DelayDesign::delayMilliseconds (divisionValue != nullptr ? divisionValue->load() : 0.0f,
                                                    stackValue != nullptr && stackValue->load() >= 0.5f,
                                                    rig.getAppliedBpm());
    delayTime.setText (juce::String (ms) + " ms", juce::dontSendNotification);
}

void RigAudioProcessorEditor::lookAndFeelChanged()
{
    const auto dim = triadPalette (*this).textDim;

    for (auto* knob : { &odDrive, &odTone, &odLevel,
                        &eqLowCut, &eqBody, &eqMidFreq, &eqMid, &eqAir, &eqLevel,
                        &squeeze, &blend, &level,
                        &division, &feedback, &mix, &tone, &modulation })
        knob->label.setColour (juce::Label::textColourId, dim);

    styleOrderBox();
    delayTime.setColour (juce::Label::textColourId, triadPalette (*this).goldLight);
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
    area.removeFromTop (6);
    analyzer.setBounds (area.removeFromTop (68).reduced (margin, 0));
    area.removeFromTop (4);
    outputMeter.setBounds (area.removeFromTop (26).reduced (margin, 0));
    area.removeFromTop (4);

    auto orderRow = area.removeFromTop (28).reduced (margin, 0);
    auto orderCluster = orderRow.withSizeKeepingCentre (juce::jmin (520, orderRow.getWidth()), 26);
    orderLabel.setBounds (orderCluster.removeFromLeft (62));
    orderCluster.removeFromLeft (8);
    orderBox.setBounds (orderCluster);
    area.removeFromTop (6);

    auto grid = area.reduced (margin, 0).withTrimmedBottom (margin);
    constexpr int gap = 10;
    // 260 keeps the EQ rotary at the 144x46 slot under the 46px curve.
    constexpr int topRowHeight = 260;
    constexpr int bottomRowHeight = 220;
    auto top = grid.removeFromTop (topRowHeight);
    grid.removeFromTop (gap);
    auto bottom = grid.removeFromTop (bottomRowHeight);

    const auto topColumn = (top.getWidth() - gap) / 2;
    overdriveCell.setBounds (top.removeFromLeft (topColumn));
    top.removeFromLeft (gap);
    eqCell.setBounds (top);

    const auto bottomColumn = (bottom.getWidth() - gap) / 2;
    compCell.setBounds (bottom.removeFromLeft (bottomColumn));
    bottom.removeFromLeft (gap);
    delayCell.setBounds (bottom);

    auto inCell = [] (const Cell& cell)
    {
        return cell.content().translated (cell.getX(), cell.getY());
    };

    placeKnobs (inCell (overdriveCell), { &odDrive, &odTone, &odLevel });

    auto eqArea = inCell (eqCell);
    curve.setBounds (eqArea.removeFromTop (46));
    eqArea.removeFromTop (2);
    const auto eqRow = eqArea.getHeight() / 2;
    placeKnobs (eqArea.removeFromTop (eqRow), { &eqLowCut, &eqBody, &eqMidFreq }, 13);
    placeKnobs (eqArea, { &eqMid, &eqAir, &eqLevel }, 13);

    auto compArea = inCell (compCell);
    mode.setBounds (compArea.removeFromTop (30).reduced (36, 0));
    compArea.removeFromTop (6);
    meter.setBounds (compArea.removeFromTop (40));
    compArea.removeFromTop (4);
    placeKnobs (compArea, { &squeeze, &blend, &level });

    auto delayArea = inCell (delayCell);
    delayTime.setBounds (delayArea.removeFromTop (16));
    delayTime.setJustificationType (juce::Justification::centredLeft);
    delayTime.setFont (juce::FontOptions (12.0f, juce::Font::bold).withKerningFactor (0.06f));
    auto switchRow = delayArea.removeFromTop (30);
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
