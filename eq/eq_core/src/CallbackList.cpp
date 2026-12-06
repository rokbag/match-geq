#include "eq_core/CallbackList.hpp"
#include "eq_core/IMatchingStatus.hpp"

#include <map>
#include <mutex>
#include <span>
#include <utility>
#include <vector>

namespace eq_core
{

template <typename... Args>
struct CallbackList<void(Args...)>::State
{
    std::recursive_mutex mutex;
    std::map<int, std::function<void(Args...)>> callbacks;
    int nextId = 0;
};

template <typename... Args>
CallbackList<void(Args...)>::CallbackList() : state_(std::make_shared<State>())
{
}

template <typename... Args>
CallbackList<void(Args...)>::~CallbackList() = default;

template <typename... Args>
Subscription CallbackList<void(Args...)>::add(std::function<void(Args...)> callback)
{
    const std::scoped_lock lock(state_->mutex);
    const int id = state_->nextId++;
    state_->callbacks.emplace(id, std::move(callback));
    return Subscription(
        id,
        [weak = std::weak_ptr<State>(state_), id]
        {
            if (const auto state = weak.lock())
            {
                const std::scoped_lock lock(state->mutex);
                state->callbacks.erase(id);
            }
        });
}

template <typename... Args>
void CallbackList<void(Args...)>::notify(int excludedId, Args... args)
{
    const auto state = state_;
    const std::scoped_lock lock(state->mutex);
    std::vector<int> ids;
    ids.reserve(state->callbacks.size());
    for (const auto& [id, callback] : state->callbacks)
    {
        if (id != excludedId)
        {
            ids.push_back(id);
        }
    }
    for (const int id : ids)
    {
        if (const auto found = state->callbacks.find(id); found != state->callbacks.end())
        {
            // Keep the callable alive if it disconnects itself. A listener removed
            // by an earlier callback is skipped; additions wait for the next event.
            const auto callback = found->second;
            callback(args...);
        }
    }
}

template <typename... Args>
std::size_t CallbackList<void(Args...)>::size() const
{
    const std::scoped_lock lock(state_->mutex);
    return state_->callbacks.size();
}

template class CallbackList<void(int, float)>;
template class CallbackList<void(std::span<const float>)>;
template class CallbackList<void(float)>;
template class CallbackList<void(bool)>;
template class CallbackList<void(float, float)>;
template class CallbackList<void(IMatchingStatus::State)>;

} // namespace eq_core
