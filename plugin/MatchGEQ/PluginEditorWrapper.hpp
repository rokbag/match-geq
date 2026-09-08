#pragma once

#include "PluginProcessor.hpp"
#include "gui/MatchGEQEditor.hpp"

#include <juce_audio_processors/juce_audio_processors.h>

class PluginEditorWrapper : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit PluginEditorWrapper(PluginProcessor&);
    ~PluginEditorWrapper() override;

    void resized() override;

private:
    void timerCallback() override;
    PluginProcessor& processor_;
    float displayedLimitDb_ = 6.0f;
    gui::MatchGEQEditor editor_;
};
