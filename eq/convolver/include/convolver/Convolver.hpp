#pragma once

#include <juce_dsp/juce_dsp.h>
#include <vector>

namespace convolver
{

class Convolver
{
  public:
    void prepare(double sampleRate, int samplesPerBlock);
    void process(juce::AudioBuffer<float> &buffer);
    void loadIr(std::vector<float> &&newIr);
    void reset();

  private:
    juce::dsp::Convolution convolution_;
    juce::dsp::ProcessSpec spec_{};
    double sampleRate_ = 0.0;
    bool prepared_ = false;
};

} // namespace convolver
