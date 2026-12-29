// Trial 4. The context carrier: identity, trace, deadline and cancellation of one request. C++20, no coroutine in sight.
#pragma once
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <type_traits>
#include <utility>

namespace jumper {
class Loop;
using Clock = std::chrono::steady_clock;

struct Identity { std::string subject; };
struct Trace {
    std::uint64_t high = 0, low = 0, span = 0;
    bool operator==(const Trace&) const = default;
};

struct Cancelled : std::runtime_error { Cancelled() : runtime_error("the request was cancelled") {} };
struct DeadlineExceeded : std::runtime_error { DeadlineExceeded() : runtime_error("the request ran out of time") {} };
struct Overloaded : std::runtime_error { Overloaded() : runtime_error("the queue is full") {} };
struct NoRequest : std::logic_error { NoRequest() : logic_error("this thread does not run a request. Hand it over with jumper::carry") {} };
struct WouldBlock : std::logic_error { using logic_error::logic_error; };

// Never changes. A copy costs one counter. A `with_` function gives a new one and leaves this one alone.
class Context {
public:
    std::shared_ptr<const Identity> identity() const { return state_->identity; } // Null: nobody logged in.
    Trace trace() const { return state_->trace; }
    Clock::time_point deadline() const { return state_->deadline; } // Clock::time_point::max(): none.
    std::stop_token stop() const { return state_->stop; }
    const std::string& route() const { return *state_->route; } // Lives as long as the engine.

    Context with_identity(Identity) const;
    Context with_trace(Trace) const;
    Context with_deadline(Clock::time_point) const; // Can only bring the deadline nearer.

    // This one, but cancelled together with `outer`, and with no later deadline. `with` does this, so nothing escapes its scope.
    Context inside(const Context& outer) const;

    void check() const; // Throws Cancelled or DeadlineExceeded.
    // What an outgoing call may still take. Nothing: no deadline. Never zero, because zero means "no limit" to PostgreSQL and
    // to many clients. Throws when no time is left.
    std::optional<std::chrono::milliseconds> time_left() const;

    struct State { // For src/ only.
        std::shared_ptr<const Identity> identity;
        Trace trace;
        Clock::time_point deadline = Clock::time_point::max();
        std::stop_token stop;
        const std::string* route = nullptr;
        Loop* loop = nullptr;
    };
    explicit Context(State state) : state_(std::make_shared<const State>(std::move(state))) {}
    const State& state() const { return *state_; }

private:
    std::shared_ptr<const State> state_;
};

Context current(); // The request that this code runs for, in plain and in awaiting code. Throws NoRequest.

namespace detail {
const Context* installed() noexcept;
class Installed { // Sets the context of this thread, and puts the old one back.
public:
    explicit Installed(const Context& context) noexcept;
    ~Installed();
    Installed(const Installed&) = delete;
    Installed& operator=(const Installed&) = delete;

private:
    const Context* before_;
};
struct Native {}; // Our own awaitables. They bring the coroutine back to its own loop by themselves.
template <class T> inline constexpr bool is_task = std::is_convertible_v<std::remove_cvref_t<T>*, const Native*>;
} // namespace detail

// Runs plain code under another context, for example after a login.
template <class F>
    requires std::is_invocable_v<F&>
decltype(auto) with(const Context& context, F&& f) {
    static_assert(!detail::is_task<std::invoke_result_t<F&>>, "this would only make the task under the new context, and run it under the old one. Pass the task itself: with(context, task())");
    const Context inner = context.inside(current());
    detail::Installed here(inner);
    return f();
}
// Takes this request's context along to a thread that jumper does not own. That thread must end before the request does. When the
// request ends, its context is cancelled. Inside `scope`, `all` and `parallel` that already happens when those end.
template <class F> auto carry(F f) {
    static_assert(!detail::is_task<std::invoke_result_t<F&>>, "a task takes its context from whoever awaits it");
    return [context = current(), f = std::move(f)]() mutable -> decltype(auto) {
        detail::Installed here(context);
        return f();
    };
}
} // namespace jumper
