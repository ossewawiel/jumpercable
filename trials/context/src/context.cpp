#include <jumper/context.hpp>

#include <algorithm>

#if defined(_MSC_VER)
#define JUMPER_NOINLINE __declspec(noinline)
#else
#define JUMPER_NOINLINE [[gnu::noinline]]
#endif

namespace jumper {
namespace {
thread_local const Context* here = nullptr;
}
// Never inline: a compiler may keep the address of a thread_local across a suspension, and then reads the old thread's.
JUMPER_NOINLINE const Context* detail::installed() noexcept { return here; }
JUMPER_NOINLINE detail::Installed::Installed(const Context& context) noexcept : before_(here) { here = &context; }
JUMPER_NOINLINE detail::Installed::~Installed() { here = before_; }

Context current() {
    const Context* c = detail::installed();
    if (!c) throw NoRequest();
    return *c;
}

Context Context::with_identity(Identity identity) const {
    State s = *state_;
    s.identity = std::make_shared<const Identity>(std::move(identity));
    return Context(std::move(s));
}
Context Context::with_trace(Trace trace) const {
    State s = *state_;
    s.trace = trace;
    return Context(std::move(s));
}
Context Context::with_deadline(Clock::time_point deadline) const {
    State s = *state_;
    s.deadline = std::min(s.deadline, deadline);
    return Context(std::move(s));
}
Context Context::inside(const Context& outer) const {
    State s = *state_;
    s.deadline = std::min(s.deadline, outer.deadline());
    s.stop = outer.stop();
    s.route = outer.state_->route;
    s.loop = outer.state_->loop;
    return Context(std::move(s));
}
void Context::check() const {
    if (state_->stop.stop_requested()) throw Cancelled();
    if (state_->deadline != Clock::time_point::max() && Clock::now() >= state_->deadline) throw DeadlineExceeded();
}
std::optional<std::chrono::milliseconds> Context::time_left() const {
    if (state_->stop.stop_requested()) throw Cancelled();
    if (state_->deadline == Clock::time_point::max()) return std::nullopt;
    const auto left = state_->deadline - Clock::now();
    if (left <= Clock::duration::zero()) throw DeadlineExceeded();
    return std::chrono::ceil<std::chrono::milliseconds>(left);
}
} // namespace jumper
