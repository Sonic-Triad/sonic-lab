#include "PluginProcessor.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <iostream>
#include <string>
#include <vector>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

namespace
{
    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 480;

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

    float getRaw (juce::AudioProcessor& processor, const char* id)
    {
        for (auto* parameter : processor.getParameters())
        {
            auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter);

            if (ranged != nullptr && ranged->paramID == id)
                return ranged->convertFrom0to1 (ranged->getValue());
        }

        fail (std::string ("missing parameter ") + id);
        return 0.0f;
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

    std::unique_ptr<RigAudioProcessor> makeProcessor (int channels)
    {
        auto processor = std::unique_ptr<RigAudioProcessor> (static_cast<RigAudioProcessor*> (createPluginFilter()));
        processor->setPlayConfigDetails (channels, channels, sampleRate, blockSize);
        return processor;
    }

    std::vector<float> render (RigAudioProcessor& processor, int channels, int totalSamples,
                               const std::function<float (int)>& source, bool hostBypass = false)
    {
        jassert (totalSamples % blockSize == 0);

        std::vector<float> samples (static_cast<size_t> (totalSamples), 0.0f);
        juce::AudioBuffer<float> buffer (channels, blockSize);
        juce::MidiBuffer midi;

        for (int done = 0; done < totalSamples; done += blockSize)
        {
            for (int channel = 0; channel < channels; ++channel)
                for (int index = 0; index < blockSize; ++index)
                    buffer.setSample (channel, index, source (done + index));

            if (hostBypass)
                processor.processBlockBypassed (buffer, midi);
            else
                processor.processBlock (buffer, midi);

            for (int index = 0; index < blockSize; ++index)
                samples[static_cast<size_t> (done + index)] = buffer.getSample (0, index);
        }

        return samples;
    }

    float peakIn (const std::vector<float>& samples, int begin, int end)
    {
        auto best = 0.0f;

        for (int index = begin; index < end && index < static_cast<int> (samples.size()); ++index)
            best = juce::jmax (best, std::abs (samples[static_cast<size_t> (index)]));

        return best;
    }

    int peakIndex (const std::vector<float>& samples, int begin, int end)
    {
        auto bestIndex = begin;
        auto best = 0.0f;

        for (int index = begin; index < end && index < static_cast<int> (samples.size()); ++index)
        {
            const auto magnitude = std::abs (samples[static_cast<size_t> (index)]);

            if (magnitude > best)
            {
                best = magnitude;
                bestIndex = index;
            }
        }

        return bestIndex;
    }

    bool allFinite (const std::vector<float>& samples)
    {
        for (auto sample : samples)
            if (! std::isfinite (sample))
                return false;

        return true;
    }

    void bypassOthers (RigAudioProcessor& processor)
    {
        setRaw (processor, RigIds::eqBypass, 1.0f);
        setRaw (processor, RigIds::compBypass, 1.0f);
        setRaw (processor, RigIds::dlyBypass, 1.0f);
    }

    void testIdentity()
    {
        auto processor = makeProcessor (2);

        if (std::abs (processor->getTailLengthSeconds() - DelayDesign::tailSeconds) > 1.0e-6)
            fail ("tail length is not 8 seconds");

        std::vector<std::string> ids;
        ids.reserve (static_cast<size_t> (processor->getParameters().size()));

        for (auto* parameter : processor->getParameters())
        {
            auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter);

            if (ranged == nullptr)
            {
                fail ("parameter has no id");
                continue;
            }

            const auto id = ranged->paramID.toStdString();

            if (std::find (ids.begin(), ids.end(), id) != ids.end())
                fail ("duplicate parameter id " + id);

            ids.push_back (id);
        }

        if (ids.size() != 25)
            fail ("expected 25 parameters, got " + std::to_string (ids.size()));

        auto* sync = dynamic_cast<juce::AudioProcessorParameter*> (processor->apvts.getParameter (RigIds::dlySync));

