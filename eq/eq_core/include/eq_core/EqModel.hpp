#pragma once

#include "BandParameters.hpp"
#include "IEqModel.hpp"

#include <array>
#include <vector>

namespace eq_core
{

class EqModel : public IEqModel
{
  public:
    EqModel();

    void setBandGain(int bandIndex, float gainDb,
                     SubscriberId excludeSubscriber = NoSubscriber) override;
    float getBandGain(int bandIndex) const override;
    void setAllBandGains(std::span<const float> gains,
                         SubscriberId excludeSubscriber = NoSubscriber) override;

    void setStrength(float strength) override;
    float getStrength() const override;

    void setFreqLow(float band) override;
    float getFreqLow() const override;
    void setFreqHigh(float band) override;
    float getFreqHigh() const override;

    void setBypassed(bool bypassed) override;
    bool isBypassed() const override;

    void resetAllBands() override;
    void beginGesture(int control) override;
    void endGesture(int control) override;

    SubscriberId registerBandChangedCallback(BandCallback cb) override;
    SubscriberId registerAllBandsChangedCallback(AllBandsCallback cb) override;
    SubscriberId registerStrengthChangedCallback(StrengthCallback cb) override;
    SubscriberId registerBypassChangedCallback(BypassCallback cb) override;
    SubscriberId registerFreqRangeChangedCallback(FreqRangeCallback cb) override;

  private:
    std::array<float, kNumBands> gains_{};
    float strength_ = 1.0f;
    float freqLowBand_ = 0.0f;
    float freqHighBand_ = static_cast<float>(kNumBands - 1);
    bool bypassed_ = false;

    std::vector<std::pair<SubscriberId, BandCallback>> bandCallbacks_;
    std::vector<std::pair<SubscriberId, AllBandsCallback>> allBandsCallbacks_;
    std::vector<std::pair<SubscriberId, StrengthCallback>> strengthCallbacks_;
    std::vector<std::pair<SubscriberId, BypassCallback>> bypassCallbacks_;
    std::vector<std::pair<SubscriberId, FreqRangeCallback>> freqRangeCallbacks_;
    SubscriberId nextId_ = 0;
};

} // namespace eq_core
