#pragma once

#include <cstddef>
#include "eq_core/BandParameters.hpp"
#include "eq_core/Subscription.hpp"

#include <array>
#include <functional>
#include <string>
#include <vector>

namespace eq_core
{

class IMatchingStatus
{
public:
    enum class State
    {
        Idle,
        Learning,
        Captured,
        Analyzing,
        Ready,
        Error
    };
    using StatusCallback = std::function<void(State state)>;

    virtual ~IMatchingStatus() = default;
    virtual State getState() const = 0;
    virtual float getCapturedDurationSeconds() const = 0;
    virtual int getReferenceFileCount() const = 0;
    virtual std::vector<std::string> getReferenceFileNames() const = 0;
    virtual std::array<float, kNumBands> getLastCorrection() const = 0;
    virtual std::array<float, kNumBands> getRefSpectrumBands() const = 0;
    virtual bool hasRefSpectrum() const = 0;
    [[nodiscard]] virtual Subscription onStatusChanged(StatusCallback cb) = 0;
    virtual std::size_t subscriberCount() const = 0;
};

} // namespace eq_core