        if (sync == nullptr || sync->isAutomatable())
            fail ("dly_sync should be present and not automatable");

        auto* order = dynamic_cast<juce::AudioProcessorParameter*> (processor->apvts.getParameter (RigIds::rigOrder));

        if (order == nullptr || order->isAutomatable())
            fail ("rig_order should be present and not automatable");

        if (std::abs (getRaw (*processor, RigIds::rigOrder)) > 0.01f)
            fail ("default chain order is not Overdrive > EQ > Comp > Delay");
    }

    void testHostBypassIsLatencyAligned()
    {
        auto processor = makeProcessor (1);
        processor->prepareToPlay (sampleRate, blockSize);

        const auto latency = processor->getLatencySamples();

        if (latency <= 0)
            fail ("overdrive latency was " + std::to_string (latency));

        const auto kept = processor->getLatencySamples();
        setRaw (*processor, RigIds::odBypass, 1.0f);
        juce::AudioBuffer<float> scratch (1, blockSize);
        juce::MidiBuffer midi;
        processor->processBlock (scratch, midi);

        if (processor->getLatencySamples() != kept)
            fail ("bypass changed the reported latency");

        auto bypassed = makeProcessor (1);
        bypassed->prepareToPlay (sampleRate, blockSize);
        const auto total = ((latency + blockSize + blockSize - 1) / blockSize) * blockSize;
        const auto samples = render (*bypassed, 1, total, [] (int index) { return index == 0 ? 1.0f : 0.0f; }, true);

        if (! allFinite (samples))
            fail ("host bypass impulse was not finite");

        const auto atLatency = std::abs (samples[static_cast<size_t> (latency)]);
        const auto before = peakIn (samples, 0, latency);
        const auto after = peakIn (samples, latency + 1, total);

        if (atLatency < 0.99f)
            fail ("host bypass impulse at latency was " + std::to_string (atLatency));

        if (before > 1.0e-4f || after > 1.0e-3f)
            fail ("host bypass leaked around the latency delay");
    }

    void testModuleBypassAligns()
    {
        auto processor = makeProcessor (1);
        setRaw (*processor, RigIds::odBypass, 1.0f);
        bypassOthers (*processor);
        processor->prepareToPlay (sampleRate, blockSize);

        const auto latency = processor->getLatencySamples();
        const auto total = ((latency + 2048 + blockSize - 1) / blockSize) * blockSize;
        const auto samples = render (*processor, 1, total, [] (int index) { return index == 0 ? 1.0f : 0.0f; });
        const auto found = peakIndex (samples, 0, total);

        if (std::abs (found - latency) > 1)
            fail ("module bypass peak at " + std::to_string (found) + " expected " + std::to_string (latency));
    }

    void testEngagedOverdriveRespectsLatency()
    {
        auto processor = makeProcessor (1);
        bypassOthers (*processor);
        processor->prepareToPlay (sampleRate, blockSize);

        const auto latency = processor->getLatencySamples();
        const auto total = ((latency + 1024 + blockSize - 1) / blockSize) * blockSize;
        const auto samples = render (*processor, 1, total, [] (int index) { return index == 0 ? 1.0f : 0.0f; });

        if (! allFinite (samples))
            fail ("engaged overdrive impulse was not finite");

        const auto found = peakIndex (samples, 0, total);
        const auto before = peakIn (samples, 0, juce::jmax (0, latency - 64));

        if (std::abs (found - latency) > 64)
            fail ("engaged overdrive peak at " + std::to_string (found) + " expected near " + std::to_string (latency));

        if (before > 1.0e-3f)
            fail ("engaged overdrive rang more than 64 samples early");
    }

    void testCompBypassClearsMeter()
    {
        auto processor = makeProcessor (1);
        setRaw (*processor, RigIds::odBypass, 1.0f);
        setRaw (*processor, RigIds::eqBypass, 1.0f);
        setRaw (*processor, RigIds::dlyBypass, 1.0f);
        setRaw (*processor, RigIds::compSqueeze, 1.0f);
        setRaw (*processor, RigIds::compBlend, 1.0f);
        processor->prepareToPlay (sampleRate, blockSize);

        const auto loud = render (*processor, 1, blockSize * 40, [] (int index)
        {
            const auto phase = juce::MathConstants<double>::twoPi * 220.0 * index / sampleRate;
            return static_cast<float> (0.8 * std::sin (phase));
        });

        if (! allFinite (loud))
            fail ("compressor sine was not finite");

        if (processor->gainReductionTap.loadDb() >= -0.5f)
            fail ("expected gain reduction, got " + std::to_string (processor->gainReductionTap.loadDb()));

        setRaw (*processor, RigIds::compBypass, 1.0f);

        const auto midFade = render (*processor, 1, blockSize, [] (int index)
        {
            const auto phase = juce::MathConstants<double>::twoPi * 220.0 * index / sampleRate;
            return static_cast<float> (0.8 * std::sin (phase));
        });

        if (! allFinite (midFade))
            fail ("comp bypass fade was not finite");

        if (processor->gainReductionTap.loadDb() >= -0.5f)
            fail ("comp bypass snapped the meter off instead of fading");

        render (*processor, 1, blockSize * 3, [] (int index)
        {
            const auto phase = juce::MathConstants<double>::twoPi * 220.0 * index / sampleRate;
            return static_cast<float> (0.8 * std::sin (phase));
        });

        if (std::abs (processor->gainReductionTap.loadDb()) > 1.0e-4f)
            fail ("comp bypass left the gain-reduction meter at "
                  + std::to_string (processor->gainReductionTap.loadDb()));
    }

    void testDelayTailRings()
    {
        HostTempo tempo;
        tempo.bpm = 120.0;

        auto processor = makeProcessor (1);
        processor->setPlayHead (&tempo);
        setRaw (*processor, RigIds::odBypass, 1.0f);
        setRaw (*processor, RigIds::eqBypass, 1.0f);
        setRaw (*processor, RigIds::compBypass, 1.0f);
        setRaw (*processor, RigIds::dlyDivision, static_cast<float> (DelayDesign::divisionQuarter));
        setRaw (*processor, RigIds::dlyFeedback, 0.0f);
        setRaw (*processor, RigIds::dlyMix, 1.0f);
        setRaw (*processor, RigIds::dlyTone, DelayDesign::maxToneHz);
        setRaw (*processor, RigIds::dlyMod, 0.0f);
        setRaw (*processor, RigIds::dlyStack, 0.0f);
        processor->prepareToPlay (sampleRate, blockSize);

        const auto delaySamples = static_cast<int> (std::llround (DelayDesign::delaySeconds (1.0f, tempo.bpm) * sampleRate));
        const auto expected = processor->getLatencySamples() + delaySamples;
        const auto total = ((expected + 4000 + blockSize - 1) / blockSize) * blockSize;
        const auto samples = render (*processor, 1, total, [] (int index) { return index == 0 ? 1.0f : 0.0f; });

        if (! allFinite (samples))
            fail ("delay impulse was not finite");

        const auto repeat = peakIn (samples, expected - 400, expected + 800);

        if (repeat < 0.01f)
            fail ("delay repeat was " + std::to_string (repeat));

        auto ringing = makeProcessor (1);
        ringing->setPlayHead (&tempo);
        setRaw (*ringing, RigIds::odBypass, 1.0f);
        setRaw (*ringing, RigIds::eqBypass, 1.0f);
        setRaw (*ringing, RigIds::compBypass, 1.0f);
        setRaw (*ringing, RigIds::dlyDivision, static_cast<float> (DelayDesign::divisionQuarter));
        setRaw (*ringing, RigIds::dlyFeedback, 0.0f);
        setRaw (*ringing, RigIds::dlyMix, 1.0f);
        setRaw (*ringing, RigIds::dlyTone, DelayDesign::maxToneHz);
        setRaw (*ringing, RigIds::dlyMod, 0.0f);
        ringing->prepareToPlay (sampleRate, blockSize);

        const auto switchAt = juce::jmax (blockSize, ((expected - 6000) / blockSize) * blockSize);
        auto early = render (*ringing, 1, switchAt, [] (int index) { return index == 0 ? 1.0f : 0.0f; });
        setRaw (*ringing, RigIds::dlyBypass, 1.0f);
        const auto restCount = total - switchAt;
        auto rest = render (*ringing, 1, restCount, [] (int) { return 0.0f; });

        if (! allFinite (early) || ! allFinite (rest))
            fail ("delay bypass tail was not finite");

        const auto localExpected = expected - switchAt;
        const auto tail = peakIn (rest, juce::jmax (0, localExpected - 400), localExpected + 800);

        if (tail < 0.01f)
            fail ("bypass cut the delay tail, peak " + std::to_string (tail));
    }

    void testStateRoundTrip()
    {
        auto processor = makeProcessor (2);
        setRaw (*processor, RigIds::odDrive, 0.25f);
        setRaw (*processor, RigIds::eqBody, 4.0f);
        setRaw (*processor, RigIds::compMode, 1.0f);
        setRaw (*processor, RigIds::dlyMix, 0.2f);
        setRaw (*processor, RigIds::dlySync, 0.0f);
        processor->setTappedBpm (93.0f);

        juce::MemoryBlock state;
        processor->getStateInformation (state);

        auto restored = makeProcessor (2);
        restored->setStateInformation (state.getData(), static_cast<int> (state.getSize()));

        const auto close = [] (float value, float expected, const char* id)
        {
            if (std::abs (value - expected) > 0.02f)
                fail (std::string (id) + " restored as " + std::to_string (value));
        };

        close (getRaw (*restored, RigIds::odDrive), 0.25f, RigIds::odDrive);
        close (getRaw (*restored, RigIds::eqBody), 4.0f, RigIds::eqBody);
        close (getRaw (*restored, RigIds::compMode), 1.0f, RigIds::compMode);
        close (getRaw (*restored, RigIds::dlyMix), 0.2f, RigIds::dlyMix);
        close (getRaw (*restored, RigIds::dlySync), 0.0f, RigIds::dlySync);

        restored->prepareToPlay (sampleRate, blockSize);
        render (*restored, 1, blockSize, [] (int) { return 0.0f; });

        if (std::abs (restored->getAppliedBpm() - 93.0f) > 0.1f)
            fail ("restored tapped BPM was " + std::to_string (restored->getAppliedBpm()));
    }

    void testChainStaysFinite()
    {
        HostTempo tempo;
        tempo.bpm = 120.0;

        auto processor = makeProcessor (2);
        processor->setPlayHead (&tempo);
        processor->prepareToPlay (sampleRate, blockSize);

        const auto samples = render (*processor, 2, blockSize * 50, [] (int index)
        {
            const auto phase = juce::MathConstants<double>::twoPi * 110.0 * index / sampleRate;
            return static_cast<float> (0.25 * std::sin (phase));
        });

        if (! allFinite (samples))
            fail ("default chain produced a non-finite sample");

        if (peakIn (samples, 0, static_cast<int> (samples.size())) > 2.5f)
            fail ("default chain peaked at " + std::to_string (peakIn (samples, 0, static_cast<int> (samples.size()))));
    }

    juce::MemoryBlock stateWithoutOrder (const juce::MemoryBlock& state)
    {
        const auto text = juce::String::fromUTF8 (static_cast<const char*> (state.getData()) + 8,
                                                  static_cast<int> (state.getSize()) - 9);
        auto xml = juce::parseXML (text);

        if (xml == nullptr)
        {
            fail ("could not read plugin state");
            return {};
        }

        for (int index = xml->getNumChildElements(); --index >= 0;)
            if (auto* child = xml->getChildElement (index))
                if (child->getStringAttribute ("id") == RigIds::rigOrder)
                    xml->removeChildElement (child, true);

        juce::MemoryBlock out;
        juce::MemoryOutputStream stream (out, false);
        stream.writeInt (0x21324356);
        stream.writeInt (0);
        xml->writeTo (stream, juce::XmlElement::TextFormat().singleLine());
        stream.writeByte (0);
        stream.flush();
        static_cast<juce::uint32*> (out.getData())[1] = juce::ByteOrder::swapIfBigEndian (static_cast<juce::uint32> (out.getSize()) - 9);
        return out;
    }

    void testOrders()
    {
        for (int order = 0; order < 3; ++order)
        {
            auto processor = makeProcessor (1);
            setRaw (*processor, RigIds::rigOrder, static_cast<float> (order));

            juce::MemoryBlock state;
            processor->getStateInformation (state);

            auto restored = makeProcessor (1);
            setRaw (*restored, RigIds::rigOrder, static_cast<float> ((order + 1) % 3));
            restored->setStateInformation (state.getData(), static_cast<int> (state.getSize()));

            if (std::abs (getRaw (*restored, RigIds::rigOrder) - static_cast<float> (order)) > 0.01f)
                fail ("order " + std::to_string (order) + " restored as " + std::to_string (getRaw (*restored, RigIds::rigOrder)));

            restored->prepareToPlay (sampleRate, blockSize);
            const auto latency = restored->getLatencySamples();
            const auto samples = render (*restored, 1, blockSize * 30, [] (int index)
            {
                const auto phase = juce::MathConstants<double>::twoPi * 220.0 * index / sampleRate;
                return static_cast<float> (0.2 * std::sin (phase));
            });

            if (! allFinite (samples))
                fail ("order " + std::to_string (order) + " was not finite");

            if (restored->getLatencySamples() != latency || latency <= 0)
                fail ("order " + std::to_string (order) + " changed the reported latency");
        }

        auto live = makeProcessor (1);
        live->prepareToPlay (sampleRate, blockSize);
        const auto latency = live->getLatencySamples();

        for (int order = 1; order < 3; ++order)
        {
            setRaw (*live, RigIds::rigOrder, static_cast<float> (order));
            const auto samples = render (*live, 1, blockSize * 12, [] (int index)
            {
                return index == 0 ? 0.5f : 0.0f;
            });

            if (! allFinite (samples))
                fail ("switching to order " + std::to_string (order) + " was not finite");

            if (live->getLatencySamples() != latency)
                fail ("switching order changed the reported latency");
        }

        auto legacySource = makeProcessor (1);
        setRaw (*legacySource, RigIds::rigOrder, static_cast<float> (RigIds::orderEqAfterComp));
        juce::MemoryBlock legacyState;
        legacySource->getStateInformation (legacyState);
        const auto stripped = stateWithoutOrder (legacyState);

        auto legacy = makeProcessor (1);
        setRaw (*legacy, RigIds::rigOrder, static_cast<float> (RigIds::orderCompFirst));
        legacy->setStateInformation (stripped.getData(), static_cast<int> (stripped.getSize()));

        if (std::abs (getRaw (*legacy, RigIds::rigOrder)) > 0.01f)
            fail ("a state without rig_order did not default to Overdrive > EQ > Comp > Delay");
    }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juce;

    testIdentity();
    testHostBypassIsLatencyAligned();
    testModuleBypassAligns();
    testEngagedOverdriveRespectsLatency();
    testCompBypassClearsMeter();
    testDelayTailRings();
    testStateRoundTrip();
    testChainStaysFinite();
    testOrders();

    if (failures == 0)
    {
        std::cout << "TriadRigChainTest passed" << std::endl;
        return 0;
    }

    std::cerr << failures << " failure(s)" << std::endl;
    return 1;
}
