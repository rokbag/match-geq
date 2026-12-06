#pragma once

#include "eq_core/BandParameters.hpp"

#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>

namespace gui
{

class FreqRangeSlider : public juce::Component
{
public:
    std::function<void(float band)> onLowChanged;
    std::function<void(float band)> onHighChanged;
    std::function<void(bool low)> onGestureStarted;
    std::function<void(bool low)> onGestureEnded;

    // Sync values from model without firing callbacks.
    void setValues(float low, float high);

    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;

private:
    float bandToX(float band) const;
    float xToBand(float x) const;

    float lowBand_ = 0.0f;
    float highBand_ = static_cast<float>(eq_core::kNumBands - 1);

    enum class DragTarget
    {
        None,
        Low,
        High
    };
    DragTarget dragging_ = DragTarget::None;
};

} // namespace gui
