#include "convolver/Convolver.hpp"

namespace convolver
{

void Convolver::prepare(double sampleRate, int samplesPerBlock)
{
    sampleRate_ = sampleRate;
    spec_ = {sampleRate, static_cast<juce::uint32>(samplesPerBlock), 2};
    convolution_.prepare(spec_);
    prepared_ = true;
}

void Convolver::process(juce::AudioBuffer<float>& buffer)
{
    if (!prepared_)
    {
        return;
    }

    juce::dsp::AudioBlock<float> block(buffer);
    juce::dsp::ProcessContextReplacing<float> context(block);
    convolution_.process(context);
}

void Convolver::loadIr(std::vector<float>&& newIr)
{
    if (!prepared_)
    {
        return;
    }

    juce::AudioBuffer<float> irBuffer(1, static_cast<int>(newIr.size()));
    irBuffer.copyFrom(0, 0, newIr.data(), static_cast<int>(newIr.size()));

    convolution_.loadImpulseResponse(
        std::move(irBuffer),
        sampleRate_,
        juce::dsp::Convolution::Stereo::no,
        juce::dsp::Convolution::Trim::no,
        juce::dsp::Convolution::Normalise::no);
}

void Convolver::reset()
{
    convolution_.reset();
}

} // namespace convolver
