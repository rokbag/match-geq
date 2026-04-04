#include "file_loader/AudioFileLoader.hpp"

#include <gtest/gtest.h>

using namespace file_loader;

TEST(AudioFileLoaderTest, SupportedFormats)
{
    EXPECT_TRUE(AudioFileLoader::isSupported(juce::File("test.wav")));
    EXPECT_TRUE(AudioFileLoader::isSupported(juce::File("test.aiff")));
    EXPECT_TRUE(AudioFileLoader::isSupported(juce::File("test.flac")));
    EXPECT_FALSE(AudioFileLoader::isSupported(juce::File("test.mp3")));
    EXPECT_FALSE(AudioFileLoader::isSupported(juce::File("test.txt")));
}

TEST(AudioFileLoaderTest, LoadNonexistentFileReturnsEmpty)
{
    AudioFileLoader loader;
    auto result = loader.load(juce::File("/nonexistent/file.wav"), 44100.0);
    EXPECT_TRUE(result.samples.empty());
}
