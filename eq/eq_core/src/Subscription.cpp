#include "eq_core/Subscription.hpp"

#include <utility>

namespace eq_core
{

Subscription::Subscription() = default;
Subscription::Subscription(int id, std::function<void()> disconnect) : id_(id), disconnect_(std::move(disconnect)) {}
Subscription::~Subscription()
{
    disconnect();
}
Subscription::Subscription(Subscription&& other) noexcept
    : id_(std::exchange(other.id_, -1)), disconnect_(std::exchange(other.disconnect_, {}))
{
}
Subscription& Subscription::operator=(Subscription&& other) noexcept
{
    if (this != &other)
    {
        disconnect();
        id_ = std::exchange(other.id_, -1);
        disconnect_ = std::exchange(other.disconnect_, {});
    }
    return *this;
}
void Subscription::disconnect()
{
    id_ = -1;
    if (auto action = std::exchange(disconnect_, {}))
    {
        action();
    }
}
int Subscription::id() const
{
    return id_;
}

} // namespace eq_core
