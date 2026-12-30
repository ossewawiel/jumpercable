#include "context_state.hpp"

#include <atomic>
#include <utility>

// A task can go on on another thread. So no function that reads a variable of the thread is ever inlined: a compiler may
// keep the address of such a variable across a wait (trial 4).
#if defined(_MSC_VER)
#define JUMPER_NEVER_INLINED __declspec(noinline)
#else
#define JUMPER_NEVER_INLINED __attribute__((noinline))
#endif

namespace jumper {

struct Identity::State {
    std::string subject;
};
Identity::Identity(std::string subject) {
    if (!subject.empty()) state_ = std::make_shared<const State>(State{std::move(subject)});
}
const std::string& Identity::subject() const& noexcept {
    static const std::string nobody;
    return state_ ? state_->subject : nobody;
}
std::string Identity::subject() && { return state_ ? state_->subject : std::string{}; }

namespace detail {
namespace {
thread_local constinit const Context* here = nullptr;
}

JUMPER_NEVER_INLINED const Context* context_here() noexcept { return here; }
JUMPER_NEVER_INLINED const Context* use_context(const Context* wanted) noexcept { return std::exchange(here, wanted); }

std::shared_ptr<context_state> copy_of(const Context& context) {
    return context.state() ? std::make_shared<context_state>(*context.state()) : std::make_shared<context_state>();
}

void ask_to_stop(std::stop_source& source) noexcept {
    const Context* const before = use_context(nullptr);
    source.request_stop();
    use_context(before);
}

// The identity, the trace and the name of `wanted`, with the time limit and the cancellation of here.
Context context_inside(const Context& wanted) {
    auto made = copy_of(Context::current());
    made->identity = wanted.identity();
    made->trace = wanted.trace();
    made->span = wanted.state() ? wanted.state()->span : nullptr;
    made->name = wanted.name();
    if (made->work && !made->name.empty()) {
        const std::lock_guard lock(made->work->mutex);
        made->work->name = made->name;
    }
    return Context(std::move(made));
}

context_in_use::context_in_use(const Context& wanted) : inner_(context_inside(wanted)), before_(use_context(&inner_)) {}
context_in_use::~context_in_use() { use_context(before_); }
} // namespace detail

Context Context::current() noexcept {
    const Context* const here = detail::context_here();
    return here != nullptr ? *here : Context{};
}
Identity Context::identity() const noexcept { return state_ ? state_->identity : Identity{}; }
Trace Context::trace() const noexcept { return state_ ? state_->trace : Trace{}; }
const std::string& Context::name() const& noexcept {
    static const std::string none;
    return state_ ? state_->name : none;
}
std::string Context::name() && { return state_ ? state_->name : std::string{}; }
std::optional<std::chrono::milliseconds> Context::time_left() const {
    if (!state_) return std::nullopt;
    if (state_->stop.stop_requested()) throw Cancelled{};
    if (!state_->deadline) return std::nullopt;
    const auto left = *state_->deadline - std::chrono::steady_clock::now();
    if (left <= std::chrono::nanoseconds::zero()) throw Cancelled{};
    return std::chrono::ceil<std::chrono::milliseconds>(left); // Never zero: zero means "no limit" to many clients.
}
std::stop_token Context::stop_token() const noexcept { return state_ ? state_->stop : std::stop_token{}; }
void Context::check() const {
    if (!state_) return;
    if (state_->stop.stop_requested()) throw Cancelled{};
    if (state_->deadline && std::chrono::steady_clock::now() >= *state_->deadline) throw Cancelled{};
}
Context Context::with_identity(Identity identity) const {
    auto made = detail::copy_of(*this);
    made->identity = std::move(identity);
    return Context(std::move(made));
}
Context Context::with_trace(Trace trace) const {
    auto made = detail::copy_of(*this);
    if (made->trace != trace) made->span = nullptr;
    made->trace = trace;
    return Context(std::move(made));
}
Context Context::with_name(std::string name) const {
    auto made = detail::copy_of(*this);
    made->name = std::move(name);
    return Context(std::move(made));
}

} // namespace jumper
