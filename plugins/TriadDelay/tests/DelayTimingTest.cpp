#include "PluginProcessor.h"

#include <cmath>
#include <functional>
#include <iostream>
#include <vector>

namespace
{
    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 480;
    constexpr float timingToleranceSamples = 48.0f; // 1 ms

    int failures = 0;

    void fail (const std::string& message)
    {
        std::cerr << "FAIL: " << message << std::endl;
        ++failures;
    }

    bool setRaw (juce::AudioProcessor& processor, const char* id, float raw)
    {
        for (auto* parameter : processor.getParameters())
        {
            auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter);

            if (ranged != nullptr && ranged->paramID == id)
            {
                ranged->setValueNotifyingHost (ranged->convertTo0to1 (raw));
                return true;
            }
        }

        fail (std::string ("missing parameter ") + id);
        return false;
    }

    struct HostTempo : juce::AudioPlayHead
    {
        double bpm = DelayDesign::fallbackBpm;

        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setBpm (bpm);
            info.setIsPlaying (true);
            return info;
        }
    };

    struct Capture
    {
        std::vector<float> samples;
        bool finite = true;
        float maxAbs = 0.0f;
    };

    std::unique_ptr<DelayAudioProcessor> makeProcessor (int channels)
    {
        auto processor = std::unique_ptr<DelayAudioProcessor> (static_cast<DelayAudioProcessor*> (createPluginFilter()));
        processor->setPlayConfigDetails (channels, channels, sampleRate, blockSize);
        return processor;
    }

    Capture render (DelayAudioProcessor& processor, int channels, int totalSamples,
                    const std::function<float (int)>& source)
    {
        jassert (totalSamples % blockSize == 0);

        Capture capture;
        capture.samples.assign (static_cast<size_t> (channels * totalSamples), 0.0f);
        juce::AudioBuffer<float> buffer (channels, blockSize);
        juce::MidiBuffer midi;

        for (int done = 0; done < totalSamples; done += blockSize)
        {
            for (int channel = 0; channel < channels; ++channel)
                for (int index = 0; index < blockSize; ++index)
                    buffer.setSample (channel, index, source (done + index));

            processor.processBlock (buffer, midi);

            for (int channel = 0; channel < channels; ++channel)
            {
                for (int index = 0; index < blockSize; ++index)
                {
                    const auto sample = buffer.getSample (channel, index);
                    capture.samples[static_cast<size_t> (channel * totalSamples + done + index)] = sample;

                    if (! std::isfinite (sample))
                        capture.finite = false;

                    capture.maxAbs = juce::jmax (capture.maxAbs, std::abs (sample));
                }
            }
        }

        return capture;
    }

    float at (const Capture& capture, int channel, int totalSamples, int index)
    {
        return capture.samples[static_cast<size_t> (channel * totalSamples + index)];
    }

    int peakIndex (const Capture& capture, int channel, int totalSamples, int begin, int end)
    {
        auto bestIndex = begin;
        auto best = 0.0f;

        for (int index = begin; index < end; ++index)
        {
            const auto magnitude = std::abs (at (capture, channel, totalSamples, index));

            if (magnitude > best)
            {
                best = magnitude;
                bestIndex = index;
            }
        }

        return bestIndex;
    }

    float peakValue (const Capture& capture, int channel, int totalSamples, int begin, int end)
    {
        auto best = 0.0f;

        for (int index = begin; index < end; ++index)
            best = juce::jmax (best, std::abs (at (capture, channel, totalSamples, index)));

        return best;
    }

    void expectPeakAt (const Capture& capture, int channel, int totalSamples, int expected, const char* label)
    {
        // Skip the dry click at sample 0. With feedback at 0 the remaining peak is the repeat.
        const auto found = peakIndex (capture, channel, totalSamples, 1000, totalSamples);
        const auto error = std::abs (found - expected);

        if (error > timingToleranceSamples)
            fail (std::string (label) + " peak at " + std::to_string (found) + " expected " + std::to_string (expected));
    }

    void prepareRhythm (DelayAudioProcessor& processor, HostTempo& tempo, int division, float feedback, float mix, float toneHz, float mod, bool stack)
    {
        setRaw (processor, DelayDesign::divisionId, static_cast<float> (division));
        setRaw (processor, DelayDesign::feedbackId, feedback);
        setRaw (processor, DelayDesign::mixId, mix);
        setRaw (processor, DelayDesign::toneId, toneHz);
        setRaw (processor, DelayDesign::modId, mod);
        setRaw (processor, DelayDesign::stackId, stack ? 1.0f : 0.0f);
        processor.setPlayHead (&tempo);
        processor.prepareToPlay (sampleRate, blockSize);
    }

    void testTiming()
    {
        HostTempo tempo;
        tempo.bpm = 120.0;

        const auto dottedSamples = static_cast<int> (std::llround (DelayDesign::delaySeconds (0.75f, tempo.bpm) * sampleRate));
        const auto eighthSamples = static_cast<int> (std::llround (DelayDesign::delaySeconds (0.5f, tempo.bpm) * sampleRate));
        constexpr int total = 48000;

        {
            auto processor = makeProcessor (2);
            prepareRhythm (*processor, tempo, DelayDesign::divisionDotted, 0.0f, 1.0f, DelayDesign::maxToneHz, 0.0f, false);
            const auto capture = render (*processor, 2, total, [] (int index) { return index == 0 ? 1.0f : 0.0f; });

            if (! capture.finite)
                fail ("dotted-eighth impulse was not finite");

            expectPeakAt (capture, 0, total, dottedSamples, "dotted eighth");
        }

        {
            auto processor = makeProcessor (2);
            prepareRhythm (*processor, tempo, DelayDesign::divisionEighth, 0.0f, 1.0f, DelayDesign::maxToneHz, 0.0f, false);
            const auto capture = render (*processor, 2, total, [] (int index) { return index == 0 ? 1.0f : 0.0f; });
            expectPeakAt (capture, 0, total, eighthSamples, "eighth");
        }

        {
            auto processor = makeProcessor (2);
            prepareRhythm (*processor, tempo, DelayDesign::divisionDotted, 0.0f, 1.0f, DelayDesign::maxToneHz, 0.0f, true);
            const auto capture = render (*processor, 2, total, [] (int index) { return index == 0 ? 1.0f : 0.0f; });

            const auto leftEighth = peakValue (capture, 0, total, eighthSamples - 40, eighthSamples + 80);
            const auto leftDotted = peakValue (capture, 0, total, dottedSamples - 40, dottedSamples + 80);
            const auto rightEighth = peakValue (capture, 1, total, eighthSamples - 40, eighthSamples + 80);
            const auto rightDotted = peakValue (capture, 1, total, dottedSamples - 40, dottedSamples + 80);

            if (leftEighth < 0.01f || leftDotted < 0.01f || rightEighth < 0.01f || rightDotted < 0.01f)
                fail ("stack is missing an eighth or dotted-eighth repeat");

            if (leftEighth <= leftDotted)
                fail ("stack left should lean toward the eighth");

            if (rightDotted <= rightEighth)
                fail ("stack right should lean toward the dotted eighth");
        }
    }

    void testFeedbackDecay()
    {
        HostTempo tempo;
        tempo.bpm = 120.0;

        auto processor = makeProcessor (1);
        prepareRhythm (*processor, tempo, DelayDesign::divisionDotted, 0.5f, 1.0f, DelayDesign::maxToneHz, 0.0f, false);

        constexpr int burst = 960;
        constexpr int total = 48000;
        const auto delay = static_cast<int> (std::llround (DelayDesign::delaySeconds (0.75f, tempo.bpm) * sampleRate));
        const auto capture = render (*processor, 1, total, [] (int index)
        {
            if (index >= burst)
                return 0.0f;

            const auto phase = juce::MathConstants<double>::twoPi * 1000.0 * index / sampleRate;
            return static_cast<float> (std::sin (phase));
        });

        const auto first = peakValue (capture, 0, total, delay, delay + burst + 200);
        const auto second = peakValue (capture, 0, total, delay * 2, delay * 2 + burst + 200);
        const auto ratio = first > 1.0e-4f ? second / first : 0.0f;
        constexpr float low = 0.5f / 1.122018f;
        constexpr float high = 0.5f * 1.122018f;

        if (! capture.finite)
            fail ("feedback burst was not finite");

        if (ratio < low || ratio > high)
            fail ("second repeat ratio " + std::to_string (ratio) + " expected about 0.5");
    }

    void testNoRunaway()
    {
        HostTempo tempo;
        tempo.bpm = 80.0;

        auto processor = makeProcessor (1);
        prepareRhythm (*processor, tempo, DelayDesign::divisionQuarter, DelayDesign::maxFeedback, 1.0f, DelayDesign::maxToneHz, 0.0f, false);

        if (std::abs (processor->getTailLengthSeconds() - DelayDesign::tailSeconds) > 1.0e-6)
            fail ("tail length is not 8 seconds");

        if (processor->getLatencySamples() != 0)
            fail ("latency is not 0");

        constexpr int burst = 2400;
        constexpr int total = 48000 * 8;
        const auto capture = render (*processor, 1, total, [] (int index)
        {
            if (index >= burst)
                return 0.0f;

            const auto phase = juce::MathConstants<double>::twoPi * 1000.0 * index / sampleRate;
            return static_cast<float> (std::sin (phase));
        });

        // Nine trips around a 750 ms loop at a gain of 0.5 land near −53 dB at 7.5 s.
        // The next repeat would be at 8.25 s, so from 7.6 s the 8 s tail is under −60 dB.
        const auto lateEcho = peakValue (capture, 0, total, static_cast<int> (7.45 * sampleRate), static_cast<int> (7.58 * sampleRate));
        const auto tailPeak = peakValue (capture, 0, total, static_cast<int> (7.6 * sampleRate), total);

        if (! capture.finite)
            fail ("max-feedback burst was not finite");

        if (capture.maxAbs > 2.0f)
            fail ("max-feedback peak " + std::to_string (capture.maxAbs) + " was not limited");

        if (lateEcho > 0.004f)
            fail ("repeat at 7.5 s is " + std::to_string (lateEcho));

        if (tailPeak >= juce::Decibels::decibelsToGain (-60.0f))
            fail ("tail at 8 s is " + std::to_string (tailPeak));

        auto silent = makeProcessor (1);
        prepareRhythm (*silent, tempo, DelayDesign::divisionQuarter, DelayDesign::maxFeedback, 1.0f, DelayDesign::maxToneHz, 0.0f, false);
        const auto quiet = render (*silent, 1, blockSize * 4, [] (int) { return 0.0f; });

        if (! quiet.finite || quiet.maxAbs > 1.0e-6f)
            fail ("silence in did not stay silent: " + std::to_string (quiet.maxAbs));
    }

    void testTempoJump()
    {
        HostTempo tempo;
        tempo.bpm = 100.0;

        auto processor = makeProcessor (1);
        prepareRhythm (*processor, tempo, DelayDesign::divisionDotted, 0.4f, 1.0f, DelayDesign::maxToneHz, 0.25f, false);

        constexpr int first = 14400;
        constexpr int second = 24000;
        juce::AudioBuffer<float> buffer (1, blockSize);
        juce::MidiBuffer midi;
        auto finite = true;
        auto maxAbs = 0.0f;

        auto consume = [&] (int total)
        {
            for (int done = 0; done < total; done += blockSize)
            {
                for (int index = 0; index < blockSize; ++index)
                {
                    const auto n = done + index;
                    const auto phase = juce::MathConstants<double>::twoPi * 220.0 * n / sampleRate;
                    buffer.setSample (0, index, static_cast<float> (0.25 * std::sin (phase)));
                }

                processor->processBlock (buffer, midi);

                for (int index = 0; index < blockSize; ++index)
                {
                    const auto sample = buffer.getSample (0, index);

                    if (! std::isfinite (sample))
                        finite = false;

                    maxAbs = juce::jmax (maxAbs, std::abs (sample));
                }
            }
        };

        consume (first);
        tempo.bpm = 160.0;
        consume (second);

        if (! finite)
            fail ("tempo jump produced a non-finite sample");

        if (maxAbs > 2.0f)
            fail ("tempo jump peak " + std::to_string (maxAbs));
    }

    void testTappedTempo()
    {
        HostTempo tempo;
        tempo.bpm = 120.0;

        // Quarter note. Inject before prepare so the clocks snap instead of crossfading.
        constexpr int total = 48000;
        constexpr int tappedSamples = 28800; // 60/100 s at 48 kHz
        constexpr int hostSamples = 24000;   // 60/120 s at 48 kHz

        {
            auto processor = makeProcessor (1);
            processor->setTappedBpm (100.0f);
            setRaw (*processor, DelayDesign::syncId, 0.0f);
            prepareRhythm (*processor, tempo, DelayDesign::divisionQuarter, 0.0f, 1.0f, DelayDesign::maxToneHz, 0.0f, false);
            const auto capture = render (*processor, 1, total, [] (int index) { return index == 0 ? 1.0f : 0.0f; });

            if (! capture.finite)
                fail ("tapped tempo impulse was not finite");

            expectPeakAt (capture, 0, total, tappedSamples, "tapped 100 BPM quarter");
        }

        {
            auto processor = makeProcessor (1);
            processor->setTappedBpm (100.0f);
            setRaw (*processor, DelayDesign::syncId, 1.0f);
            prepareRhythm (*processor, tempo, DelayDesign::divisionQuarter, 0.0f, 1.0f, DelayDesign::maxToneHz, 0.0f, false);
            const auto capture = render (*processor, 1, total, [] (int index) { return index == 0 ? 1.0f : 0.0f; });
            expectPeakAt (capture, 0, total, hostSamples, "host wins while synced");
        }
    }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juce;

    testTiming();
    testFeedbackDecay();
    testNoRunaway();
    testTempoJump();
    testTappedTempo();

    if (failures == 0)
    {
        std::cout << "TriadDelayTimingTest passed" << std::endl;
        return 0;
    }

    std::cerr << failures << " failure(s)" << std::endl;
    return 1;
}
