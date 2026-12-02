#pragma once

#include <array>

#include <juce_gui_basics/juce_gui_basics.h>

#include "../dsp/GainReductionTap.h"

// Paints from the tap directly, so a one-shot editor snapshot shows the trace
// without the snapshot tool knowing this component exists.
class GainReductionMeter final : public juce::Component,
                                 private juce::Timer
{
public:
    explicit GainReductionMeter (GainReductionTap&);

    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;
    void ingest();

    GainReductionTap& tap;

    static constexpr int historySize = 256;
    std::array<float, historySize> history {};
    int historyCount = 0;
    int historyWrite = 0;

    float displayedDb = 0.0f;
    juce::uint32 lastChangeMs = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GainReductionMeter)
};
