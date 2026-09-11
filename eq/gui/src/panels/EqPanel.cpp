#include "EqPanel.hpp"

#include "eq_core/FrequencyTable.hpp"
#include "theme/Colors.hpp"

#include <algorithm>
#include <cmath>

namespace gui
{

EqPanel::EqPanel(eq_core::IEqModel& model) : model_(model)
{
    for (int i = 0; i < eq_core::kNumBands; ++i)
    {
        sliders_[i] = std::make_unique<BandSlider>(i, eq_core::kIsoFrequencies[i]);
        sliders_[i]->setGain(model_.getBandGain(i));
        addAndMakeVisible(*sliders_[i]);

        sliders_[i]->onGainChanged = [this, i](float gain) { model_.setBandGain(i, gain, bandSubscription_.id()); };
        sliders_[i]->onGestureStarted = [this, i]() { model_.beginGesture(i); };
        sliders_[i]->onGestureEnded = [this, i]() { model_.endGesture(i); };
    }

    juce::Component::SafePointer<EqPanel> safeThis(this);

    bandSubscription_ = model_.registerBandChangedCallback(
        [safeThis](int bandIndex, float gainDb)
        {
            juce::MessageManager::callAsync(
                [safeThis, bandIndex, gainDb]()
                {
                    if (safeThis == nullptr) return;
                    if (std::abs(gainDb) > safeThis->currentMaxDb_) safeThis->setRange(12.0f);
                    safeThis->sliders_[bandIndex]->setGain(gainDb);
                });
        });

    allBandsSubscription_ = model_.registerAllBandsChangedCallback(
        [safeThis](std::span<const float> gains)
        {
            juce::MessageManager::callAsync(
                [safeThis, g = std::vector<float>(gains.begin(), gains.end())]()
                {
                    if (safeThis == nullptr) return;
                    for (float gain : g)
                        if (std::abs(gain) > safeThis->currentMaxDb_) safeThis->setRange(12.0f);
                    for (int i = 0; i < eq_core::kNumBands; ++i)
                        safeThis->sliders_[i]->setGain(g[i]);
                });
        });
}

void EqPanel::setRange(float maxDb)
{
    for (int band = 0; band < eq_core::kNumBands; ++band)
        if (std::abs(model_.getBandGain(band)) > maxDb) maxDb = 12.0f;
    currentMaxDb_ = maxDb;
    for (int i = 0; i < eq_core::kNumBands; ++i)
    {
        sliders_[i]->setRange(maxDb);
        sliders_[i]->setGain(model_.getBandGain(i));
    }
    repaint();
}

void EqPanel::resized()
{
    auto bounds = getLocalBounds();
    bounds.removeFromLeft(kScaleLabelWidth);
    bounds.removeFromRight(kScaleLabelWidth);
    sliderArea_ = bounds;

    float sliderWidthF = static_cast<float>(bounds.getWidth()) / eq_core::kNumBands;
    for (int i = 0; i < eq_core::kNumBands; ++i)
    {
        int left = static_cast<int>(bounds.getX() + static_cast<float>(i) * sliderWidthF);
        int right = static_cast<int>(bounds.getX() + static_cast<float>(i + 1) * sliderWidthF);
        sliders_[i]->setBounds(left, bounds.getY(), right - left, bounds.getHeight());
    }
}

void EqPanel::paint(juce::Graphics& g)
{
    if (sliderArea_.isEmpty() || sliders_[0] == nullptr) return;

    float step = (currentMaxDb_ >= 10.0f) ? 3.0f : 2.0f;

    g.setFont(juce::FontOptions(10.0f));

    for (float db = -currentMaxDb_; db <= currentMaxDb_ + 0.01f; db += step)
    {
        float y = sliders_[0]->getYForGain(db);
        bool isZero = (std::abs(db) < 0.01f);

        g.setColour(isZero ? juce::Colours::white.withAlpha(0.20f) : colors::kGridMajor);
        g.drawHorizontalLine(
            static_cast<int>(y), static_cast<float>(sliderArea_.getX()), static_cast<float>(sliderArea_.getRight()));

        juce::String label = isZero ? "0" : (db > 0 ? "+" : "") + juce::String(static_cast<int>(db));
        g.setColour(colors::kTextSecondary);
        g.drawText(
            label, 0, static_cast<int>(y) - 7, kScaleLabelWidth - 3, 14, juce::Justification::centredRight, false);
        g.drawText(
            label,
            getRight() - kScaleLabelWidth + 2,
            static_cast<int>(y) - 7,
            kScaleLabelWidth - 3,
            14,
            juce::Justification::centredLeft,
            false);
    }
}

} // namespace gui
