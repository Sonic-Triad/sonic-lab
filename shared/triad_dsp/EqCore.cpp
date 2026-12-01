#include "EqCore.h"

void EqCore::setParameters (std::atomic<float>* lowCut, std::atomic<float>* bodyGain, std::atomic<float>* midFreq,
                            std::atomic<float>* midGain, std::atomic<float>* airGain, std::atomic<float>* level) noexcept
{
    lowCutParam  = lowCut;
    bodyParam    = bodyGain;
    midFreqParam = midFreq;
    midGainParam = midGain;
    airParam     = airGain;
    levelParam   = level;
}

void EqCore::prepare (double sampleRate, int samplesPerBlock, juce::uint32 numChannels)
{
    constexpr double smoothSeconds = 0.05;

    preparedSampleRate = sampleRate;

    const juce::dsp::ProcessSpec spec { sampleRate, static_cast<juce::uint32> (samplesPerBlock), numChannels };

    lowCutHz.reset (sampleRate, smoothSeconds);
    bodyDb.reset (sampleRate, smoothSeconds);
    midHz.reset (sampleRate, smoothSeconds);
    midDb.reset (sampleRate, smoothSeconds);
    airDb.reset (sampleRate, smoothSeconds);

    lowCutHz.setCurrentAndTargetValue (lowCutParam->load());
    bodyDb.setCurrentAndTargetValue (bodyParam->load());
    midHz.setCurrentAndTargetValue (midFreqParam->load());
    midDb.setCurrentAndTargetValue (midGainParam->load());
    airDb.setCurrentAndTargetValue (airParam->load());

    highPass.setType (juce::dsp::StateVariableTPTFilterType::highpass);
    highPass.setResonance (EqDesign::butterworthQ);
    highPass.setCutoffFrequency (EqDesign::clampFrequency (sampleRate, lowCutHz.getCurrentValue()));
    highPass.prepare (spec);

    updateIirCoefficients (bodyDb.getCurrentValue(), midHz.getCurrentValue(),
                           midDb.getCurrentValue(), airDb.getCurrentValue());

    body.prepare (spec);
    mid.prepare (spec);
    air.prepare (spec);

    outputGain.setRampDurationSeconds (smoothSeconds);
    outputGain.prepare (spec);
    outputGain.setGainDecibels (levelParam->load());

    updateParameters();
}

void EqCore::reset()
{
    highPass.reset();
    body.reset();
    mid.reset();
    air.reset();
    outputGain.reset();
}

void EqCore::updateParameters()
{
    lowCutHz.setTargetValue (lowCutParam->load());
    bodyDb.setTargetValue (bodyParam->load());
    midHz.setTargetValue (midFreqParam->load());
    midDb.setTargetValue (midGainParam->load());
    airDb.setTargetValue (airParam->load());
    outputGain.setGainDecibels (levelParam->load());
}

void EqCore::updateIirCoefficients (float bodyGainDb, float midFreqHz, float midGainDb, float airGainDb)
{
    if (preparedSampleRate <= 0.0)
        return;

    // Assign into the existing coefficient object. After prepare() the array
    // has spare capacity, so this does not allocate on the audio thread.
    *body.state = EqDesign::bodyCoefficients (preparedSampleRate, bodyGainDb);
    *mid.state  = EqDesign::midCoefficients (preparedSampleRate, midFreqHz, midGainDb);
    *air.state  = EqDesign::airCoefficients (preparedSampleRate, airGainDb);
}

void EqCore::process (juce::dsp::AudioBlock<float>& block)
{
    juce::dsp::ProcessContextReplacing<float> context (block);

    const auto numSamples = block.getNumSamples();

    if (lowCutHz.isSmoothing())
    {
        for (size_t i = 0; i < numSamples; ++i)
        {
            highPass.setCutoffFrequency (EqDesign::clampFrequency (preparedSampleRate, lowCutHz.getNextValue()));

            for (size_t ch = 0; ch < block.getNumChannels(); ++ch)
                block.setSample (static_cast<int> (ch), static_cast<int> (i),
                                 highPass.processSample (static_cast<int> (ch), block.getSample (static_cast<int> (ch), static_cast<int> (i))));
        }
    }
    else
    {
        highPass.setCutoffFrequency (EqDesign::clampFrequency (preparedSampleRate, lowCutHz.getTargetValue()));
        highPass.process (context);
    }

    updateIirCoefficients (bodyDb.skip (static_cast<int> (numSamples)),
                           midHz.skip (static_cast<int> (numSamples)),
                           midDb.skip (static_cast<int> (numSamples)),
                           airDb.skip (static_cast<int> (numSamples)));

    body.process (context);
    mid.process (context);
    air.process (context);
    outputGain.process (context);
}
