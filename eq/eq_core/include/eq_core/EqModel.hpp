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

    void setBypassed(bool bypassed) override;
    bool isBypassed() const override;

    void resetAllBands() override;

    SubscriberId registerBandChangedCallback(BandCallback cb) override;
    SubscriberId registerAllBandsChangedCallback(AllBandsCallback cb) override;
    SubscriberId registerStrengthChangedCallback(StrengthCallback cb) override;
    SubscriberId registerBypassChangedCallback(BypassCallback cb) override;

  private:
    std::array<float, kNumBands> gains_{};
    float strength_ = 1.0f;
    bool bypassed_ = false;

    std::vector<std::pair<SubscriberId, BandCallback>> bandCallbacks_;
    std::vector<std::pair<SubscriberId, AllBandsCallback>> allBandsCallbacks_;
    std::vector<std::pair<SubscriberId, StrengthCallback>> strengthCallbacks_;
    std::vector<std::pair<SubscriberId, BypassCallback>> bypassCallbacks_;
    SubscriberId nextId_ = 0;
};

} // namespace eq_core
