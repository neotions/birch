#pragma once

#include "birch/world_play.hpp"

#include <coroutine>
#include <exception>
#include <utility>

namespace birch::app {

// Keeps the suspended world's simulation, presentation ownership and callbacks
// alive on the game thread. No gameplay ticks run on a suspended session.
enum class SessionStop { ready, travel };
struct SessionYield {
    SessionStop stop;
    WorldPlay *world;
};

template<class Result> class WorldSessionTask {
  public:
    struct promise_type {
        Result result{};
        SessionYield yielded{};
        std::exception_ptr failure{};
        WorldSessionTask get_return_object() {
            return WorldSessionTask{Handle::from_promise(*this)};
        }
        std::suspend_always initial_suspend() noexcept { return {}; }
        std::suspend_always final_suspend() noexcept { return {}; }
        std::suspend_always yield_value(SessionYield value) noexcept {
            yielded = value;
            return {};
        }
        void return_value(Result value) noexcept { result = value; }
        void unhandled_exception() noexcept { failure = std::current_exception(); }
    };

    using Handle = std::coroutine_handle<promise_type>;
    WorldSessionTask(WorldSessionTask &&other) noexcept : handle_(std::exchange(other.handle_, {})) {}
    WorldSessionTask &operator=(WorldSessionTask &&) = delete;
    WorldSessionTask(const WorldSessionTask &) = delete;
    ~WorldSessionTask() { if (handle_) handle_.destroy(); }

    void resume() {
        if (!handle_.done())
            handle_.resume();
        if (handle_.promise().failure)
            std::rethrow_exception(handle_.promise().failure);
    }
    [[nodiscard]] bool done() const noexcept { return handle_.done(); }
    [[nodiscard]] Result result() const noexcept { return handle_.promise().result; }
    [[nodiscard]] SessionYield yielded() const noexcept { return handle_.promise().yielded; }

  private:
    explicit WorldSessionTask(Handle handle) : handle_(handle) {}
    Handle handle_;
};

} // namespace birch::app
