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
    label.setColour (juce::Label::textColourId, TriadTheme::get().palette().textDim);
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

    const auto& colours = triadPalette (*this);
    g.setColour (colours.modeTrack);
    g.fillRoundedRectangle (bounds, 8.0f);

    g.setColour (colours.gold.withAlpha (0.18f));
    g.fillRoundedRectangle (selected, 6.0f);
    g.setColour (colours.gold.withAlpha (0.85f));
    g.drawRoundedRectangle (selected, 6.0f, 1.0f);

    g.setFont (juce::FontOptions (12.0f, juce::Font::bold).withKerningFactor (0.16f));

    auto drawLabel = [&] (bool on, const juce::String& text)
    {
        const auto area = bounds.withWidth (bounds.getWidth() * 0.5f)
                                .withX (on ? bounds.getCentreX() : bounds.getX());
        g.setColour (on == displayed ? colours.goldLight : colours.modeOff);
        g.drawText (text, area, juce::Justification::centred);
    };

    drawLabel (false, "SINGLE");
    drawLabel (true, "STACK");
}

DelayAudioProcessorEditor::SyncSwitch::SyncSwitch (DelayAudioProcessor& delayProcessor)
    : parameter (*dynamic_cast<juce::AudioParameterBool*> (delayProcessor.apvts.getParameter (DelayDesign::syncId)))
{
    host = parameter.get();
    startTimerHz (30);
}

void DelayAudioProcessorEditor::SyncSwitch::timerCallback()
{
    const auto on = parameter.get();

    if (on != host)
    {
        host = on;
        repaint();
    }
}

void DelayAudioProcessorEditor::SyncSwitch::mouseDown (const juce::MouseEvent& event)
{
    const auto next = event.position.x < static_cast<float> (getWidth()) * 0.5f;

    if (next == host)
        return;

    parameter.beginChangeGesture();
    parameter.setValueNotifyingHost (next ? 1.0f : 0.0f);
    parameter.endChangeGesture();

    host = next;
    repaint();
}

void DelayAudioProcessorEditor::SyncSwitch::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const auto inset = bounds.reduced (3.0f);
    const auto halfWidth = inset.getWidth() * 0.5f;
    const auto selected = inset.withWidth (halfWidth)
                               .withX (host ? inset.getX() : inset.getX() + halfWidth);

    const auto& colours = triadPalette (*this);
    g.setColour (colours.modeTrack);
    g.fillRoundedRectangle (bounds, 8.0f);

    g.setColour (colours.gold.withAlpha (0.18f));
    g.fillRoundedRectangle (selected, 6.0f);
    g.setColour (colours.gold.withAlpha (0.85f));
    g.drawRoundedRectangle (selected, 6.0f, 1.0f);

    g.setFont (juce::FontOptions (12.0f, juce::Font::bold).withKerningFactor (0.16f));

    auto drawLabel = [&] (bool isHost, const juce::String& text)
    {
        const auto area = bounds.withWidth (bounds.getWidth() * 0.5f)
                                .withX (isHost ? bounds.getX() : bounds.getCentreX());
        g.setColour (isHost == host ? colours.goldLight : colours.modeOff);
        g.drawText (text, area, juce::Justification::centred);
    };

    drawLabel (true, "HOST");
    drawLabel (false, "TAP");
}

DelayAudioProcessorEditor::TapPad::TapPad (DelayAudioProcessor& delayProcessor)
    : processor (delayProcessor),
      sync (*dynamic_cast<juce::AudioParameterBool*> (delayProcessor.apvts.getParameter (DelayDesign::syncId)))
{
    shownBpm = processor.getAppliedBpm();
    startTimerHz (30);
}

void DelayAudioProcessorEditor::TapPad::timerCallback()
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

void DelayAudioProcessorEditor::TapPad::mouseDown (const juce::MouseEvent&)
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

        // The switch is the way back to the host. A completed tap selects Tap.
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

void DelayAudioProcessorEditor::TapPad::paint (juce::Graphics& g)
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

    g.setFont (juce::FontOptions (12.0f, juce::Font::bold).withKerningFactor (0.16f));
    g.setColour (colours.goldLight);

    auto text = bounds.withTrimmedLeft (20.0f).withTrimmedRight (6.0f);
    g.drawText ("TAP", text.removeFromLeft (text.getWidth() * 0.46f), juce::Justification::centredLeft);
    g.drawText (juce::String (juce::roundToInt (shownBpm)), text, juce::Justification::centredRight);
}

