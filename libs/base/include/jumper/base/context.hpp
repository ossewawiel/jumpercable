// The request context: who asks, for which trace, until when, and whether anybody still wants the answer.
// Contracts: CTX-01, CTX-02, CTX-05, OPS-04. CTX-03 and CTX-04 need jumper-async, which carries the context from wait to wait.
//
//     const jumper::Identity who = jumper::Context::current().identity();     // the same call in plain and in awaiting code
//
// Rules:
//   - The library sets the context: a server for each request, `jumper::TaskScope` for each task that it starts. Code reads it
//     with `jumper::Context::current()`, on the thread that runs it. No parameter carries it (P-06).
//   - A context never changes. `with_identity`, `with_trace` and `with_name` give a new one, and `jumper::with` runs code under it.
//   - It stays the same after a wait, and inside `jumper::blocking` and a plain handler, which run on another thread
//     (CTX-01). No request sees the context of another (CTX-02).
//   - Where the library set none, `current()` answers with an empty context and never throws: nobody asks, there is no
//     trace, no time limit, and nothing is cancelled. That holds in a constructor, in a start or a stop function, in a
//     listener of those, and on a thread of your own. So a log line outside a request has no trace, and writing it is safe.
//   - A domain class does not include this header (P-02). It gets the identity as a parameter from the code that wires it.
#pragma once

#include <jumper/base/error.hpp>

#include <array>
#include <chrono>
#include <memory>
#include <optional>
#include <stop_token>
#include <string>
#include <type_traits>
#include <utility>

// A name in this header may be the same as a global name in the user's file. That is no fault, so the compiler stays quiet about it here.
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(push)
#pragma warning(disable : 4456 4457 4458 4459)
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wshadow"
#endif

namespace jumper {

/// Who a request acts for. An empty Identity is nobody: no login took place. An empty subject gives nobody too.
/// jumper-security fills it in, and adds what a rule needs to it.
///
///     const jumper::Identity who = jumper::Context::current().identity();
///     if (!who) return refuse();
///     audit(who.subject());
class Identity {
public:
    Identity() noexcept = default;
    /// `subject` is the name that the login gave: a user name, or the `sub` of a token.
    explicit Identity(std::string subject);

    /// False for nobody.
    explicit operator bool() const noexcept { return state_ != nullptr; }
    /// Empty for nobody. On a temporary it returns the text itself and no reference.
    const std::string& subject() const& noexcept;
    std::string subject() &&;

private:
    struct State;
    std::shared_ptr<const State> state_; // A copy never throws.
};

/// The place of a request in a trace that spans services, with the three values of W3C Trace Context.
/// All zero means no trace. A server reads it from the `traceparent` header, and a client sends it on.
struct Trace {
    std::array<unsigned char, 16> trace_id{};
    std::array<unsigned char, 8> span_id{};
    unsigned char flags = 0; ///< Bit 0: sampled.

    /// False for no trace.
    explicit operator bool() const noexcept {
        for (const unsigned char byte : trace_id)
            if (byte != 0) return true;
        return false;
    }
    friend bool operator==(const Trace&, const Trace&) = default;
};

/// Thrown by a wait when its work was asked to end: the client went away, the application stops, a time limit is over,
/// another task of the same `jumper::all` failed, or another task of the same `jumper::first` ended first. It is a
/// signal and not an error, so it is no `std::exception`: `catch (const std::exception&)` lets it pass, and a loop that
/// logs its failures and goes on still ends.
///
/// Let it pass. Where a `catch (...)` is needed, end it with `throw;`. Every later wait of the same work throws it
/// again, so cleanup after it is plain code that does not wait. Cleanup that must wait is handed to a `jumper::TaskScope`
/// of a component that stops later.
class Cancelled {};

/// What `jumper::with_timeout` throws to its caller when the time limit ended the work. The work inside the limit was
/// cancelled, and it has ended. The fault carries JUMPER-BASE-0004 and the limit.
class DeadlineExceeded : public Error {
public:
    using Error::Error;
};

namespace detail {
struct context_state; // What a context is made from. Only the library sees inside.
struct task_mark {};  // A base class of jumper::Task, so that this header can tell a task from a plain result.
} // namespace detail

/// What travels with a piece of work: identity, trace, time limit and cancellation, and the name of the work.
/// A Context is a value. A copy is cheap, and it may be kept after its work has ended: `check()` then throws.
/// "Its work" is what has a cancellation of its own: a task of a `jumper::TaskScope`, the tasks of `jumper::all` and
/// `jumper::first`, and the work inside `jumper::with_timeout`. A task that is awaited directly is a part of the
/// work that awaits it. The empty context belongs to no work, and never throws.
class Context {
public:
    /// The empty context: nobody, no trace, no name, no time limit, never cancelled.
    Context() noexcept = default;

