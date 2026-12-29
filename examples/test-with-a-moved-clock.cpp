// Task: test work that waits, without waiting (TST-04, TST-03).
//
// Time is a component: jumper::Clock. A test puts a jumper::TestClock in its place. That clock stands still until the
// test moves it, and it also drives every sleep_for and every time limit of the application.
// `advance` returns after the work that woke up has reached its next wait, so the test looks at the result at once.
#include "shop/shop.hpp"

#include <jumper/async/async.hpp>
#include <jumper/jumper.hpp>

#include <chrono>
#include <cstdio>
#include <exception>

// The component under test: every five minutes it saves one order for the warehouse.
class Restocker {
public:
    Restocker(shop::Store& store, jumper::Clock& clock, jumper::EventLoops& loops) : store_(store), clock_(clock), work_(loops) {}
    void start() { work_.start(run()); }
    void stop() { work_.stop(); }

    std::chrono::system_clock::time_point last_round; // read by the test, after `advance` has returned
    int failed_rounds = 0;

private:
    jumper::Task<> run() {
        for (;;) {
            co_await jumper::sleep_for(std::chrono::minutes{5});
            try {
                co_await jumper::blocking([this] { store_.save(shop::Order{0, "the warehouse", {{"sku-1", 10}}}); });
                last_round = clock_.now();
            } catch (const std::exception&) {
                ++failed_rounds; // without this, one failed save ends the task for good. A stop is no std::exception, and passes
            }
        }
    }
    shop::Store& store_;
    jumper::Clock& clock_;
    jumper::TaskScope work_;
};

void restocking(jumper::Registry& app) {
    app.add<shop::MemoryStore>().as<shop::Store>();
    app.add<Restocker>(jumper::deps<shop::Store, jumper::Clock, jumper::EventLoops>{}).on_start(&Restocker::start).on_stop(&Restocker::stop);
}

bool an_order_is_saved_every_five_minutes() {
    shop::MemoryStore fake; // before the application, so they live longer
    jumper::TestClock clock;
    const auto began = clock.now();

    jumper::Application app{jumper::Config::of({}), jumper::starters::async, restocking};
    app.replace<shop::Store>(fake);
    app.replace<jumper::Clock>(clock);
    app.start();

    clock.advance(std::chrono::minutes{4});
    if (!fake.saved.empty()) return false; // too early

    clock.advance(std::chrono::minutes{1}); // the fifth minute: the round runs before this returns
    if (fake.saved.size() != 1) return false;
    if (app.component<Restocker>().last_round != began + std::chrono::minutes{5}) return false;

    clock.advance(std::chrono::minutes{10}); // two rounds, each at its own time
    return fake.saved.size() == 3;
}

int main() {
    int failed = 0;
    if (!an_order_is_saved_every_five_minutes()) ++failed, std::puts("an order is not saved every five minutes");
    return failed;
}
