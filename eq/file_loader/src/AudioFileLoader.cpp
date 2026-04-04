#include "file_loader/AudioFileLoader.hpp"

namespace file_loader
{

bool AudioFileLoader::isSupported(const juce::File &file)
{
    auto ext = file.getFileExtension().toLowerCase();
    return ext == ".wav" || ext == ".aiff" || ext == ".aif" || ext == ".flac";
}

AudioFileLoader::LoadedAudio AudioFileLoader::load(const juce::File &file,
                                                   double targetSampleRate) const
{
    if (!file.existsAsFile())
        return {};

    juce::AudioFormatManager formatManager;
    formatManager.registerBasicFormats();

    std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(file));
    if (!reader)
        return {};

    // Read all samples
    juce::AudioBuffer<float> buffer(static_cast<int>(reader->numChannels),
                                    static_cast<int>(reader->lengthInSamples));
    reader->read(&buffer, 0, static_cast<int>(reader->lengthInSamples), 0, true, true);

    // Convert to mono: (L + R) / 2
    int numSamples = buffer.getNumSamples();
    std::vector<float> mono(numSamples);

    if (buffer.getNumChannels() >= 2)
    {
        const float *left = buffer.getReadPointer(0);
        const float *right = buffer.getReadPointer(1);
        for (int i = 0; i < numSamples; ++i)
        {
            mono[i] = (left[i] + right[i]) * 0.5f;
        }
    }
    else
    {
        std::copy(buffer.getReadPointer(0), buffer.getReadPointer(0) + numSamples, mono.begin());
    }

    double sourceSR = reader->sampleRate;

    // Resample if needed
    if (std::abs(sourceSR - targetSampleRate) > 1.0)
    {
        double ratio = sourceSR / targetSampleRate;
        int outputLength = static_cast<int>(static_cast<double>(numSamples) / ratio);
        std::vector<float> resampled(outputLength);

        juce::LagrangeInterpolator interpolator;
        interpolator.process(ratio, mono.data(), resampled.data(), outputLength);

        return {std::move(resampled), targetSampleRate};
    }

    return {std::move(mono), sourceSR};
}

} // namespace file_loader
