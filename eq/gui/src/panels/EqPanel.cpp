#include "EqPanel.hpp"

#include "eq_core/FrequencyTable.hpp"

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
        { model_.setBandGain(i, gain, bandSubId_); };
    }

    addAndMakeVisible(curveDisplay_);
    addAndMakeVisible(resetButton_);

    resetButton_.onClick = [this]() { model_.resetAllBands(); };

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

    // Initial curve state
    std::array<float, eq_core::kNumBands> initGains;
    for (int i = 0; i < eq_core::kNumBands; ++i)
        initGains[i] = model_.getBandGain(i);
    curveDisplay_.updateGains(initGains);
}

void EqPanel::resized()
{
    auto bounds = getLocalBounds();
    resetButton_.setBounds(bounds.removeFromBottom(30).removeFromRight(80));
    curveDisplay_.setBounds(bounds.removeFromTop(bounds.getHeight() / 3));

    int sliderWidth = bounds.getWidth() / eq_core::kNumBands;
    for (int i = 0; i < eq_core::kNumBands; ++i)
    {
        sliders_[i]->setBounds(bounds.removeFromLeft(sliderWidth));
    }
}

} // namespace gui