DelayAudioProcessorEditor::DelayAudioProcessorEditor (DelayAudioProcessor& delayProcessor)
    : AudioProcessorEditor (&delayProcessor),
      header ("Delay", "Dotted eighth  /  host tempo", margin),
      analyzer (delayProcessor.inputTap, delayProcessor.outputTap, [&delayProcessor] { return delayProcessor.getSampleRate(); }),
      stack (delayProcessor),
      sync (delayProcessor),
      tap (delayProcessor),
      division   (delayProcessor.apvts, DelayDesign::divisionId, "Division",   ""),
      feedback   (delayProcessor.apvts, DelayDesign::feedbackId, "Feedback",   ""),
      mix        (delayProcessor.apvts, DelayDesign::mixId,      "Mix",        "%"),
      tone       (delayProcessor.apvts, DelayDesign::toneId,     "Tone",       " Hz"),
      modulation (delayProcessor.apvts, DelayDesign::modId,      "Modulation", "%")
{
    addAndMakeVisible (header);
    addAndMakeVisible (analyzer);
    addAndMakeVisible (stack);
    addAndMakeVisible (sync);
    addAndMakeVisible (tap);

    for (auto* knob : { &division, &feedback, &mix, &tone, &modulation })
    {
        addAndMakeVisible (knob->slider);
        addAndMakeVisible (knob->label);
    }

    // After adding children, so the look-and-feel change reaches them and the
    // sliders rebuild their text boxes with our colours
    delayTime.setJustificationType (juce::Justification::centred);
    delayTime.setFont (juce::FontOptions (14.0f, juce::Font::bold).withKerningFactor (0.08f));
    addAndMakeVisible (delayTime);

    setLookAndFeel (&lookAndFeel);
    lookAndFeel.attach (*this);

    setSize (editorWidth, editorHeight);
    startTimerHz (30);
    timerCallback();
}

DelayAudioProcessorEditor::~DelayAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void DelayAudioProcessorEditor::timerCallback()
{
    auto& delay = static_cast<DelayAudioProcessor&> (*getAudioProcessor());
    const auto divisionValue = delay.apvts.getRawParameterValue (DelayDesign::divisionId);
    const auto stackValue = delay.apvts.getRawParameterValue (DelayDesign::stackId);
    const auto ms = DelayDesign::delayMilliseconds (divisionValue != nullptr ? divisionValue->load() : 0.0f,
                                                    stackValue != nullptr && stackValue->load() >= 0.5f,
                                                    delay.getAppliedBpm());
    delayTime.setText (juce::String (ms) + " ms", juce::dontSendNotification);
}

void DelayAudioProcessorEditor::lookAndFeelChanged()
{
    const auto dim = triadPalette (*this).textDim;

    for (auto* knob : { &division, &feedback, &mix, &tone, &modulation })
        knob->label.setColour (juce::Label::textColourId, dim);

    delayTime.setColour (juce::Label::textColourId, triadPalette (*this).goldLight);
    juce::Component::lookAndFeelChanged();
}

void DelayAudioProcessorEditor::paint (juce::Graphics& g)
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

void DelayAudioProcessorEditor::resized()
{
    auto area = getLocalBounds();

    header.setBounds (area.removeFromTop (headerHeight));
    area.removeFromTop (margin - 4);

    analyzer.setBounds (area.removeFromTop (182).reduced (margin, 0));
    area.removeFromTop (6);

    controlsArea = area;

    auto inner = controlsArea.reduced (margin, 0).withTrimmedBottom (margin);
    delayTime.setBounds (inner.removeFromTop (18));
    auto stackRow = inner.removeFromTop (44);
    constexpr int rowHeight = 32;
    constexpr int stackWidth = 280;
    constexpr int syncWidth = 150;
    constexpr int tapWidth = 112;
    const auto controlY = stackRow.getY() + (stackRow.getHeight() - rowHeight) / 2;
    const auto stackX = stackRow.getCentreX() - stackWidth / 2;
    stack.setBounds (stackX, controlY, stackWidth, rowHeight);

    const auto syncX = stackRow.getX() + (stackX - stackRow.getX() - syncWidth) / 2;
    sync.setBounds (syncX, controlY, syncWidth, rowHeight);

    const auto right = stackX + stackWidth;
    const auto tapX = right + (stackRow.getRight() - right - tapWidth) / 2;
    tap.setBounds (tapX, controlY, tapWidth, rowHeight);

    auto knobs = inner.reduced (8, 6);
    const auto columnWidth = knobs.getWidth() / 5;

    for (auto* knob : { &division, &feedback, &mix, &tone, &modulation })
    {
        auto column = knobs.removeFromLeft (columnWidth).reduced (6, 0);
        knob->label.setBounds (column.removeFromTop (20));
        knob->slider.setBounds (column);
    }
}
