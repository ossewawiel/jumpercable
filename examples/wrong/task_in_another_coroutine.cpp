// expect: jumper: a jumper::Task is awaited inside an awaiting function that itself returns a jumper::Task
#include <jumper/async/async.hpp>

#include <coroutine>
#include <exception>

// The coroutine of another library.
struct Other {
    struct promise_type {
        Other get_return_object() { return {}; }
        std::suspend_never initial_suspend() noexcept { return {}; }
        std::suspend_never final_suspend() noexcept { return {}; }
        void return_void() {}
        void unhandled_exception() { std::terminate(); }
    };
};

jumper::Task<> ship(int order);

Other handle(int order) {
    co_await ship(order); // wrong
}
