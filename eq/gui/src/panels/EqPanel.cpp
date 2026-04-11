#include "EqPanel.hpp"

#include "eq_core/FrequencyTable.hpp"

#include <algorithm>
#include <cmath>

namespace gui
{

EqPanel::EqPanel(eq_core::IEqModel &model) : model_(model)
{
    for (int i = 0; i < eq_core::kNumBands; ++i)
    {
        sliders_[i] = std::make_unique<BandSlider>(i, eq_core::kIsoFrequencies[i]);
        sliders_[i]->setGain(model_.getBandGain(i));
        addAndMakeVisible(*sliders_[i]);

        sliders_[i]->onGainChanged = [this, i](float gain)
        {
            model_.setBandGain(i, gain, bandSubId_);
            std::array<float, eq_core::kNumBands> gains;
            for (int j = 0; j < eq_core::kNumBands; ++j)
                gains[j] = model_.getBandGain(j);
            curveDisplay_.updateGains(gains);
        };
    }

    addAndMakeVisible(curveDisplay_);
    addAndMakeVisible(resetButton_);
    addAndMakeVisible(rangeButton_);

    resetButton_.onClick = [this]() { model_.resetAllBands(); };

    rangeButton_.onClick = [this]()
    {
        currentMaxDb_ = (currentMaxDb_ == 6.0f) ? 12.0f : 6.0f;
        rangeButton_.setButtonText(currentMaxDb_ == 6.0f ? "+-6 dB" : "+-12 dB");
        curveDisplay_.setDisplayRange(currentMaxDb_);
        repaint();
        for (int i = 0; i < eq_core::kNumBands; ++i)
        {
            sliders_[i]->setRange(currentMaxDb_);
            float clamped = std::clamp(sliders_[i]->getGain(), -currentMaxDb_, currentMaxDb_);
            if (clamped != sliders_[i]->getGain())
            {
                sliders_[i]->setGain(clamped);
                model_.setBandGain(i, clamped, bandSubId_);
            }
        }
    };

    // Model → GUI callbacks (SafePointer + callAsync)
    juce::Component::SafePointer<EqPanel> safeThis(this);

    bandSubId_ = model_.registerBandChangedCallback(
        [safeThis](int bandIndex, float gainDb)
        {
            juce::MessageManager::callAsync(
                [safeThis, bandIndex, gainDb]()
                {
                    if (safeThis == nullptr)
                        return;
                    safeThis->sliders_[bandIndex]->setGain(gainDb);
                    // Update curve
                    std::array<float, eq_core::kNumBands> gains;
                    for (int i = 0; i < eq_core::kNumBands; ++i)
                        gains[i] = safeThis->model_.getBandGain(i);
                    safeThis->curveDisplay_.updateGains(gains);
                });
        });

    allBandsSubId_ = model_.registerAllBandsChangedCallback(
        [safeThis](std::span<const float> gains)
        {
            juce::MessageManager::callAsync(
                [safeThis, g = std::vector<float>(gains.begin(), gains.end())]()
                {
                    if (safeThis == nullptr)
                        return;
                    for (int i = 0; i < eq_core::kNumBands; ++i)
                        safeThis->sliders_[i]->setGain(g[i]);
                    safeThis->curveDisplay_.updateGains(g);
                });
        });

    model_.registerStrengthChangedCallback(
        [safeThis](float strength)
        {
            juce::MessageManager::callAsync(
                [safeThis, strength]()
                {
                    if (safeThis == nullptr)
                        return;
                    safeThis->curveDisplay_.updateStrength(strength);
                });
        });

    // Initial curve state
    std::array<float, eq_core::kNumBands> initGains;
    for (int i = 0; i < eq_core::kNumBands; ++i)
        initGains[i] = model_.getBandGain(i);
    curveDisplay_.setDisplayRange(currentMaxDb_);
    curveDisplay_.updateGains(initGains);
    curveDisplay_.updateStrength(model_.getStrength());
}

void EqPanel::resized()
{
    auto bounds = getLocalBounds();
    auto bottomBar = bounds.removeFromBottom(30);
    resetButton_.setBounds(bottomBar.removeFromRight(80));
    rangeButton_.setBounds(bottomBar.removeFromRight(80));
    curveDisplay_.setBounds(bounds.removeFromTop(bounds.getHeight() / 3));

    bounds.removeFromLeft(kScaleLabelWidth);
    sliderArea_ = bounds;

    int sliderWidth = bounds.getWidth() / eq_core::kNumBands;
    for (int i = 0; i < eq_core::kNumBands; ++i)
    {
        sliders_[i]->setBounds(bounds.removeFromLeft(sliderWidth));
    }
}

void EqPanel::paint(juce::Graphics &g)
{
    if (sliderArea_.isEmpty())
        return;

    // Track area: full slider height minus the 16px frequency label at bottom
    float trackTop = static_cast<float>(sliderArea_.getY());
    float trackBottom = static_cast<float>(sliderArea_.getBottom()) - 16.0f;
    float centerY = (trackTop + trackBottom) * 0.5f;
    float halfHeight = (trackBottom - trackTop) * 0.5f;

    float step = (currentMaxDb_ >= 10.0f) ? 3.0f : 2.0f;

    g.setFont(juce::FontOptions(9.0f));

    for (float db = -currentMaxDb_; db <= currentMaxDb_ + 0.01f; db += step)
    {
        float y = centerY - (db / currentMaxDb_) * halfHeight;
        bool isZero = (std::abs(db) < 0.01f);

        g.setColour(juce::Colours::grey.withAlpha(isZero ? 0.5f : 0.2f));
        g.drawHorizontalLine(static_cast<int>(y),
                             static_cast<float>(sliderArea_.getX()),
                             static_cast<float>(sliderArea_.getRight()));

        juce::String label = isZero ? "0" : (db > 0 ? "+" : "") + juce::String(static_cast<int>(db));
        g.setColour(juce::Colours::grey.withAlpha(0.7f));
        g.drawText(label, 0, static_cast<int>(y) - 6, kScaleLabelWidth - 2, 12,
                   juce::Justification::centredRight, false);
    }
}

} // namespace gui
