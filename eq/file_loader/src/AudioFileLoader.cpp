#include "file_loader/AudioFileLoader.hpp"

#include <cmath>
#include <limits>

namespace file_loader
{

bool AudioFileLoader::isSupported(const juce::File& file)
{
    auto ext = file.getFileExtension().toLowerCase();
    return ext == ".wav" || ext == ".aiff" || ext == ".aif" || ext == ".flac";
}

AudioFileLoader::LoadedAudio AudioFileLoader::load(const juce::File& file, double targetSampleRate) const
{
    auto stereo = loadStereo(file, targetSampleRate);
    auto& [left, right] = stereo.channels;
    for (size_t sample = 0; sample < left.size(); ++sample)
    {
        left[sample] = (left[sample] + right[sample]) * 0.5f;
    }
    return {std::move(left), stereo.sampleRate};
}

AudioFileLoader::LoadedStereo AudioFileLoader::loadStereo(const juce::File& file, double targetSampleRate) const
{
    if (!file.existsAsFile() || !std::isfinite(targetSampleRate) || targetSampleRate <= 0.0)
    {
        return {};
    }

    juce::AudioFormatManager formatManager;
    formatManager.registerBasicFormats();
    const std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(file));
    if (!reader || reader->numChannels == 0 || !std::isfinite(reader->sampleRate) || reader->sampleRate <= 0.0 ||
        reader->lengthInSamples <= 0 || reader->lengthInSamples > std::numeric_limits<int>::max())
    {
        return {};
    }

    const int numSamples = static_cast<int>(reader->lengthInSamples);
    const int numChannels = reader->numChannels > 1 ? 2 : 1;
    juce::AudioBuffer<float> buffer(numChannels, numSamples);
    if (!reader->read(&buffer, 0, numSamples, 0, true, true))
    {
        return {};
    }

    const bool resample = std::abs(reader->sampleRate - targetSampleRate) > 1.0;
    const double ratio = resample ? reader->sampleRate / targetSampleRate : 1.0;
    const double outputLength = numSamples / ratio;
    if (outputLength < 1.0 || outputLength > std::numeric_limits<int>::max())
    {
        return {};
    }

    LoadedStereo result;
    result.sampleRate = resample ? targetSampleRate : reader->sampleRate;
    for (int channel = 0; channel < numChannels; ++channel)
    {
        auto& samples = result.channels[static_cast<size_t>(channel)];
        const auto* input = buffer.getReadPointer(channel);
        if (resample)
        {
            samples.resize(static_cast<size_t>(outputLength));
            juce::LagrangeInterpolator interpolator;
            interpolator.process(ratio, input, samples.data(), static_cast<int>(samples.size()));
        }
        else
        {
            samples.assign(input, input + numSamples);
        }
    }
    if (numChannels == 1)
    {
        result.channels[1] = result.channels[0];
    }
    return result;
}

} // namespace file_loader
