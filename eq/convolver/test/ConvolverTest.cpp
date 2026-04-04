#include "convolver/Convolver.hpp"

#include <gtest/gtest.h>
#include <juce_audio_basics/juce_audio_basics.h>

using namespace convolver;

TEST(ConvolverTest, PrepareDoesNotThrow)
{
    Convolver conv;
    EXPECT_NO_THROW(conv.prepare(44100.0, 512));
}

TEST(ConvolverTest, ProcessSilenceProducesSilence)
{
    Convolver conv;
    conv.prepare(44100.0, 512);

    // Load a delta IR
    std::vector<float> ir(2048, 0.0f);
    ir[0] = 1.0f;
    conv.loadIr(std::move(ir));

    juce::AudioBuffer<float> buffer(2, 512);
    buffer.clear();
    conv.process(buffer);

    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            EXPECT_FLOAT_EQ(buffer.getSample(ch, i), 0.0f);
        }
    }
}

TEST(ConvolverTest, ResetDoesNotThrow)
{
    Convolver conv;
    conv.prepare(44100.0, 512);
    EXPECT_NO_THROW(conv.reset());
}
