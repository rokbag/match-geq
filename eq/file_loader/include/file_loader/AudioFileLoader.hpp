#pragma once

#include <array>
#include <juce_audio_formats/juce_audio_formats.h>
#include <vector>

namespace file_loader
{

class AudioFileLoader
{
  public:
    struct LoadedAudio
    {
        std::vector<float> samples; // mono (L+R)/2
        double sampleRate = 0.0;
    };

    LoadedAudio load(const juce::File &file, double targetSampleRate) const;
    struct LoadedStereo
    {
        std::array<std::vector<float>, 2> channels;
        double sampleRate = 0.0;
    };

    LoadedStereo loadStereo(const juce::File& file, double targetSampleRate) const;
    static bool isSupported(const juce::File &file);
};

} // namespace file_loader
