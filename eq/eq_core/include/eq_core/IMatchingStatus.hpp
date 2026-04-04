#pragma once

#include <functional>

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
    virtual void onStatusChanged(StatusCallback cb) = 0;
};

} // namespace eq_core
