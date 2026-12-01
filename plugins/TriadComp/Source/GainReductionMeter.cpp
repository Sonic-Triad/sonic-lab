#include "GainReductionMeter.h"

namespace
{
    constexpr float rangeDb = 24.0f;
    constexpr float releaseDbPerFrame = 1.5f;
    constexpr juce::uint32 decayIntervalMs = 30;
}

GainReductionMeter::GainReductionMeter (GainReductionTap& source)
    : tap (source)
{
    setOpaque (true);
    startTimerHz (30);
}

void GainReductionMeter::timerCallback()
{
    repaint();
}

void GainReductionMeter::ingest()
{
    int received = 0;

    tap.pullTrace ([this, &received] (const float* samples, int count)
    {
        for (int i = 0; i < count; ++i)
        {
            history[static_cast<size_t> (historyWrite)] = samples[i];
            historyWrite = (historyWrite + 1) % historySize;

            if (historyCount < historySize)
                ++historyCount;
        }

        received += count;
    });

    const auto now = juce::Time::getMillisecondCounter();

    if (received > 0)
    {
        displayedDb = tap.loadDb();
        lastChangeMs = now;
        return;
    }

    if (now - lastChangeMs >= decayIntervalMs)
    {
        displayedDb = juce::jmin (0.0f, displayedDb + releaseDbPerFrame);
        lastChangeMs = now;
    }
}

void GainReductionMeter::paint (juce::Graphics& g)
{
    ingest();

    const auto bounds = getLocalBounds().toFloat();
    const auto plot = bounds.reduced (1.0f);

    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1d1c19), 0.0f, plot.getY(),
                                             juce::Colour (0xff141413), 0.0f, plot.getBottom(), false));
    g.fillRoundedRectangle (plot, 8.0f);

    auto content = plot.reduced (12.0f, 6.0f);
    auto labelArea = content.removeFromLeft (28.0f);
    auto valueArea = content.removeFromRight (52.0f);
    const auto traceArea = content.reduced (8.0f, 0.0f);

    g.setColour (TriadColours::textDim);
    g.setFont (juce::FontOptions (12.0f, juce::Font::bold).withKerningFactor (0.14f));
    g.drawText ("GR", labelArea, juce::Justification::centredLeft);

    const auto shown = juce::jlimit (-rangeDb, 0.0f, displayedDb);
    g.setColour (TriadColours::text);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (juce::String (shown, 1), valueArea, juce::Justification::centredRight);

    const auto track = traceArea.withSizeKeepingCentre (traceArea.getWidth(), 6.0f);

    if (historyCount > 1)
    {
        juce::Path trace;
        const auto span = static_cast<float> (historyCount - 1);

        for (int i = 0; i < historyCount; ++i)
        {
            const auto index = (historyWrite - historyCount + i + historySize) % historySize;
            const auto gr = juce::jlimit (-rangeDb, 0.0f, history[static_cast<size_t> (index)]);
            const auto x = traceArea.getX() + traceArea.getWidth() * (static_cast<float> (i) / span);
            const auto y = juce::jmap (gr, 0.0f, -rangeDb, traceArea.getY(), traceArea.getBottom());
            const juce::Point<float> point { x, y };

            if (i == 0)
                trace.startNewSubPath (point);
            else
                trace.lineTo (point);
        }

        g.setColour (TriadColours::gold.withAlpha (0.45f));
        g.strokePath (trace, juce::PathStrokeType (1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.fillRoundedRectangle (track, 2.0f);

    const auto amount = shown / -rangeDb;
    if (amount > 0.0f)
    {
        auto filled = track;
        filled.setWidth (track.getWidth() * amount);
        g.setGradientFill (juce::ColourGradient (TriadColours::goldLight, filled.getX(), filled.getY(),
                                                 TriadColours::goldDark, filled.getRight(), filled.getBottom(), false));
        g.fillRoundedRectangle (filled, 2.0f);
    }

    g.setColour (TriadColours::panelEdge);
    g.drawRoundedRectangle (plot, 8.0f, 1.0f);
}
