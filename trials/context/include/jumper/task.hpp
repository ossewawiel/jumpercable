// Trial 4. The task, and what it can wait for. C++20.
#pragma once
#include <jumper/context.hpp>

#include <coroutine>
#include <exception>
#include <functional>
#include <tuple>
#include <variant>
#include <vector>

#if defined(__clang__) && __has_cpp_attribute(clang::coro_return_type)
#define JUMPER_TASK [[nodiscard]] [[clang::coro_return_type]] [[clang::coro_lifetimebound]]
#define JUMPER_TASK_WRAPPER [[clang::coro_wrapper]]
#else
#define JUMPER_TASK [[nodiscard]]
#define JUMPER_TASK_WRAPPER
#endif

namespace jumper {
template <class T = void> class Task;

namespace detail {
struct Promise { // The part of a coroutine that src/ sees.
    std::coroutine_handle<> self;
    Promise* continuation = nullptr;
    const Context* context = nullptr; // Belongs to someone who outlives this task: the request, a scope or `with`.
    Loop* home = nullptr;             // Every resume happens there.
    void (*done)(void*) = nullptr;    // For a task that nobody awaits.
    void* done_argument = nullptr;
    void inherit(const Promise& parent) noexcept {
        if (!context) context = parent.context;
        if (!home) home = parent.home;
    }
};
void resume_next(Promise&);        // This loop's next step if the task lives here, else a message to its own loop.
void post(Promise&);               // From any thread. The task may be gone when this returns.
void finished(Promise&) noexcept;  // Last act of a task. Its frame may be gone when this returns.
void run_and_wait(Promise&);       // Blocks this thread. Refuses on a loop and on the blocking pool.
void to_pool(const Promise&, std::function<void()>); // Throws Overloaded.

template <class T> struct Result {
    std::variant<std::monostate, T, std::exception_ptr> value;
    template <class U> void return_value(U&& v) { value.template emplace<1>(std::forward<U>(v)); }
    void unhandled_exception() noexcept { value.template emplace<2>(std::current_exception()); }
    T take() {
        if (value.index() == 2) std::rethrow_exception(std::get<2>(std::move(value)));
        return std::get<1>(std::move(value));
    }
};
template <> struct Result<void> {
    std::exception_ptr error;
    void return_void() noexcept {}
    void unhandled_exception() noexcept { error = std::current_exception(); }
    void take() {
        if (error) std::rethrow_exception(std::move(error));
    }
};

// Waits for an awaitable of somebody else. Whatever thread that one resumes on, the task continues on its own loop.
template <class T> class Adapter : public Native {
public:
    struct promise_type : Result<T> {
        Promise* parent = nullptr;
        Adapter get_return_object() { return Adapter(std::coroutine_handle<promise_type>::from_promise(*this)); }
        std::suspend_always initial_suspend() noexcept { return {}; }
        struct Final {
            bool await_ready() noexcept { return false; }
            void await_suspend(std::coroutine_handle<promise_type> h) noexcept { post(*h.promise().parent); }
            void await_resume() noexcept {}
        };
        Final final_suspend() noexcept { return {}; }
    };
    explicit Adapter(std::coroutine_handle<promise_type> h) : handle_(h) {}
    Adapter(const Adapter&) = delete;
    Adapter& operator=(const Adapter&) = delete;
    ~Adapter() { handle_.destroy(); }
    bool await_ready() const noexcept { return false; }
    template <class P> void await_suspend(std::coroutine_handle<P> parent) {
        handle_.promise().parent = &parent.promise();
        handle_.resume();
    }
    T await_resume() { return handle_.promise().take(); }

private:
    std::coroutine_handle<promise_type> handle_;
};
template <class A> decltype(auto) awaiter_of(A&& a) {
    if constexpr (requires { std::forward<A>(a).operator co_await(); }) return std::forward<A>(a).operator co_await();
    else if constexpr (requires { operator co_await(std::forward<A>(a)); }) return operator co_await(std::forward<A>(a));
    else return std::forward<A>(a);
}
template <class A> using awaited = std::remove_cvref_t<decltype(awaiter_of(std::declval<A>()).await_resume())>;
// Whoever resumes a foreign awaitable may be busy with another request. So its result is fetched under the right context.
// This does not reach the body of a foreign coroutine.
template <class W> struct Within {
    W& inner;
    const Context& context;
    decltype(auto) await_ready() { return inner.await_ready(); }
    decltype(auto) await_suspend(std::coroutine_handle<> h) { return inner.await_suspend(h); }
    decltype(auto) await_resume() {
        Installed here(context);
        return inner.await_resume();
    }
};
template <class A> Adapter<awaited<A>> adapt(A&& a, const Promise* parent) {
    auto&& inner = awaiter_of(std::forward<A>(a));
    co_return co_await Within<std::remove_reference_t<decltype(inner)>>{inner, *parent->context};
}
} // namespace detail

// Starts when it is awaited, and only then. Runs on one loop, and always for one request.
template <class T> class JUMPER_TASK Task : public detail::Native {
public:
    struct promise_type : detail::Promise, detail::Result<T> {
        Task get_return_object() {
            const auto h = std::coroutine_handle<promise_type>::from_promise(*this);
            self = h;
            return Task(h);
        }
        std::suspend_always initial_suspend() noexcept { return {}; }
        struct Final {
            bool await_ready() noexcept { return false; }
            void await_suspend(std::coroutine_handle<promise_type> h) noexcept { detail::finished(h.promise()); }
            void await_resume() noexcept {}
        };
        Final final_suspend() noexcept { return {}; }
        template <class A> decltype(auto) await_transform(A&& a) {
            if constexpr (detail::is_task<A>) return std::forward<A>(a);
            else return detail::adapt(std::forward<A>(a), this);
        }
    };

    Task(Task&& other) noexcept : handle_(std::exchange(other.handle_, {})) {}
    Task& operator=(Task&&) = delete;
    ~Task() {
        if (handle_) handle_.destroy();
    }
    struct Awaiter {
        promise_type& child;
        bool await_ready() const noexcept { return false; }
        template <class P> void await_suspend(std::coroutine_handle<P> parent) {
            static_assert(std::is_base_of_v<detail::Promise, P>, "a jumper::Task can only be awaited inside a jumper::Task");
            child.inherit(parent.promise());
            child.continuation = &parent.promise();
            detail::resume_next(child);
        }
        T await_resume() { return child.take(); }
    };
    Awaiter operator co_await() && noexcept { return Awaiter{handle_.promise()}; }
    promise_type& promise() noexcept { return handle_.promise(); } // For jumper only.

private:
    explicit Task(std::coroutine_handle<promise_type> h) : handle_(h) {}
    std::coroutine_handle<promise_type> handle_;
};

// Ends early with Cancelled or DeadlineExceeded.
class Sleep : public detail::Native {
public:
    explicit Sleep(Clock::time_point until) : until_(until) {}
    Sleep(const Sleep&) = delete;
    Sleep& operator=(const Sleep&) = delete;
    bool await_ready() const noexcept { return false; }
    template <class P> void await_suspend(std::coroutine_handle<P> h) { begin(h.promise()); }
    void await_resume();

private:
    friend class Loop;
    struct Wake {
        Sleep* sleep;
        void operator()() const noexcept;
    };
    void begin(detail::Promise&);
    Clock::time_point until_;
    detail::Promise* task_ = nullptr;
    std::optional<std::stop_callback<Wake>> on_stop_;
};
inline Sleep sleep_until(Clock::time_point t) { return Sleep(t); }
inline Sleep sleep_for(Clock::duration d) {
    const auto now = Clock::now();
    return Sleep(d > Clock::time_point::max() - now ? Clock::time_point::max() : now + d);
}

// The task itself goes to another loop and stays there. Whoever awaits the task still continues at home.
class move_to : public detail::Native {
public:
    explicit move_to(Loop& loop) : loop_(&loop) {}
    bool await_ready() const noexcept { return false; }
    template <class P> void await_suspend(std::coroutine_handle<P> h) {
        h.promise().home = loop_;
        detail::post(h.promise());
    }
    void await_resume() const noexcept {}

private:
    Loop* loop_;
};

// Runs a call that blocks on the blocking pool, for this request. It cannot be interrupted, so its result always arrives. It must not
// use wait() or parallel(): a pool that waits for itself can wait for ever.
template <class F> class blocking : public detail::Native {
    using R = std::invoke_result_t<F&>;

public:
    explicit blocking(F f) : f_(std::move(f)) {}
    blocking(const blocking&) = delete;
    blocking& operator=(const blocking&) = delete;
    bool await_ready() const noexcept { return false; }
    template <class P> void await_suspend(std::coroutine_handle<P> h) {
        detail::to_pool(h.promise(), [this, task = &static_cast<detail::Promise&>(h.promise())] {
            {
                detail::Installed here(*task->context);
                try {
                    task->context->check();
                    if constexpr (std::is_void_v<R>) f_();
                    else result_.return_value(f_());
                } catch (...) { result_.unhandled_exception(); }
            }
            detail::post(*task);
        });
    }
    R await_resume() { return result_.take(); }

private:
    F f_;
    detail::Result<R> result_;
};

namespace detail {
struct Self : Native {
    Promise* promise = nullptr;
    bool await_ready() const noexcept { return false; }
    template <class P> bool await_suspend(std::coroutine_handle<P> h) noexcept {
        promise = &h.promise();
        return false;
    }
    Promise& await_resume() const noexcept { return *promise; }
};
} // namespace detail

// Runs a task under another context, or on another loop.
template <class T> Task<T> with(Context context, Task<T> task) {
    const detail::Promise& self = co_await detail::Self{};
    const Context inner = context.inside(*self.context);
    task.promise().context = &inner;
    co_return co_await std::move(task);
}
template <class T> Task<T> on(Loop& loop, Task<T> task) { // NOLINT: a loop outlives every request.
    task.promise().home = &loop;
    co_return co_await std::move(task);
}

// Owns child tasks. The first failure cancels the others. Nobody passes the end before every child has ended.
class Scope {
public:
    explicit Scope(detail::Promise& owner);
    ~Scope() { stop_.request_stop(); } // For work that a child carried away. The children have all ended.
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
    void start(Task<> child);
    void cancel() { stop_.request_stop(); }

