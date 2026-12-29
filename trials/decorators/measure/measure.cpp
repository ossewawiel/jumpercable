// What a decorator costs in one call, next to the same work written by hand. Build optimised.
#include <jumper/decorators.hpp>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <new>

namespace {
std::atomic<long> allocations = 0, bytes = 0;
}
void* operator new(std::size_t size) {
    allocations.fetch_add(1, std::memory_order_relaxed);
    bytes.fetch_add(static_cast<long>(size), std::memory_order_relaxed);
    if (void* p = std::malloc(size)) return p;
    throw std::bad_alloc{};
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

using namespace std::chrono_literals;
using jumper::Task;
using jumper::Transaction;

namespace {

struct Empty : jumper::Session { // does nothing, so that only our own part is measured
    void run(std::string_view) override {}
    Task<> run_later(std::string_view) override { co_return; }
    void broken() noexcept override {}
};
struct Fast : jumper::Database {
    std::unique_ptr<jumper::Session> take() override { return std::make_unique<Empty>(); }
};

volatile int sink = 0;
template <class F> void row(char const* what, F f) { // f(n) does the work n times
    constexpr int n = 100'000;
    double best = 1e9;
    long a = 0, b = 0;
    for (int round = 0; round < 7; ++round) {
        long const a0 = allocations, b0 = bytes;
        auto const start = std::chrono::steady_clock::now();
        f(n);
        std::chrono::duration<double, std::nano> const took = std::chrono::steady_clock::now() - start;
        best = std::min(best, took.count() / n);
        a = (allocations - a0) / n;
        b = (bytes - b0) / n;
    }
    std::printf("%-46s %8.1f ns %4ld allocations %5ld bytes\n", what, best, a, b);
}
template <class F> auto plain(F const& f) {
    return [&f](int n) { for (int i = 0; i < n; ++i) sink = sink + f(i & 7); };
}
template <class F> auto later(F const& f) {
    return [&f](int n) {
        jumper::Loop loop{jumper::Clock::real()};
        auto all = [&]() -> Task<> { for (int i = 0; i < n; ++i) sink = sink + co_await f(i & 7); };
        loop.wait(all());
    };
}

} // namespace

int main() {
    Fast db;
    jumper::RetryPolicy const policy{.attempts = 3, .delay = 50ms, .jitter = 10ms, .on = {jumper::Kind::deadlock}};
    auto work = [](int n) { return n + sink; };
    auto in = [](Transaction& tx, int n) { tx.run("x"); return n + sink; };
    auto work_later = [](int n) -> Task<int> { co_return n + sink; };
    auto in_later = [](Transaction& tx, int n) -> Task<int> { co_await tx.run_later("x"); co_return n + sink; };
    jumper::Cache<int, int> cache{"c"};

    row("plain: the function alone", plain(work));
    row("plain: retry", plain(jumper::retry(policy, work)));
    row("plain: cache, found", plain(jumper::cached(cache, work)));
    auto by_hand = [&](int n) {
        Transaction tx{db};
        tx.begin();
        try {
            int const r = in(tx, n);
            tx.commit();
            return r;
        } catch (...) {
            tx.undo();
            throw;
        }
    };
    row("plain: transaction by hand", plain(by_hand));
    row("plain: transaction", plain(jumper::transaction(db, in)));
    row("plain: retry, transaction", plain(jumper::retry(policy, jumper::transaction(db, in))));
    row("awaiting: the function alone", later(work_later));
    row("awaiting: retry", later(jumper::retry(policy, work_later)));
    row("awaiting: transaction", later(jumper::transaction(db, in_later)));
    row("awaiting: retry, transaction", later(jumper::retry(policy, jumper::transaction(db, in_later))));
}
