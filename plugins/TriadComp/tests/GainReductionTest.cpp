#include "PluginProcessor.h"

#include <cmath>
#include <iostream>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

namespace
{
    constexpr double sampleRate = 48000.0;
    constexpr int maxBlock = 512;
    constexpr float gainToleranceDb = 0.75f;

    int failures = 0;

    void fail (const std::string& message)
    {
        std::cerr << "FAIL: " << message << std::endl;
        ++failures;
    }

    bool setRaw (juce::AudioProcessor& processor, const char* id, float raw)
    {
        for (auto* param : processor.getParameters())
        {
            auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param);

            if (ranged != nullptr && ranged->paramID == id)
            {
                ranged->setValueNotifyingHost (ranged->convertTo0to1 (raw));
                return true;
            }
        }

        fail (std::string ("missing parameter ") + id);
        return false;
    }

    struct Result
    {
        float maxAbs = 0.0f;
        float gainDb[2] = { 0.0f, 0.0f };
        float grDb = 0.0f;
        bool finite = true;
    };

    std::unique_ptr<CompAudioProcessor> makeProcessor (int channels)
    {
        auto processor = std::unique_ptr<CompAudioProcessor> (static_cast<CompAudioProcessor*> (createPluginFilter()));
        processor->setPlayConfigDetails (channels, channels, sampleRate, maxBlock);
        return processor;
    }

    Result renderSine (CompAudioProcessor& processor, int channels, double frequency,
                       float leftPeak, float rightPeak, int totalSamples, int tailSamples, int blockSize)
    {
        jassert (totalSamples % blockSize == 0);
        jassert (blockSize <= maxBlock);

        juce::AudioBuffer<float> dry (channels, maxBlock);
        juce::AudioBuffer<float> wet (channels, maxBlock);
        juce::MidiBuffer midi;

        const float peaks[2] = { leftPeak, rightPeak };
        const auto step = juce::MathConstants<double>::twoPi * frequency / sampleRate;
        double phase = 0.0;
        double sumIn[2] = { 0.0, 0.0 };
        double sumOut[2] = { 0.0, 0.0 };
        int measured = 0;
        Result result;

        for (int done = 0; done < totalSamples; done += blockSize)
        {
            dry.setSize (channels, blockSize, false, false, true);
            wet.setSize (channels, blockSize, false, false, true);

            for (int i = 0; i < blockSize; ++i)
            {
                const auto wave = static_cast<float> (std::sin (phase));
                phase += step;

                for (int channel = 0; channel < channels; ++channel)
                    dry.setSample (channel, i, wave * peaks[channel]);
            }

            for (int channel = 0; channel < channels; ++channel)
                juce::FloatVectorOperations::copy (wet.getWritePointer (channel), dry.getReadPointer (channel), blockSize);

            processor.processBlock (wet, midi);

            for (int i = 0; i < blockSize; ++i)
            {
                if (done + i < totalSamples - tailSamples)
                    continue;

                ++measured;

                for (int channel = 0; channel < channels; ++channel)
                {
                    const auto in = dry.getSample (channel, i);
                    const auto out = wet.getSample (channel, i);

                    if (! std::isfinite (out))
                        result.finite = false;

                    result.maxAbs = juce::jmax (result.maxAbs, std::abs (out));
                    sumIn[channel] += static_cast<double> (in) * static_cast<double> (in);
                    sumOut[channel] += static_cast<double> (out) * static_cast<double> (out);
                }
            }
        }

        const auto measuredCount = juce::jmax (1, measured);

        for (int channel = 0; channel < channels; ++channel)
        {
            const auto rmsIn = std::sqrt (sumIn[channel] / static_cast<double> (measuredCount));
            const auto rmsOut = std::sqrt (sumOut[channel] / static_cast<double> (measuredCount));

            if (rmsIn > 1.0e-8)
                result.gainDb[channel] = juce::Decibels::gainToDecibels (static_cast<float> (rmsOut / rmsIn), -160.0f);
        }

        result.grDb = processor.gainReductionTap.loadDb();
        return result;
    }

    void testSilence()
    {
        auto processor = makeProcessor (1);
        processor->prepareToPlay (sampleRate, maxBlock);

        const auto result = renderSine (*processor, 1, 1000.0, 0.0f, 0.0f, 12000, 12000, 480);

        if (result.maxAbs >= 1.0e-6f)
            fail ("silence output " + std::to_string (result.maxAbs));

        if (std::abs (result.grDb) >= 1.0e-4f)
            fail ("silence gain reduction " + std::to_string (result.grDb));
    }

    void testSteadySine()
    {
        constexpr float squeeze = 0.5f;
        auto processor = makeProcessor (1);
        setRaw (*processor, CompDesign::squeezeId, squeeze);
        setRaw (*processor, CompDesign::blendId, 1.0f);
        setRaw (*processor, CompDesign::levelId, 0.0f);
        setRaw (*processor, CompDesign::modeId, 0.0f);
        processor->prepareToPlay (sampleRate, maxBlock);

        const auto peak = juce::Decibels::decibelsToGain (-6.0f);
        const auto result = renderSine (*processor, 1, 1000.0, peak, peak, 24000, 4800, 480);

        // A -6 dBFS peak sine sits at about -9 dBFS RMS. The high-pass is essentially unity at 1 kHz.
        const auto detectorDb = juce::Decibels::gainToDecibels (peak / std::sqrt (2.0f));
        const auto expected = CompDesign::staticOutputDb (detectorDb, squeeze, 0.0f);
        const auto expectedReduction = expected - CompDesign::makeupDbFor (CompDesign::squeezeLaw (squeeze).thresholdDb,
                                                                           CompDesign::squeezeLaw (squeeze).ratio,
                                                                           CompDesign::strumSettings.kneeDb);

        if (! result.finite)
            fail ("1 kHz output was not finite");

        if (std::abs (result.gainDb[0] - expected) > gainToleranceDb)
            fail ("1 kHz gain " + std::to_string (result.gainDb[0]) + " expected " + std::to_string (expected));

        if (std::abs (result.grDb - expectedReduction) > gainToleranceDb)
            fail ("1 kHz reduction " + std::to_string (result.grDb) + " expected " + std::to_string (expectedReduction));
    }

    void testSidechainHighPass()
    {
        constexpr float squeeze = 0.5f;

        auto low = makeProcessor (1);
        auto mid = makeProcessor (1);

        for (auto* processor : { low.get(), mid.get() })
        {
            setRaw (*processor, CompDesign::squeezeId, squeeze);
            setRaw (*processor, CompDesign::blendId, 1.0f);
            setRaw (*processor, CompDesign::levelId, 0.0f);
            setRaw (*processor, CompDesign::modeId, 0.0f);
            processor->prepareToPlay (sampleRate, maxBlock);
        }

        const auto peak = juce::Decibels::decibelsToGain (-6.0f);
        const auto lowResult = renderSine (*low, 1, 50.0, peak, peak, 24000, 4800, 480);
        const auto midResult = renderSine (*mid, 1, 1000.0, peak, peak, 24000, 4800, 480);

        if (midResult.grDb >= -3.0f)
            fail ("1 kHz reduction was only " + std::to_string (midResult.grDb));

        if (lowResult.grDb <= midResult.grDb + 3.0f)
            fail ("50 Hz reduction " + std::to_string (lowResult.grDb) + " vs 1 kHz " + std::to_string (midResult.grDb));
    }

    void testReleaseOpens()
    {
        constexpr float squeeze = 0.5f;
        auto processor = makeProcessor (1);
        setRaw (*processor, CompDesign::squeezeId, squeeze);
        setRaw (*processor, CompDesign::blendId, 1.0f);
        setRaw (*processor, CompDesign::levelId, 0.0f);
        setRaw (*processor, CompDesign::modeId, 0.0f);
        processor->prepareToPlay (sampleRate, maxBlock);

        const auto loud = juce::Decibels::decibelsToGain (-6.0f);
        renderSine (*processor, 1, 1000.0, loud, loud, 24000, 480, 480);

        const auto probe = juce::Decibels::decibelsToGain (-40.0f) * std::sqrt (2.0f);
        const auto early = renderSine (*processor, 1, 1000.0, probe, probe, 1440, 48, 48);
        const auto later = renderSine (*processor, 1, 1000.0, probe, probe, 10560, 48, 48);

        if (early.grDb >= -1.0f)
            fail ("release had already opened at 30 ms: " + std::to_string (early.grDb));

        if (std::abs (later.grDb) >= std::abs (early.grDb))
            fail ("release did not open: 30 ms " + std::to_string (early.grDb) + " 250 ms " + std::to_string (later.grDb));
    }

    void testLinkedStereo()
    {
        auto processor = makeProcessor (2);
        setRaw (*processor, CompDesign::squeezeId, 0.5f);
        setRaw (*processor, CompDesign::blendId, 1.0f);
        setRaw (*processor, CompDesign::levelId, 0.0f);
        setRaw (*processor, CompDesign::modeId, 0.0f);
        processor->prepareToPlay (sampleRate, maxBlock);

        const auto left = juce::Decibels::decibelsToGain (-6.0f);
        const auto right = juce::Decibels::decibelsToGain (-18.0f);
        const auto result = renderSine (*processor, 2, 1000.0, left, right, 24000, 4800, 480);

        if (std::abs (result.gainDb[0] - result.gainDb[1]) > 0.1f)
            fail ("stereo gains diverged " + std::to_string (result.gainDb[0]) + " / " + std::to_string (result.gainDb[1]));
    }

    void testCeiling()
    {
        auto processor = makeProcessor (1);
        setRaw (*processor, CompDesign::squeezeId, 0.0f);
        setRaw (*processor, CompDesign::blendId, 1.0f);
        setRaw (*processor, CompDesign::levelId, 12.0f);
        setRaw (*processor, CompDesign::modeId, 0.0f);
        processor->prepareToPlay (sampleRate, maxBlock);

        const auto result = renderSine (*processor, 1, 1000.0, 1.0f, 1.0f, 24000, 24000, 480);
        const auto ceiling = CompDesign::ceilingLinear();

        if (! result.finite)
            fail ("ceiling output was not finite");

        if (result.maxAbs > ceiling + 1.0e-4f)
            fail ("ceiling exceeded " + std::to_string (result.maxAbs) + " limit " + std::to_string (ceiling));

        if (result.maxAbs < ceiling - 0.05f)
            fail ("ceiling was not reached " + std::to_string (result.maxAbs));
    }

    void testQuietProbeStaysOpen()
    {
        auto processor = makeProcessor (1);
        processor->prepareToPlay (sampleRate, maxBlock);

        const auto probe = juce::Decibels::decibelsToGain (-40.0f) * std::sqrt (2.0f);
        const auto result = renderSine (*processor, 1, 1000.0, probe, probe, 24000, 4800, 480);

        if (std::abs (result.grDb) > 0.05f)
            fail ("default squeeze reduced a -40 dB RMS probe by " + std::to_string (result.grDb));
    }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juce;

    testSilence();
    testSteadySine();
    testSidechainHighPass();
    testReleaseOpens();
    testLinkedStereo();
    testCeiling();
    testQuietProbeStaysOpen();

    if (failures == 0)
    {
        std::cout << "TriadCompGainTest passed" << std::endl;
        return 0;
    }

    std::cerr << failures << " failure(s)" << std::endl;
    return 1;
}
