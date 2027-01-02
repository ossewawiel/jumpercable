#include "http/src/bodies.hpp"

#include "check.hpp"

#include <atomic>
#include <cstddef>
#include <cstdio>
#include <thread>
#include <vector>

namespace {
using jumper::detail::body_share;
using jumper::detail::body_total;

void one_share() {
    body_total all(10);
    {
        body_share one(all), other(all);
        CHECK(one.take(4) && one.take(3) && all.held() == 7);
        CHECK(one.would_fit(3) && !one.would_fit(4) && !other.take(4) && all.held() == 7); // What is refused takes nothing.
        CHECK(other.take(3) && all.held() == 10 && one.would_fit(0) && !one.would_fit(1));
        one.give_back();
        one.give_back(); // The second time there is nothing left to give.
        CHECK_EQ(all.held(), 3u);
        CHECK(one.take(7));
    }
    CHECK_EQ(all.held(), 0u);
}

// Threads that meet at the same number all the time. An update that is lost lets too much in, or leaves a rest behind.
void many_threads_at_one_count() {
    constexpr std::size_t limit = 10, threads = 8, rounds = 100'000;
    body_total all(limit);
    std::atomic<std::size_t> really{0}, taken{0}, refused{0}, count_over{0}, really_over{0}; // `really`: counted here, beside the count under test.
    std::atomic<std::size_t> ready{0};
    {
        std::vector<std::jthread> workers;
        for (std::size_t at = 0; at < threads; ++at)
            workers.emplace_back([&, at] {
                ++ready;
                while (ready < threads) std::this_thread::yield();
                for (std::size_t round = 0; round < rounds; ++round) {
                    const std::size_t size = 1 + (round + at) % 4;
                    body_share mine(all);
                    std::size_t got = 0;
                    for (int piece = 0; piece < 2; ++piece) { // As a body that arrives in two pieces.
                        if (!mine.take(size)) {
                            ++refused;
                            break;
                        }
                        got += size;
                        ++taken;
                        if (really.fetch_add(size) + size > limit) ++really_over;
                        if (all.held() > limit) ++count_over;
                    }
                    really -= got; // Before the bytes are free for another thread.
                    if (round % 2 == 0) mine.give_back(); // Otherwise its end gives them back.
                }
            });
    }
    CHECK_EQ(count_over.load(), 0u);
    CHECK_EQ(really_over.load(), 0u);
    CHECK_EQ(all.held(), 0u);
    CHECK(taken > 0);
    std::printf("     %zu pieces were taken, and %zu refused\n", taken.load(), refused.load());
}

} // namespace

int main(int argc, char** argv) { return check::run(argc, argv, {{"one_share", one_share}, {"many_threads_at_one_count", many_threads_at_one_count}}); }