    /// The context of the work that this thread runs right now, in plain and in awaiting code. Where the library set
    /// none, the empty context. It never throws.
    static Context current() noexcept;

    Identity identity() const noexcept;
    Trace trace() const noexcept;
    /// What the work is called in reports: the route of a request, such as `GET /orders/{id}`. Empty when nobody named it.
    const std::string& name() const& noexcept;
    std::string name() &&;

    /// What an outgoing call may still take (CTX-05). An empty optional: there is no time limit. The value is never
    /// zero, because zero means "no limit" to many clients and to PostgreSQL: a rest below one millisecond counts as one.
    /// Throws jumper::Cancelled when no time is left, or when the work was asked to end. The call would be for nobody.
    std::optional<std::chrono::milliseconds> time_left() const;

    /// Asked to stop when the work is asked to end, and also when its time limit is over. For code that waits with
    /// tools of the standard library, such as `std::condition_variable_any`.
    /// A `std::stop_callback` on this token runs on the thread that ends the work: a stop function, a timer, another
    /// request. `jumper::Context::current()` is empty in it, so it never shows the request of somebody else (CTX-02).
    /// A callback that is made after the work was asked to end runs at once, where it is made, under the context there.
    std::stop_token stop_token() const noexcept;

    /// Throws jumper::Cancelled when the work was asked to end, or its time limit is over. Call it now and then in a
    /// long computation: nothing can end code that never waits.
    void check() const;

    /// A new context that differs in one value. The time limit and the cancellation cannot be set here: a limit comes
    /// from `jumper::with_timeout`, and a cancellation from the scope that runs the work.
    Context with_identity(Identity identity) const;
    Context with_trace(Trace trace) const;
    Context with_name(std::string name) const;

    explicit Context(std::shared_ptr<const detail::context_state> state) noexcept : state_(std::move(state)) {} // For the library.
    const std::shared_ptr<const detail::context_state>& state() const noexcept { return state_; }             // For the library.

private:
    std::shared_ptr<const detail::context_state> state_; // Null: the empty context.
};

namespace detail {

// Puts a context in use on this thread, and puts the old one back. The context in use has the identity, the trace and
// the name of `wanted`, and the time limit and the cancellation of the context that was in use before.
class context_in_use {
public:
    explicit context_in_use(const Context& wanted);
    ~context_in_use();
    context_in_use(const context_in_use&) = delete;
    context_in_use& operator=(const context_in_use&) = delete;

private:
    Context inner_;
    const Context* before_;
};

} // namespace detail

/// Runs plain code under another context: a piece of work for another user, for example.
///
///     jumper::with(jumper::Context::current().with_identity(jumper::Identity{"ann"}), [&] { orders.archive(id); });
///
/// The code runs with the identity, the trace and the name of `context`. It keeps the time limit and the cancellation
/// of the place where it runs, so nothing escapes those. `jumper::with(context, task)` does the same for a task.
template <class F>
    requires std::is_invocable_v<F&>
decltype(auto) with(const Context& context, F&& function) {
    constexpr bool is_plain_code = !std::is_base_of_v<detail::task_mark, std::remove_cvref_t<std::invoke_result_t<F&>>>;
    static_assert(is_plain_code, "jumper: this lambda only makes the task under the new context, and the task would run under the old one. "
                                 "Pass the task itself: co_await jumper::with(context, task())");
    const detail::context_in_use here(context);
    return std::forward<F>(function)();
}

namespace codes {
/// A time limit ended the work (CTX-05). It arrives as a jumper::DeadlineExceeded. Details: `limit` (as the settings
/// write it: `2s`), and `work` (the name of the work, when it has one).
inline constexpr Code deadline_exceeded{"JUMPER-BASE-0004"};
} // namespace codes

} // namespace jumper

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
