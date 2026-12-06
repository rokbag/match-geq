#include "FreqRangeSlider.hpp"

#include "eq_core/FreqEnvelope.hpp"
#include "theme/MatchGEQLookAndFeel.hpp"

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
    const auto w = static_cast<float>(getWidth());
    const auto lowFadeX = std::max(0.0f, bandToX(lowBand_ - eq_core::kFreqEnvelopeFadeBands));
    const auto highFadeX = std::min(w, bandToX(highBand_ + eq_core::kFreqEnvelopeFadeBands));
    MatchGEQLookAndFeel::forComponent(*this).drawFrequencyRange(
        g,
        getLocalBounds(),
        bandToX(lowBand_),
        bandToX(highBand_),
        lowFadeX,
        highFadeX,
        lowBand_,
        highBand_,
        dragging_ == DragTarget::Low,
        dragging_ == DragTarget::High);
}

void FreqRangeSlider::mouseDown(const juce::MouseEvent& e)
{
    constexpr float kHitRadius = 10.0f;
    float mx = static_cast<float>(e.x);
    float lowX = bandToX(lowBand_);
    float highX = bandToX(highBand_);

    if (std::abs(mx - lowX) <= kHitRadius)
    {
        dragging_ = DragTarget::Low;
    }
    else if (std::abs(mx - highX) <= kHitRadius)
    {
        dragging_ = DragTarget::High;
    }
    else
    {
        dragging_ = DragTarget::None;
    }

    if (dragging_ != DragTarget::None && onGestureStarted)
    {
        onGestureStarted(dragging_ == DragTarget::Low);
    }
    repaint();
}

void FreqRangeSlider::mouseDrag(const juce::MouseEvent& e)
{
    if (dragging_ == DragTarget::None)
    {
        return;
    }

    float band = xToBand(static_cast<float>(e.x));

    if (dragging_ == DragTarget::Low)
    {
        lowBand_ = std::min(band, highBand_);
        if (onLowChanged)
        {
            onLowChanged(lowBand_);
        }
    }
    else
    {
        highBand_ = std::max(band, lowBand_);
        if (onHighChanged)
        {
            onHighChanged(highBand_);
        }
    }

    repaint();
}

void FreqRangeSlider::mouseUp(const juce::MouseEvent&)
{
    if (dragging_ != DragTarget::None && onGestureEnded)
    {
        onGestureEnded(dragging_ == DragTarget::Low);
    }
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
        {
            onLowChanged(lowBand_);
        }
        repaint();
    }
    else if (std::abs(mx - bandToX(highBand_)) <= kHitRadius)
    {
        highBand_ = static_cast<float>(eq_core::kNumBands - 1);
        if (onHighChanged)
        {
            onHighChanged(highBand_);
        }
        repaint();
    }
}

} // namespace gui
