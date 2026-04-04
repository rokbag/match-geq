#pragma once

#include "gui/MatchGEQEditor.hpp"
#include "PluginProcessor.hpp"

#include <juce_audio_processors/juce_audio_processors.h>

class PluginEditorWrapper : public juce::AudioProcessorEditor
{
  public:
    explicit PluginEditorWrapper(PluginProcessor &);
    ~PluginEditorWrapper() override = default;

    void resized() override;

  private:
    gui::MatchGEQEditor editor_;
};
