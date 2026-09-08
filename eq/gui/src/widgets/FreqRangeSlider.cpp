#include "FreqRangeSlider.hpp"

#include "eq_core/FreqEnvelope.hpp"
#include "theme/Colors.hpp"

#include <algorithm>
#include <cmath>

namespace gui
{

void FreqRangeSlider::setValues(float low, float high)
{
    lowBand_ = low;
    highBand_ = high;
    repaint();
}

float FreqRangeSlider::bandToX(float band) const
{
    return (band + 0.5f) / static_cast<float>(eq_core::kNumBands) * static_cast<float>(getWidth());
}

float FreqRangeSlider::xToBand(float x) const
{
    float band = x / static_cast<float>(getWidth()) * static_cast<float>(eq_core::kNumBands) - 0.5f;
    return std::clamp(band, 0.0f, static_cast<float>(eq_core::kNumBands - 1));
}

void FreqRangeSlider::paint(juce::Graphics& g)
{
    constexpr float kTrackH = 2.0f;
    constexpr float kHandleR = 5.0f;

    float w = static_cast<float>(getWidth());
    float h = static_cast<float>(getHeight());
    float trackY = h * 0.5f;

    float lowX = bandToX(lowBand_);
    float highX = bandToX(highBand_);
    float lowFadeX = std::max(0.0f, bandToX(lowBand_ - eq_core::kFreqEnvelopeFadeBands));
    float highFadeX = std::min(w, bandToX(highBand_ + eq_core::kFreqEnvelopeFadeBands));

    // Trapezoid fill — shows envelope shape
    juce::Path trap;
    trap.startNewSubPath(0.0f, h);
    trap.lineTo(lowFadeX, h);
    trap.lineTo(lowX, 0.0f);
    trap.lineTo(highX, 0.0f);
    trap.lineTo(highFadeX, h);
    trap.lineTo(w, h);
    trap.closeSubPath();
    g.setColour(colors::kCurveActive.withAlpha(0.08f));
    g.fillPath(trap);

    // Track: inactive portions
    g.setColour(juce::Colours::white.withAlpha(0.12f));
    g.fillRect(0.0f, trackY - kTrackH * 0.5f, w, kTrackH);

    // Track: active segment between handles
    g.setColour(colors::kSliderActiveFill);
    g.fillRect(lowX, trackY - kTrackH * 0.5f, highX - lowX, kTrackH);

    // Handles
    auto drawHandle = [&](float x, bool active)
    {
        juce::Colour fill = active ? colors::kSliderActiveFill.withAlpha(1.0f) : colors::kSliderActiveFill.withAlpha(0.75f);
        g.setColour(fill);
        g.fillEllipse(x - kHandleR, trackY - kHandleR, kHandleR * 2.0f, kHandleR * 2.0f);
        g.setColour(juce::Colours::white.withAlpha(0.35f));
        g.drawEllipse(x - kHandleR, trackY - kHandleR, kHandleR * 2.0f, kHandleR * 2.0f, 1.0f);
    };

    drawHandle(lowX, dragging_ == DragTarget::Low);
    drawHandle(highX, dragging_ == DragTarget::High);
}

void FreqRangeSlider::mouseDown(const juce::MouseEvent& e)
{
    constexpr float kHitRadius = 10.0f;
    float mx = static_cast<float>(e.x);
    float lowX = bandToX(lowBand_);
    float highX = bandToX(highBand_);

    if (std::abs(mx - lowX) <= kHitRadius)
        dragging_ = DragTarget::Low;
    else if (std::abs(mx - highX) <= kHitRadius)
        dragging_ = DragTarget::High;
    else
        dragging_ = DragTarget::None;

    if (dragging_ != DragTarget::None && onGestureStarted) onGestureStarted(dragging_ == DragTarget::Low);
    repaint();
}

void FreqRangeSlider::mouseDrag(const juce::MouseEvent& e)
{
    if (dragging_ == DragTarget::None)
        return;

    float band = xToBand(static_cast<float>(e.x));

    if (dragging_ == DragTarget::Low)
    {
        lowBand_ = std::min(band, highBand_);
        if (onLowChanged)
            onLowChanged(lowBand_);
    }
    else
    {
        highBand_ = std::max(band, lowBand_);
        if (onHighChanged)
            onHighChanged(highBand_);
    }

    repaint();
}

void FreqRangeSlider::mouseUp(const juce::MouseEvent&)
{
    if (dragging_ != DragTarget::None && onGestureEnded) onGestureEnded(dragging_ == DragTarget::Low);
    dragging_ = DragTarget::None;
    repaint();
}

void FreqRangeSlider::mouseDoubleClick(const juce::MouseEvent& e)
{
    constexpr float kHitRadius = 10.0f;
    float mx = static_cast<float>(e.x);

    if (std::abs(mx - bandToX(lowBand_)) <= kHitRadius)
    {
        lowBand_ = 0.0f;
        if (onLowChanged)
            onLowChanged(lowBand_);
        repaint();
    }
    else if (std::abs(mx - bandToX(highBand_)) <= kHitRadius)
    {
        highBand_ = static_cast<float>(eq_core::kNumBands - 1);
        if (onHighChanged)
            onHighChanged(highBand_);
        repaint();
    }
}

} // namespace gui
