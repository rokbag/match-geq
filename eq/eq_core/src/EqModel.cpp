#include "eq_core/EqModel.hpp"

#include <algorithm>

namespace eq_core
{

EqModel::EqModel()
{
    gains_.fill(kDefaultGainDb);
}

void EqModel::beginGesture(int) {}
void EqModel::endGesture(int) {}

void EqModel::setBandGain(int bandIndex, float gainDb, SubscriberId excludeSubscriber)
{
    if (bandIndex < 0 || bandIndex >= kNumBands)
    {
        return;
    }

    float quantized = quantizeGain(gainDb);
    if (gains_[bandIndex] == quantized)
    {
        return;
    }

    gains_[bandIndex] = quantized;

    bandCallbacks_.notify(excludeSubscriber, bandIndex, quantized);
}

float EqModel::getBandGain(int bandIndex) const
{
    if (bandIndex < 0 || bandIndex >= kNumBands)
    {
        return 0.0f;
    }
    return gains_[bandIndex];
}

void EqModel::setAllBandGains(std::span<const float> gains, SubscriberId excludeSubscriber)
{
    for (int i = 0; i < kNumBands && i < static_cast<int>(gains.size()); ++i)
    {
        gains_[i] = quantizeGain(gains[i]);
    }

    allBandsCallbacks_.notify(excludeSubscriber, std::span<const float>(gains_));
}

void EqModel::setStrength(float strength)
{
    float clamped = std::clamp(strength, 0.0f, 1.0f);
    if (strength_ == clamped)
    {
        return;
    }
    strength_ = clamped;

    strengthCallbacks_.notify(NoSubscriber, clamped);
}

float EqModel::getStrength() const
{
    return strength_;
}

void EqModel::setFreqLow(float band)
{
    float clamped = std::clamp(band, 0.0f, static_cast<float>(kNumBands - 1));
    if (freqLowBand_ == clamped)
    {
        return;
    }
    freqLowBand_ = clamped;
    freqRangeCallbacks_.notify(NoSubscriber, freqLowBand_, freqHighBand_);
}

float EqModel::getFreqLow() const
{
    return freqLowBand_;
}

void EqModel::setFreqHigh(float band)
{
    float clamped = std::clamp(band, 0.0f, static_cast<float>(kNumBands - 1));
    if (freqHighBand_ == clamped)
    {
        return;
    }
    freqHighBand_ = clamped;
    freqRangeCallbacks_.notify(NoSubscriber, freqLowBand_, freqHighBand_);
}

float EqModel::getFreqHigh() const
{
    return freqHighBand_;
}

void EqModel::setBypassed(bool bypassed)
{
    if (bypassed_ == bypassed)
    {
        return;
    }
    bypassed_ = bypassed;

    bypassCallbacks_.notify(NoSubscriber, bypassed);
}

bool EqModel::isBypassed() const
{
    return bypassed_;
}

void EqModel::resetAllBands()
{
    gains_.fill(kDefaultGainDb);

    allBandsCallbacks_.notify(NoSubscriber, std::span<const float>(gains_));
}

Subscription EqModel::registerBandChangedCallback(BandCallback cb)
{
    return bandCallbacks_.add(std::move(cb));
}

Subscription EqModel::registerAllBandsChangedCallback(AllBandsCallback cb)
{
    return allBandsCallbacks_.add(std::move(cb));
}

Subscription EqModel::registerStrengthChangedCallback(StrengthCallback cb)
{
    return strengthCallbacks_.add(std::move(cb));
}

Subscription EqModel::registerBypassChangedCallback(BypassCallback cb)
{
    return bypassCallbacks_.add(std::move(cb));
}

Subscription EqModel::registerFreqRangeChangedCallback(FreqRangeCallback cb)
{
    return freqRangeCallbacks_.add(std::move(cb));
}

std::size_t EqModel::subscriberCount() const
{
    return bandCallbacks_.size() + allBandsCallbacks_.size() + strengthCallbacks_.size() + bypassCallbacks_.size() +
        freqRangeCallbacks_.size();
}

} // namespace eq_core
