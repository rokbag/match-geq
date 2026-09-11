#pragma once

#include "BandParameters.hpp"
#include "CallbackList.hpp"
#include "IEqModel.hpp"

#include <array>
#include <vector>

namespace eq_core
{

class EqModel : public IEqModel
{
  public:
    EqModel();
    std::size_t subscriberCount() const override;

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

    Subscription registerBandChangedCallback(BandCallback cb) override;
    Subscription registerAllBandsChangedCallback(AllBandsCallback cb) override;
    Subscription registerStrengthChangedCallback(StrengthCallback cb) override;
    Subscription registerBypassChangedCallback(BypassCallback cb) override;
    Subscription registerFreqRangeChangedCallback(FreqRangeCallback cb) override;

  private:
    std::array<float, kNumBands> gains_{};
    float strength_ = 1.0f;
    float freqLowBand_ = 0.0f;
    float freqHighBand_ = static_cast<float>(kNumBands - 1);
    bool bypassed_ = false;

    CallbackList<void(int, float)> bandCallbacks_;
    CallbackList<void(std::span<const float>)> allBandsCallbacks_;
    CallbackList<void(float)> strengthCallbacks_;
    CallbackList<void(bool)> bypassCallbacks_;
    CallbackList<void(float, float)> freqRangeCallbacks_;
};

} // namespace eq_core
