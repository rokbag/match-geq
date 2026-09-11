#pragma once

#include "Subscription.hpp"

#include <cstddef>
#include <functional>
#include <memory>

namespace eq_core
{

template <typename Signature>
class CallbackList;

// Non-realtime publisher. Callbacks execute synchronously under a separate,
// recursive dispatch mutex, never under the owner's data mutex. Keep callbacks
// short; GUI listeners only enqueue work. Disconnect waits for current dispatch.
template <typename... Args>
class CallbackList<void(Args...)>
{
public:
    CallbackList();
    ~CallbackList();
    CallbackList(const CallbackList&) = delete;
    CallbackList& operator=(const CallbackList&) = delete;

    [[nodiscard]] Subscription add(std::function<void(Args...)>);
    void notify(int excludedId, Args... args);
    std::size_t size() const;

private:
    struct State;
    std::shared_ptr<State> state_;
};

} // namespace eq_core
