// What the carrier and the task cost. Build with optimisation. Best of five rounds each.
#include <jumper/engine.hpp>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <new>

static std::atomic<long> bytes = 0, blocks = 0;
void* operator new(std::size_t n) {
    bytes += static_cast<long>(n);
    ++blocks;
    if (void* p = std::malloc(n)) return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

using jumper::Clock, jumper::Task;
static Task<int> one() { co_return 1; }
template <class F> double nanoseconds(int n, F f) {
    double best = 1e18;
    for (int round = 0; round < 5; ++round) {
        const auto t = Clock::now();
        for (int i = 0; i < n; ++i) f();
        best = std::min(best, std::chrono::duration<double, std::nano>(Clock::now() - t).count() / n);
    }
    return best;
}
int main() {
    jumper::Engine engine({.loops = 2});
    auto arrival = [] { return jumper::Arrival{.route = "GET /x", .identity = jumper::Identity{"ann"}}; };
    engine.plain(arrival(), [] {
        const auto c = jumper::current();
        long sum = 0;
        std::printf("read the current context          %8.1f ns\n", nanoseconds(1'000'000, [&] { sum += jumper::current().route().size() != 0; }));
        std::printf("a new context with a deadline     %8.1f ns\n", nanoseconds(200'000, [&] { sum += c.with_deadline(Clock::now()).deadline() == Clock::time_point{}; }));
        std::printf("plain wait for an awaiting call   %8.0f ns\n", nanoseconds(5'000, [&] { sum += jumper::wait(one()); }));
        if (sum == 0) std::puts("");
    }).wait();
    engine.awaiting(arrival(), [&]() -> Task<> {
        auto time = [](const char* name, int n, auto f) -> Task<> {
            double best = 1e18;
            for (int round = 0; round < 5; ++round) {
                const auto t = Clock::now();
                co_await f(n);
                best = std::min(best, std::chrono::duration<double, std::nano>(Clock::now() - t).count() / n);
            }
            std::printf("%-34s%8.0f ns\n", name, best);
        };
        co_await time("await a task", 200'000, [](int n) -> Task<> { for (int i = 0; i < n; ++i) (void)co_await one(); });
        co_await time("await two together with all", 50'000, [](int n) -> Task<> { for (int i = 0; i < n; ++i) (void)co_await jumper::all(one(), one()); });
        co_await time("move to another loop", 5'000, [&](int n) -> Task<> { for (int i = 0; i < n; ++i) co_await jumper::move_to(engine.loop(static_cast<unsigned>(i) % 2)); });
        co_await time("a call on the blocking pool", 5'000, [](int n) -> Task<> { for (int i = 0; i < n; ++i) co_await jumper::blocking([] {}); });
    }).wait();
    for (auto [name, memory] : {std::pair("one task", false), std::pair("one waiting request", true)}) {
        const long b = bytes, k = blocks;
        if (memory) {
            std::vector<jumper::Request> all;
            all.reserve(1000);
            const long b0 = bytes, k0 = blocks;
            for (int i = 0; i < 1000; ++i) all.push_back(engine.awaiting(arrival(), []() -> Task<> { co_await jumper::sleep_for(std::chrono::milliseconds(200)); }));
            for (auto& r : all) r.wait();
            std::printf("%-34s%8ld bytes in %ld blocks\n", name, (bytes - b0) / 1000, (blocks - k0) / 1000);
        } else {
            { auto t = one(); }
            std::printf("%-34s%8ld bytes in %ld blocks\n", name, bytes - b, blocks - k);
        }
    }
}
