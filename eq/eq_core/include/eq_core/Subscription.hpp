#pragma once

#include <functional>

namespace eq_core
{

class Subscription
{
public:
    Subscription();
    Subscription(int id, std::function<void()>);
    ~Subscription();
    Subscription(Subscription&&) noexcept;
    Subscription& operator=(Subscription&&) noexcept;
    Subscription(const Subscription&) = delete;
    Subscription& operator=(const Subscription&) = delete;

    void disconnect();
    int id() const;

private:
    int id_ = -1;
    std::function<void()> disconnect_;
};

} // namespace eq_core
