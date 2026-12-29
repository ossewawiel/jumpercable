// Does a compiler keep the address of a thread_local across a suspension? Prints how often a coroutine that changed its thread
// read the old thread's variable. A build with optimisation shows it.
#include <coroutine>
#include <cstdio>
#include <exception>
#include <thread>

thread_local int number = 0;
struct Go {
    struct promise_type {
        Go get_return_object() { return {}; }
        std::suspend_never initial_suspend() noexcept { return {}; }
        std::suspend_never final_suspend() noexcept { return {}; }
        void return_void() {}
        void unhandled_exception() { std::terminate(); }
    };
};
struct Move {
    std::jthread* to;
    int n;
    bool await_ready() const noexcept { return false; }
    void await_suspend(std::coroutine_handle<> h) {
        *to = std::jthread([h, n = n] { number = n; h.resume(); });
    }
    void await_resume() const noexcept {}
};
Go walk(std::jthread* threads, int* wrong) {
    number = 1000;
    for (int i = 0; i < 4; ++i) {
        co_await Move{&threads[i], i};
        *wrong += number != i;
    }
}
int main() {
    int wrong = 0;
    {
        std::jthread threads[4];
        walk(threads, &wrong);
        for (auto& t : threads) while (!t.joinable()) std::this_thread::yield();
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
    std::printf("thread_local read in the coroutine itself: wrong %d of 4\n", wrong);
}
