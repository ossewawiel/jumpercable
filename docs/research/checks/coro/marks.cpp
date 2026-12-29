// What Clang's coroutine marks on a task type refuse, and what they warn about. Behind D-48, measured 2026-12-28.
// Run marks.sh. Each case is one way to hand out or keep a task.
#include <coroutine>
#include <exception>
#include <functional>
#include <map>
#include <string>
#include <utility>
#if defined(MARK) && defined(__clang__)
#define TASK_MARKS [[clang::coro_return_type, clang::coro_lifetimebound]]
#define WRAPPER [[clang::coro_wrapper]]
#else
#define TASK_MARKS
#define WRAPPER
#endif
template <class T> struct TASK_MARKS Task {
    struct promise_type {
        T value{};
        Task get_return_object() { return Task{std::coroutine_handle<promise_type>::from_promise(*this)}; }
        std::suspend_always initial_suspend() noexcept { return {}; }
        std::suspend_always final_suspend() noexcept { return {}; }
        void return_value(T given) { value = std::move(given); }
        void unhandled_exception() { std::terminate(); }
    };
    explicit Task(std::coroutine_handle<promise_type> of) : handle(of) {}
    Task(Task&& other) noexcept : handle(std::exchange(other.handle, {})) {}
    ~Task() {
        if (handle) handle.destroy();
    }
    bool await_ready() const noexcept { return false; }
    void await_suspend(std::coroutine_handle<>) const noexcept {}
    T await_resume() { return std::move(handle.promise().value); }
    std::coroutine_handle<promise_type> handle;
};
struct Rates {
    Task<int> rate(std::string currency);
    int base = 0;
};
struct Stock {
    int left = 0;
};
Task<int> fill(Stock& stock);
void start(Task<int> task); // Stands for a scope that keeps the task.

#if CASE == 1 // A table of routes: a std::function that returns a task, filled with an awaiting lambda without captures.
void f() {
    std::map<std::string, std::function<Task<std::string>(std::string)>> routes;
    routes["echo"] = [](std::string body) -> Task<std::string> { co_return body; };
}
#elif CASE == 2 // std::bind_front of an awaiting member function, called.
Task<int> f(Rates* rates, std::string currency) {
    auto call = std::bind_front(&Rates::rate, rates, currency);
    co_return co_await call();
}
#elif CASE == 3 // A lambda with captures that passes a task on, and is no awaiting function.
Task<int> f(Rates* rates, std::string currency) {
    auto call = [rates, currency] { return rates->rate(currency); };
    co_return co_await call();
}
#elif CASE == 4 // std::invoke of an awaiting member function.
Task<int> f(Rates* rates, std::string currency) { co_return co_await std::invoke(&Rates::rate, rates, currency); }
#elif CASE == 5 // A std::function that is called and awaited.
Task<int> f(std::function<Task<int>()> make) { co_return co_await make(); }
#elif CASE == 6 // A table of plain function pointers.
void f() {
    std::map<std::string, Task<std::string> (*)(std::string)> routes;
    routes["echo"] = [](std::string body) -> Task<std::string> { co_return body; };
}
#elif CASE == 7 // A plain function that passes a task on.
Task<int> f(Rates* rates) { return rates->rate("eur"); }
#elif CASE == 8 // Lifetime: a wrapper that returns the task of a local.
WRAPPER Task<int> f() {
    Stock local;
    return fill(local);
}
#elif CASE == 9 // Lifetime: the task of a temporary object, kept in a local.
void f() {
    Task<int> kept = Rates{}.rate("eur");
    static_cast<void>(kept);
}
#elif CASE == 10 // Lifetime: the task of a temporary object, handed to a scope.
void f() { start(Rates{}.rate("eur")); }
#elif CASE == 11 // Lifetime: the task of a local, handed to a scope.
void f() {
    Stock local;
    start(fill(local));
}
#endif