    // For `scope` and `all` only.
    const Context& context() const { return context_; }
    void fail(std::exception_ptr) noexcept;
    void rethrow() const {
        if (error_) std::rethrow_exception(error_);
    }
    struct Join : detail::Native {
        Scope* scope;
        explicit Join(Scope* s) : scope(s) {}
        bool await_ready() const noexcept { return scope->running_ == 0; }
        template <class P> void await_suspend(std::coroutine_handle<P> h) noexcept { scope->waiting_ = &h.promise(); }
        void await_resume() const noexcept {}
    };
    Join join() { return Join(this); }

private:
    static Task<> drive(Scope* scope, Task<> child);
    struct Pass {
        std::stop_source* to;
        void operator()() const noexcept { to->request_stop(); }
    };
    std::stop_source stop_;
    std::stop_token outer_;
    std::stop_callback<Pass> pass_;
    Context context_;
    Loop* home_;
    std::vector<Task<>> children_;
    std::size_t running_ = 0; // Touched on the home loop only.
    detail::Promise* waiting_ = nullptr;
    std::exception_ptr error_;
};

// A number of children that is known only at run time. The locals of `body` die before the children do: a child must own what it
// uses, or use something from outside `body`.
template <class F> Task<> scope(F body) {
    Scope s(co_await detail::Self{});
    std::optional<Task<>> first; // Out here, so that it outlives the children.
    try {
        first.emplace(body(s));
        first->promise().context = &s.context();
        co_await std::move(*first);
    } catch (...) { s.fail(std::current_exception()); }
    co_await s.join();
    s.rethrow();
}

namespace detail {
template <class T> Task<> keep(Task<T> task, std::optional<T>* out) { out->emplace(co_await std::move(task)); }
} // namespace detail

// Awaits all of them, together. The children may use the caller's locals.
template <class... T>
    requires(sizeof...(T) > 0 && (!std::is_void_v<T> && ...))
Task<std::tuple<T...>> all(Task<T>... tasks) {
    std::tuple<std::optional<T>...> out;
    Scope s(co_await detail::Self{});
    try {
        std::apply([&](auto&... o) { (s.start(detail::keep(std::move(tasks), &o)), ...); }, out);
    } catch (...) { s.fail(std::current_exception()); }
    co_await s.join();
    s.rethrow();
    co_return std::apply([](auto&... o) { return std::tuple<T...>(std::move(*o)...); }, out);
}
template <class... T>
    requires(sizeof...(T) > 0 && (std::is_void_v<T> && ...))
Task<> all(Task<T>... tasks) {
    Scope s(co_await detail::Self{});
    try {
        (s.start(std::move(tasks)), ...);
    } catch (...) { s.fail(std::current_exception()); }
    co_await s.join();
    s.rethrow();
}

// Plain code waits for awaiting code: the loop works, and this pool thread waits.
template <class T> T wait(Task<T> task) {
    detail::run_and_wait(task.promise());
    return task.promise().take();
}
inline Task<> pause(Clock::duration d) { co_await sleep_for(d); }
// The plain form of `all`, on the threads for plain requests. The caller helps, so it cannot deadlock on a full pool.
void parallel(std::vector<std::function<void()>> jobs);
} // namespace jumper
