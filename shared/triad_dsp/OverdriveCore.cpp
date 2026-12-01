#include "OverdriveCore.h"

#include <cmath>

void OverdriveCore::setParameters (std::atomic<float>* drive, std::atomic<float>* tone, std::atomic<float>* level) noexcept
{
    driveParam = drive;
    toneParam  = tone;
    levelParam = level;
}

void OverdriveCore::prepare (double sampleRate, int samplesPerBlock, juce::uint32 numChannels)
{
    const juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) samplesPerBlock, numChannels };

    oversampling = std::make_unique<juce::dsp::Oversampling<float>> (
        numChannels, oversamplingFactorLog2,
        juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR,
        true,   // max quality
        true);  // integer latency so the host can compensate exactly
    oversampling->initProcessing ((size_t) samplesPerBlock);
    latencySamples = (int) oversampling->getLatencyInSamples();

    const auto osFactor = oversampling->getOversamplingFactor();
    const juce::dsp::ProcessSpec osSpec { sampleRate * (double) osFactor,
                                          (juce::uint32) (samplesPerBlock * (int) osFactor),
                                          numChannels };

    inputHighPass.setType (juce::dsp::StateVariableTPTFilterType::highpass);
    inputHighPass.setCutoffFrequency (70.0f);
    inputHighPass.prepare (spec);

    driveGain.setRampDurationSeconds (0.05);
    driveGain.prepare (osSpec);

    dcBlocker.setType (juce::dsp::StateVariableTPTFilterType::highpass);
    dcBlocker.setCutoffFrequency (15.0f);
    dcBlocker.prepare (spec);

    toneFilter.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
    toneFilter.setResonance (0.6f);
    toneFilter.prepare (spec);

    outputGain.setRampDurationSeconds (0.05);
    outputGain.prepare (spec);

    toneCutoff.reset (sampleRate, 0.05);
    toneCutoff.setCurrentAndTargetValue (OverdriveDesign::toneToCutoff (toneParam->load()));

    updateParameters();
}

void OverdriveCore::releaseResources()
{
    oversampling.reset();
}

void OverdriveCore::reset()
{
    if (oversampling != nullptr)
        oversampling->reset();

    inputHighPass.reset();
    driveGain.reset();
    dcBlocker.reset();
    toneFilter.reset();
    outputGain.reset();
}

void OverdriveCore::updateParameters()
{
    const auto driveDb = driveParam->load() * OverdriveDesign::maxDriveDb;
    driveGain.setGainDecibels (driveDb);

    // Partially compensate for the loudness the drive stage adds
    outputGain.setGainDecibels (levelParam->load() - 0.3f * driveDb);

    toneCutoff.setTargetValue (OverdriveDesign::toneToCutoff (toneParam->load()));
}

void OverdriveCore::process (juce::dsp::AudioBlock<float>& block)
{
    juce::dsp::ProcessContextReplacing<float> context (block);

    inputHighPass.process (context);

    // Nonlinear stage runs at 4x so harmonics above the original Nyquist
    // are filtered out by the decimator instead of folding back as aliasing
    auto osBlock = oversampling->processSamplesUp (block);
    juce::dsp::ProcessContextReplacing<float> osContext (osBlock);

    driveGain.process (osContext);

    const auto biasOffset = std::tanh (OverdriveDesign::clipBias);

    for (size_t ch = 0; ch < osBlock.getNumChannels(); ++ch)
    {
        auto* samples = osBlock.getChannelPointer (ch);

        for (size_t i = 0; i < osBlock.getNumSamples(); ++i)
            samples[i] = std::tanh (samples[i] + OverdriveDesign::clipBias) - biasOffset;
    }

    oversampling->processSamplesDown (block);

    dcBlocker.process (context);

    // Tone cutoff is smoothed per sample to avoid zipper noise when the knob moves
    if (toneCutoff.isSmoothing())
    {
        for (size_t i = 0; i < block.getNumSamples(); ++i)
        {
            toneFilter.setCutoffFrequency (toneCutoff.getNextValue());

            for (size_t ch = 0; ch < block.getNumChannels(); ++ch)
                block.setSample ((int) ch, (int) i, toneFilter.processSample ((int) ch, block.getSample ((int) ch, (int) i)));
        }
    }
    else
    {
        toneFilter.setCutoffFrequency (toneCutoff.getTargetValue());
        toneFilter.process (context);
    }

    outputGain.process (context);
}
