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
    void refreshIrSize();
    PluginProcessor& processor_;
    float displayedLimitDb_ = 6.0f;
    int displayedIrSize_ = 0;
    int displayedActiveIrSize_ = 0;
    gui::MatchGEQEditor editor_;
    juce::ScopedMessageBox referenceWarning_;
};
