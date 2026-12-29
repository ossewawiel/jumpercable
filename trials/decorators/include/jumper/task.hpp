// Trial 5, throwaway code. The smallest awaiting task and loop that the decorators can be tried with. Trial 4 has the real questions.
#pragma once

#include "basics.hpp"

#include <coroutine>
#include <exception>
#include <list>
#include <map>

#if defined(__clang__)
#define JUMPER_TASK [[nodiscard, clang::coro_return_type, clang::coro_lifetimebound]]
#define JUMPER_CORO_WRAPPER [[clang::coro_wrapper]]
// A call on a temporary wrapper moves the wrapper into the task, so only the arguments must live on. Without this, Clang refuses the call.
#define JUMPER_MOVES_ITSELF [[clang::coro_wrapper, clang::coro_disable_lifetimebound]]
#define JUMPER_KEEPS_ALIVE [[clang::lifetimebound]]
#else
#define JUMPER_TASK [[nodiscard]]
#define JUMPER_CORO_WRAPPER
#define JUMPER_MOVES_ITSELF
#define JUMPER_KEEPS_ALIVE
#endif

namespace jumper {

template <class T> class Task;
class Loop;

namespace detail {

struct PromiseBase {
    Request const* request = nullptr;
    std::coroutine_handle<> then;
    Request const* then_request = nullptr;
    std::exception_ptr error;

    struct Final {
        bool await_ready() const noexcept { return false; }
        template <class P> std::coroutine_handle<> await_suspend(std::coroutine_handle<P> done) const noexcept {
            enter(done.promise().then_request);
            return done.promise().then;
        }
        void await_resume() const noexcept {}
    };
    std::suspend_always initial_suspend() const noexcept { return {}; }
    Final final_suspend() const noexcept { return {}; }
    void unhandled_exception() noexcept { error = std::current_exception(); }
};
template <class T> struct Promise : PromiseBase {
    std::optional<T> value;
    Task<T> get_return_object();
    template <class U> void return_value(U&& u) { value.emplace(std::forward<U>(u)); }
    T take() { return std::move(*value); }
};
template <> struct Promise<void> : PromiseBase {
    Task<void> get_return_object();
    void return_void() const noexcept {}
    void take() const noexcept {}
};

} // namespace detail

template <class T = void> class JUMPER_TASK Task {
public:
    using promise_type = detail::Promise<T>;
    using value_type = T;
    explicit Task(std::coroutine_handle<promise_type> frame) noexcept : frame_(frame) {}
    Task(Task&& other) noexcept : frame_(std::exchange(other.frame_, {})) {}
    Task& operator=(Task&&) = delete;
    ~Task() {
        if (frame_) frame_.destroy();
    }

    struct Awaiter {
        std::coroutine_handle<promise_type> child;
        Request const* request;
        bool await_ready() const noexcept { return false; }
        template <class P> std::coroutine_handle<> await_suspend(std::coroutine_handle<P> parent) const noexcept {
            auto& it = child.promise();
            it.then = parent;
            it.then_request = parent.promise().request;
            it.request = request ? request : it.then_request;
            detail::enter(it.request);
            return child;
        }
        T await_resume() const {
            if (child.promise().error) std::rethrow_exception(child.promise().error);
            return child.promise().take();
        }
    };
    Awaiter operator co_await() && noexcept { return {frame_, nullptr}; }
    // The same, and the task runs for this request. The caller keeps the request alive.
    Awaiter under(Request const& request) && noexcept { return {frame_, &request}; }

private:
    friend Loop;
    std::coroutine_handle<promise_type> frame_;
};

template <class T> Task<T> detail::Promise<T>::get_return_object() {
    return Task<T>{std::coroutine_handle<Promise>::from_promise(*this)};
}
inline Task<void> detail::Promise<void>::get_return_object() { return Task<void>{std::coroutine_handle<Promise>::from_promise(*this)}; }

template <class T> struct task_value { static constexpr bool is_task = false; using type = T; };
template <class T> struct task_value<Task<T>> { static constexpr bool is_task = true; using type = T; };

// One thread, many requests.
class Loop {
public:
    explicit Loop(Clock& clock) : clock_(clock) {}
    void start(Task<> task, Request request = {});
    void run();
    template <class T> T wait(Task<T> task, Request request = {}) {
        std::exception_ptr error;
        if constexpr (std::is_void_v<T>) {
            start(keep(std::move(task), error), request);
            run();
            if (error) std::rethrow_exception(error);
        } else {
            std::optional<T> value;
            start(keep(std::move(task), value, error), request);
            run();
            if (error) std::rethrow_exception(error);
            return std::move(*value);
        }
    }
    static void later(std::coroutine_handle<>, Request const*, Duration);

private:
    template <class T> static Task<> keep(Task<T> task, std::optional<T>& value, std::exception_ptr& error) {
        try {
            value.emplace(co_await std::move(task));
        } catch (...) {
            error = std::current_exception();
        }
    }
    static Task<> keep(Task<> task, std::exception_ptr& error) {
        try {
            co_await std::move(task);
        } catch (...) {
            error = std::current_exception();
        }
    }
    struct Waiting {
        std::coroutine_handle<> what;
        Request const* request;
    };
    Clock& clock_;
    std::multimap<Moment, Waiting> waiting_;
    std::list<std::pair<Request, Task<>>> tasks_;
};

// Lets other requests run, for at least this long.
struct Pause {
    Duration time;
    bool await_ready() const noexcept { return false; }
    template <class P> void await_suspend(std::coroutine_handle<P> self) const { Loop::later(self, self.promise().request, time); }
    void await_resume() const noexcept {}
};

} // namespace jumper
