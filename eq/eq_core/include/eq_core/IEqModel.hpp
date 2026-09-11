#pragma once

#include "Subscription.hpp"

#include <cstddef>
#include <functional>
#include <span>

namespace eq_core
{

class IEqModel
{
  public:
    using BandCallback = std::function<void(int bandIndex, float gainDb)>;
    using AllBandsCallback = std::function<void(std::span<const float> gains)>;
    using StrengthCallback = std::function<void(float strength)>;
    using BypassCallback = std::function<void(bool bypassed)>;
    using FreqRangeCallback = std::function<void(float lowBand, float highBand)>;

    using SubscriberId = int;
    static constexpr SubscriberId NoSubscriber = -1;
    static constexpr int StrengthControl = 31;
    static constexpr int FreqLowControl = 32;
    static constexpr int FreqHighControl = 33;
    static constexpr int BypassControl = 34;

    virtual ~IEqModel() = default;
    virtual std::size_t subscriberCount() const = 0;

    virtual void setBandGain(int bandIndex, float gainDb,
                             SubscriberId excludeSubscriber = NoSubscriber) = 0;
    virtual float getBandGain(int bandIndex) const = 0;
    virtual void setAllBandGains(std::span<const float> gains,
                                 SubscriberId excludeSubscriber = NoSubscriber) = 0;

    virtual void setStrength(float strength) = 0;
    virtual float getStrength() const = 0;

    virtual void setFreqLow(float band) = 0;
    virtual float getFreqLow() const = 0;
    virtual void setFreqHigh(float band) = 0;
    virtual float getFreqHigh() const = 0;

    virtual void setBypassed(bool bypassed) = 0;
    virtual bool isBypassed() const = 0;

    virtual void resetAllBands() = 0;

    // Controls 0..30 are band gains; the remaining controls are named above.
    virtual void beginGesture(int control) = 0;
    virtual void endGesture(int control) = 0;

    [[nodiscard]] virtual Subscription registerBandChangedCallback(BandCallback cb) = 0;
    [[nodiscard]] virtual Subscription registerAllBandsChangedCallback(AllBandsCallback cb) = 0;
    [[nodiscard]] virtual Subscription registerStrengthChangedCallback(StrengthCallback cb) = 0;
    [[nodiscard]] virtual Subscription registerBypassChangedCallback(BypassCallback cb) = 0;
    [[nodiscard]] virtual Subscription registerFreqRangeChangedCallback(FreqRangeCallback cb) = 0;
};

} // namespace eq_core
