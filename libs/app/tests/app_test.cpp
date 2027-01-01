#include "check.hpp"

#include <jumper/app/app.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace jumper;
using namespace std::chrono_literals;

namespace {

// What happened, in its order. A test reads it afterwards.
std::mutex story_mutex;
std::string story;
void tell(const std::string& what) {
    const std::lock_guard lock(story_mutex);
    story += (story.empty() ? "" : " ") + what;
}
std::string told() {
    const std::lock_guard lock(story_mutex);
    return std::exchange(story, {});
}
Config silent(std::initializer_list<std::pair<std::string_view, std::string_view>> more = {}) { return Config::of({{"logging.level.root", "off"}}).with(more); }

template <int N> struct Part {
    static std::string name() { return std::string(1, static_cast<char>('a' + N)); }
    Part() { tell("+" + name()); }
    ~Part() { tell("-" + name()); }
    void start() { tell(name() + "1"); }
    void stop() { tell(name() + "0"); }
};
struct First : Part<0> {};
struct Second : Part<1> {
    explicit Second(First&) {}
};
struct Third : Part<2> {
    explicit Third(Second&) {}
};

void in_order(Registry& app) {
    app.add<Third>(deps<Second>{}).on_start(&Third::start).on_stop(&Third::stop);
    app.add<First>().on_start(&First::start).on_stop(&First::stop);
    app.add<Second>(deps<First>{}).on_start(&Second::start).on_stop(&Second::stop);
}
void the_order_of_a_life() {
    Application app(silent(), in_order);
    CHECK(!app.running());
    app.start();
    CHECK(app.running());
    CHECK_EQ(told(), "+a +b +c a1 b1 c1");
    app.stop();
    CHECK_EQ(told(), "c0 b0 a0 -c -b -a");
    app.start(); // Again, after a stop that returned.
    CHECK(CHECK_THROWS(Error, app.start())->code() == codes::already_running);
    told();
}

struct Failing {
    explicit Failing(Second&) {}
    void start() { throw std::runtime_error("no luck"); }
    void stop() { tell("never"); }
};
void a_failed_start_leaves_nothing_behind() {
    told();
    Application app(silent(), in_order, [](Registry& more) { more.add<Failing>(deps<Second>{}).on_start(&Failing::start).on_stop(&Failing::stop); });
    const auto failed = CHECK_THROWS(StartupFailed, app.start());
    CHECK(failed->faults().size() == 1 && failed->faults()[0].code == codes::start_function_failed);
    CHECK_EQ(failed->faults()[0].detail("said")->value, "no luck");
    CHECK_EQ(told(), "+a +b +c a1 b1 b0 a0 -c -b -a");
    CHECK(!app.running());
}

struct Throws {
    explicit Throws(Second&) { throw std::runtime_error("not today"); }
};
void a_constructor_that_throws() {
    told();
    Application app(silent(), in_order, [](Registry& more) { more.add<Throws>(deps<Second>{}); });
    const auto failed = CHECK_THROWS(StartupFailed, app.start());
    CHECK(failed->faults()[0].code == codes::constructor_failed);
    CHECK_EQ(told(), "+a +b +c -c -b -a"); // `Third` and `Throws` both need `Second`, and the class name decides.
}

struct Shop {
    int lines = 3;
};
constexpr auto describe(type<Shop>) { return fields(field<&Shop::lines>(at_least(1))); }
struct Reader {
    explicit Reader(const Shop& shop, Clock& clock, Logger&, Config&) : lines(shop.lines), now(clock.now()) {}
    int lines;
    std::chrono::system_clock::time_point now;
};
void settings_module(Registry& app) {
    app.settings<Shop>("shop");
    app.add<Reader>(deps<Shop, Clock, Logger, Config>{});
}
void settings_and_faults() {
    Application good(silent({{"shop.lines", "9"}}), settings_module);
    good.start();
    CHECK_EQ(good.component<Reader>().lines, 9);
    CHECK_EQ(good.component<Shop>().lines, 9);
    CHECK(CHECK_THROWS(Error, good.component<First>())->code() == codes::no_such_component);

    Application bad(silent({{"shop.lines", "0"}, {"shop.line", "1"}, {"logging.level.shop", "loud"}}), settings_module, [](Registry& app) { app.add<Second>(deps<First>{}); });
    const std::vector<Fault> faults = bad.check();
    std::string codes_seen;
    for (const Fault& fault : faults) codes_seen += std::string(fault.code.text()) + " ";
    CHECK_EQ(codes_seen, "JUMPER-CTR-0001 JUMPER-CFG-0003 JUMPER-CFG-0001 JUMPER-CFG-0002 ");
    CHECK_EQ(CHECK_THROWS(StartupFailed, bad.start())->faults().size(), 4u);
}

struct Ping {
    int number;
};
struct Listener {
    void on(const Ping& ping) { tell("ping" + std::to_string(ping.number)); }
    void ready(const ReadinessChanged& change) { tell(change.state == Readiness::accepting_traffic ? "ready" : "unready"); }
    void stop() { tell("stop"); }
};
void events_and_readiness() {
    told();
    Application app(silent(), [](Registry& one) { one.add<Listener>().listens<Ping>(&Listener::on).listens<ReadinessChanged>(&Listener::ready).on_stop(&Listener::stop); });
    app.start();
    Events& events = app.component<Events>();
    events.publish(Ping{7});
    CHECK(app.component<Availability>().readiness() == Readiness::accepting_traffic);
    app.component<Availability>().broken("a test");
    CHECK(app.component<Availability>().liveness() == Liveness::broken);
    app.stop();
    events.publish(Ping{8}); // Nobody hears it.
    CHECK_EQ(told(), "ready ping7 unready stop");
}

struct Needed : Part<3> {};
struct Stuck {
    static inline std::atomic<bool> release{false}, ended{false};
    explicit Stuck(Needed&) {}
    ~Stuck() { tell("never destroyed"); }
    void stop() {
        while (!release) std::this_thread::sleep_for(1ms);
        ended = true;
    }
};
struct Beside : Part<4> {};
void what_is_stuck_is_kept() {
    told();
    {
        Application app(silent(), [](Registry& one) {
            one.add<Needed>().on_stop(&Needed::stop);
            one.add<Stuck>(deps<Needed>{}).on_stop(&Stuck::stop, 50ms);
            one.add<Beside>().on_stop(&Beside::stop);
        });
        app.start();
        const auto outcome = CHECK_THROWS(Error, app.stop());
        CHECK(outcome->code() == codes::stop_incomplete && outcome->faults().size() == 1);
        CHECK(outcome->faults()[0].detail("stuck")->value.ends_with("Stuck"));
        CHECK(outcome->faults()[0].detail("kept")->value.ends_with("Needed"));
        CHECK(CHECK_THROWS(Error, app.stop())->code() == codes::stop_incomplete);
        CHECK(CHECK_THROWS(Error, app.start())->code() == codes::stop_incomplete);
    }
    CHECK_EQ(told(), "+e +d e0 -e"); // `Needed` got no stop call and lives on, and so does `Stuck`.
    Stuck::release = true;
    while (!Stuck::ended) std::this_thread::sleep_for(1ms);
    std::this_thread::sleep_for(20ms); // The thread leaves the stop function.
}

struct Timed {
    void stop(std::chrono::milliseconds limit) { tell(limit <= 200ms && limit > 100ms ? "own" : "other"); }
};
struct Whole {
    void stop(std::chrono::milliseconds limit) { tell(limit <= 400ms && limit > 200ms ? "rest" : "other"); }
};
void a_stop_function_learns_its_time() {
    told();
    Application app(silent({{"jumper.stop.timeout", "400ms"}}), [](Registry& one) {
        one.add<Timed>().on_stop(&Timed::stop, 200ms);
        one.add<Whole>().on_stop(&Whole::stop);
    });
    app.start();
    app.stop();
    CHECK_EQ(told(), "rest own");
}

void many_threads_stop_it() {
    told();
    Application app(silent(), in_order);
    app.start();
    {
        std::vector<std::jthread> threads;
        for (int at = 0; at < 8; ++at) threads.emplace_back([&app] { app.stop(); });
    }
    CHECK_EQ(told(), "+a +b +c a1 b1 c1 c0 b0 a0 -c -b -a");
}

// A system gives the id of a thread that has ended to the next one. So a caller can have the id of a stop function, and it
// still waits for the whole stop.
struct Short {
    static inline std::atomic<int> ended = 0;
    void stop() { ++ended; }
};
void a_caller_with_the_id_of_a_stop_function() {
    constexpr int functions = 400;
    Short::ended = 0;
    Application app(silent(), [](Registry& one) {
        auto&& row = one.add<Short>();
        for (int at = 0; at < functions; ++at) row.on_stop(&Short::stop);
    });
    app.start();
    std::atomic<int> early = 0;
    std::vector<std::jthread> callers;
    std::jthread first([&app] { app.stop(); });
    while (Short::ended < 1) std::this_thread::yield();
    while (Short::ended < functions && callers.size() < 2000)
        callers.emplace_back([&] {
            app.stop();
            if (Short::ended < functions) ++early;
        });
    std::printf("     %zu callers\n", callers.size());
    callers.clear();
    CHECK_EQ(early.load(), 0);
}

} // namespace

int main(int argc, char** argv) {
    return check::run(argc, argv, {{"the_order_of_a_life", the_order_of_a_life}, {"a_failed_start_leaves_nothing_behind", a_failed_start_leaves_nothing_behind},
                                   {"a_constructor_that_throws", a_constructor_that_throws}, {"settings_and_faults", settings_and_faults},
                                   {"events_and_readiness", events_and_readiness}, {"what_is_stuck_is_kept", what_is_stuck_is_kept},
                                   {"a_stop_function_learns_its_time", a_stop_function_learns_its_time}, {"many_threads_stop_it", many_threads_stop_it},
                                   {"a_caller_with_the_id_of_a_stop_function", a_caller_with_the_id_of_a_stop_function}});
}
