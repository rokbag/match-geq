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
        return;

    float quantized = quantizeGain(gainDb);
    if (gains_[bandIndex] == quantized)
        return;

    gains_[bandIndex] = quantized;

    for (const auto &[id, cb] : bandCallbacks_)
    {
        if (id != excludeSubscriber)
            cb(bandIndex, quantized);
    }
}

float EqModel::getBandGain(int bandIndex) const
{
    if (bandIndex < 0 || bandIndex >= kNumBands)
        return 0.0f;
    return gains_[bandIndex];
}

void EqModel::setAllBandGains(std::span<const float> gains, SubscriberId excludeSubscriber)
{
    for (int i = 0; i < kNumBands && i < static_cast<int>(gains.size()); ++i)
    {
        gains_[i] = quantizeGain(gains[i]);
    }

    for (const auto &[id, cb] : allBandsCallbacks_)
    {
        if (id != excludeSubscriber)
            cb(gains_);
    }
}

void EqModel::setStrength(float strength)
{
    float clamped = std::clamp(strength, 0.0f, 1.0f);
    if (strength_ == clamped)
        return;
    strength_ = clamped;

    for (const auto &[id, cb] : strengthCallbacks_)
    {
        cb(clamped);
    }
}

float EqModel::getStrength() const
{
    return strength_;
}

void EqModel::setFreqLow(float band)
{
    float clamped = std::clamp(band, 0.0f, static_cast<float>(kNumBands - 1));
    if (freqLowBand_ == clamped)
        return;
    freqLowBand_ = clamped;
    for (const auto& [id, cb] : freqRangeCallbacks_)
        cb(freqLowBand_, freqHighBand_);
}

float EqModel::getFreqLow() const
{
    return freqLowBand_;
}

void EqModel::setFreqHigh(float band)
{
    float clamped = std::clamp(band, 0.0f, static_cast<float>(kNumBands - 1));
    if (freqHighBand_ == clamped)
        return;
    freqHighBand_ = clamped;
    for (const auto& [id, cb] : freqRangeCallbacks_)
        cb(freqLowBand_, freqHighBand_);
}

float EqModel::getFreqHigh() const
{
    return freqHighBand_;
}

void EqModel::setBypassed(bool bypassed)
{
    if (bypassed_ == bypassed)
        return;
    bypassed_ = bypassed;

    for (const auto &[id, cb] : bypassCallbacks_)
    {
        cb(bypassed);
    }
}

bool EqModel::isBypassed() const
{
    return bypassed_;
}

void EqModel::resetAllBands()
{
    gains_.fill(kDefaultGainDb);

    for (const auto &[id, cb] : allBandsCallbacks_)
    {
        cb(gains_);
    }
}

IEqModel::SubscriberId EqModel::registerBandChangedCallback(BandCallback cb)
{
    auto id = nextId_++;
    bandCallbacks_.emplace_back(id, std::move(cb));
    return id;
}

IEqModel::SubscriberId EqModel::registerAllBandsChangedCallback(AllBandsCallback cb)
{
    auto id = nextId_++;
    allBandsCallbacks_.emplace_back(id, std::move(cb));
    return id;
}

IEqModel::SubscriberId EqModel::registerStrengthChangedCallback(StrengthCallback cb)
{
    auto id = nextId_++;
    strengthCallbacks_.emplace_back(id, std::move(cb));
    return id;
}

IEqModel::SubscriberId EqModel::registerBypassChangedCallback(BypassCallback cb)
{
    auto id = nextId_++;
    bypassCallbacks_.emplace_back(id, std::move(cb));
    return id;
}

IEqModel::SubscriberId EqModel::registerFreqRangeChangedCallback(FreqRangeCallback cb)
{
    auto id = nextId_++;
    freqRangeCallbacks_.emplace_back(id, std::move(cb));
    return id;
}

} // namespace eq_core
