#include "async/src/engine.hpp"
#include "check.hpp"
#include "log/src/logs_state.hpp"

#include <jumper/app/app.hpp>
#include <jumper/async/async.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <latch>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <variant>
#include <vector>

#if defined(__linux__)
#include <unistd.h>
#endif

using namespace std::chrono_literals;
using jumper::Cancelled;
using jumper::Context;
using jumper::Task;
namespace inner = jumper::detail;

namespace {

struct machine { // The loops and the pools, without an application, and what they logged.
    explicit machine(inner::async_settings settings = {.loops = 2, .blocking = {}, .plain = {}, .blocked_after = 100ms}) : state(settings, logs_component), loops(state) {}
    std::mutex mutex;
    std::string text;
    inner::logs_state logs{[this](std::string_view lines) {
                               const std::lock_guard lock(mutex);
                               text += lines;
                           },
                           [](std::string_view) { return std::optional<jumper::Level>{}; }};
    jumper::Logs logs_component{logs};
    inner::loops_state state;
    jumper::EventLoops loops;
    std::string logged() {
        logs.writer.flush(5s);
        const std::lock_guard lock(mutex);
        return text;
    }
};
std::chrono::nanoseconds since(std::chrono::steady_clock::time_point began) { return std::chrono::steady_clock::now() - began; }
bool soon(const std::function<bool()>& holds) {
    for (int at = 0; at < 5000 && !holds(); ++at) std::this_thread::sleep_for(1ms);
    return holds();
}

Task<int> gives(int value, std::chrono::milliseconds after = 0ms) {
    if (after > 0ms) co_await jumper::sleep_for(after);
    co_return value;
}
Task<> fails(std::string words, std::chrono::milliseconds after = 0ms) {
    if (after > 0ms) co_await jumper::sleep_for(after);
    throw std::runtime_error(words);
}
Task<> waits_long(std::atomic<int>* ended) {
    try {
        co_await jumper::sleep_for(1h);
    } catch (const Cancelled&) {
        ++*ended;
        throw;
    }
}

Task<int> deep(int depth) {
    if (depth == 0) co_return 0;
    co_return 1 + co_await deep(depth - 1);
}
void a_wait_and_its_result() {
    machine m;
    CHECK_EQ(m.loops.wait(gives(7)), 7);
    CHECK_EQ(m.loops.wait(gives(8, 5ms)), 8);
    CHECK_EQ(std::string(CHECK_THROWS(std::runtime_error, m.loops.wait(fails("no")))->what()), "no");
    CHECK_EQ(m.loops.wait(deep(20000)), 20000); // No stack grows with the depth.
    Task<int> once = gives(1);
    m.loops.wait(std::move(once));
    CHECK(CHECK_THROWS(jumper::Error, m.loops.wait(std::move(once)))->code() == jumper::codes::task_used_up);
}

void a_stop_ends_every_wait() {
    machine m;
    std::atomic<int> ended = 0;
    jumper::Completion<> never;
    const auto began = std::chrono::steady_clock::now();
    {
        jumper::TaskScope scope(m.loops);
        for (int at = 0; at < 100; ++at) CHECK(scope.start(waits_long(&ended)));
        CHECK(scope.start([](jumper::Completion<> signal, std::atomic<int>* count) -> Task<> {
            try {
                co_await signal.wait();
            } catch (const Cancelled&) { ++*count; }
            co_await jumper::sleep_for(0ms); // A wait after the request throws at once.
            *count += 1000;
        }(never, &ended)));
        std::this_thread::sleep_for(20ms);
        scope.stop();
        CHECK_EQ(ended.load(), 101);
        CHECK(!scope.start(waits_long(&ended)));
    }
    CHECK(since(began) < 5s);
}

void a_scope_lets_work_finish() {
    machine m;
    std::atomic<int> done = 0;
    jumper::TaskScope scope(m.loops);
    scope.start([](std::atomic<int>* count) -> Task<> {
        co_await jumper::sleep_for(50ms);
        ++*count;
    }(&done));
    scope.stop(5s);
    CHECK_EQ(done.load(), 1);
    {
        jumper::TaskScope forgotten(m.loops);
        forgotten.start(jumper::with(Context{}.with_name("counting"), waits_long(&done)));
        CHECK(soon([&] { return m.state.loops[0]->step.load() + m.state.loops[1]->step.load() > 0; }));
        std::this_thread::sleep_for(20ms);
    }
    CHECK_EQ(done.load(), 2);
    CHECK(m.logged().find("JUMPER-ASYNC-0005") != std::string::npos && m.logged().find("counting") != std::string::npos);
}

Task<std::string> together() {
    auto [one, two, three] = co_await jumper::all(gives(1, 5ms), gives(2), jumper::sleep_for(0ms));
    co_return std::to_string(one) + std::to_string(two) + (three == std::monostate{} ? "-" : "?");
}
void tasks_together() {
    machine m;
    CHECK_EQ(m.loops.wait(together()), "12-");
    std::vector<Task<int>> many;
    for (int at = 0; at < 200; ++at) many.push_back(gives(at, std::chrono::milliseconds{at % 7}));
    const std::vector<int> values = m.loops.wait(jumper::all(std::move(many)));
    for (int at = 0; at < 200; ++at) CHECK_EQ(values[static_cast<std::size_t>(at)], at);

    // The first failure ends the others, and every other failure is logged.
    std::atomic<int> ended = 0;
    std::vector<Task<>> some;
    some.push_back(waits_long(&ended));
    some.push_back(fails("first", 5ms));
    CHECK_EQ(std::string(CHECK_THROWS(std::runtime_error, m.loops.wait(jumper::all(std::move(some))))->what()), "first");
    CHECK_EQ(ended.load(), 1);
}
void the_first_wins() {
    machine m;
    std::atomic<int> ended = 0;
    CHECK_EQ(m.loops.wait(jumper::first(waits_long(&ended), [](int) -> Task<> { co_await jumper::sleep_for(1ms); }(0))), 1u);
    CHECK_EQ(ended.load(), 1);
    CHECK_EQ(m.loops.wait(jumper::first(gives(1, 1h), gives(2, 1ms))), 2);
    jumper::Completion<> complete;
    complete.complete();
    std::atomic<bool> began = false;
    const auto taker = [](std::atomic<bool>* flag) -> Task<> {
        *flag = true;
        co_return;
    };
    CHECK_EQ(m.loops.wait(jumper::first(complete.wait(), taker(&began))), 0u);
    CHECK(!began); // It never started, so what it would take is not lost.
}

void a_time_limit() {
    machine m;
    std::atomic<int> ended = 0;
    CHECK(CHECK_THROWS(jumper::DeadlineExceeded, m.loops.wait(jumper::with_timeout(20ms, waits_long(&ended))))->code() == jumper::codes::deadline_exceeded);
    CHECK_EQ(ended.load(), 1);
    CHECK_EQ(m.loops.wait(jumper::with_timeout(1h, gives(3, 1ms))), 3);
    const auto left = [](int) -> Task<bool> {
        const auto time = Context::current().time_left();
        co_return time && *time <= 1h && *time > 59min;
    };
    CHECK(m.loops.wait(jumper::with_timeout(1h, jumper::with_timeout(5h, left(0))))); // A limit only comes nearer.
    // A task that looks at the time itself can see the end before the event loop does. The caller gets the same all the same.
    const auto looks = [](int) -> Task<> {
        const auto began = std::chrono::steady_clock::now();
        while (std::chrono::steady_clock::now() - began < 5ms) {}
        Context::current().check();
        co_return;
    };
    CHECK_THROWS(jumper::DeadlineExceeded, m.loops.wait(jumper::with_timeout(1ms, looks(0))));
    const auto inside = [](Task<> work, std::string* what) -> Task<> {
        try {
            co_await jumper::with_timeout(1h, std::move(work));
        } catch (const Cancelled&) {
            *what = "cancelled";
            throw;
        }
    };
    std::string what;
    CHECK_THROWS(jumper::DeadlineExceeded, m.loops.wait(jumper::with_timeout(1ms, inside(looks(0), &what))));
    CHECK_EQ(what, "cancelled"); // The nearer limit was the outer one.
    // A stop from outside is no DeadlineExceeded.
    std::atomic<int> cancelled = 0, exceeded = 0;
    jumper::TaskScope scope(m.loops);
    scope.start([](std::atomic<int>* stops, std::atomic<int>* limits) -> Task<> {
        try {
            co_await jumper::with_timeout(1h, jumper::sleep_for(2h));
        } catch (const jumper::DeadlineExceeded&) { ++*limits; } catch (const Cancelled&) {
            ++*stops;
        }
    }(&cancelled, &exceeded));
    std::this_thread::sleep_for(10ms);
    scope.stop();
    CHECK(cancelled == 1 && exceeded == 0);
}

Task<std::thread::id> where_it_runs() {
    co_return co_await jumper::blocking([] { return std::this_thread::get_id(); });
}
void the_blocking_pool() {
    machine m({.loops = 1, .blocking = {.threads = 1, .queue = 1}, .plain = {}, .blocked_after = 50ms});
    CHECK(m.loops.wait(where_it_runs()) != std::this_thread::get_id());

    std::latch open(1);
    std::atomic<int> ran = 0, cancelled = 0, full = 0;
    const auto call = [](std::latch* gate, std::atomic<int>* count, std::atomic<int>* stops, std::atomic<int>* refused) -> Task<> {
        try {
            co_await jumper::blocking([gate, count] {
                gate->wait();
                ++*count;
            });
        } catch (const Cancelled&) { ++*stops; } catch (const jumper::Error& failure) {
            if (failure.code() == jumper::codes::pool_full) ++*refused;
        }
    };
    jumper::TaskScope scope(m.loops);
    scope.start(call(&open, &ran, &cancelled, &full)); // Runs.
    scope.start(call(&open, &ran, &cancelled, &full)); // Waits in the queue.
    scope.start(call(&open, &ran, &cancelled, &full)); // No place.
    CHECK(soon([&] { return full == 1; }));
    CHECK_EQ(m.loops.wait(gives(5, 1ms)), 5); // The loop is free all the time.
    std::jthread opens([&open] {
        std::this_thread::sleep_for(50ms);
        open.count_down();
    });
    scope.stop(); // The call that runs ends first. The one in the queue never starts.
    CHECK(ran == 1 && cancelled == 1);
}

void plain_waits_that_are_refused() {
    machine m;
    const auto on_loop = [](jumper::EventLoops* loops) -> Task<> {
        loops->wait(gives(1));
        co_return;
    };
    CHECK(CHECK_THROWS(jumper::Error, m.loops.wait(on_loop(&m.loops)))->code() == jumper::codes::blocks_a_loop);
    const auto on_pool = [](jumper::EventLoops* loops) -> Task<> { co_await jumper::blocking([loops] { loops->wait(gives(1)); }); };
    CHECK(CHECK_THROWS(jumper::Error, m.loops.wait(on_pool(&m.loops)))->code() == jumper::codes::pool_waits_for_itself);
    // A plain handler may wait for an awaiting function, and that one may use the blocking pool, and not the plain one.
    const auto handler = [](jumper::EventLoops* loops) -> Task<int> { co_return co_await jumper::plain_handler([loops] { return loops->wait(gives(4, 1ms)); }); };
    CHECK_EQ(m.loops.wait(handler(&m.loops)), 4);
    const auto nested = [](jumper::EventLoops* loops, Task<int> work) -> Task<int> {
        co_return co_await jumper::plain_handler([loops, &work] { return loops->wait(std::move(work)); });
    };
    CHECK(CHECK_THROWS(jumper::Error, m.loops.wait(nested(&m.loops, handler(&m.loops))))->code() == jumper::codes::pool_waits_for_itself);
}

void a_blocked_loop_is_logged_once() {
    machine m({.loops = 1, .blocking = {}, .plain = {}, .blocked_after = 40ms});
    const auto rude = [](int) -> Task<> {
        std::this_thread::sleep_for(300ms);
        co_return;
    };
    m.loops.wait(jumper::with(Context{}.with_name("GET /rude"), rude(0)));
    const std::string text = m.logged();
    CHECK_EQ(std::count(text.begin(), text.end(), '\n'), 1);
    CHECK(text.find("JUMPER-ASYNC-0003") != std::string::npos && text.find("GET /rude") != std::string::npos);
}

void failures_are_logged() {
    machine m;
    jumper::TaskScope scope(m.loops);
    scope.start(fails("lost"));
    std::vector<Task<>> two;
    two.push_back(fails("one"));
    two.push_back([](int) -> Task<> {
        try {
            co_await jumper::sleep_for(1h);
        } catch (const Cancelled&) { static_cast<void>(0); }
        throw std::runtime_error("two");
    }(0));
    CHECK_THROWS(std::runtime_error, m.loops.wait(jumper::all(std::move(two))));
    scope.stop(5s);
    CHECK(m.logged().find("lost") != std::string::npos && m.logged().find("two") != std::string::npos);
}

Task<int> sees_itself(int number) {
    const std::string me = std::to_string(number);
    int wrong = 0;
    for (int at = 0; at < 20; ++at) {
        if (at % 3 == 0) co_await jumper::sleep_for(std::chrono::microseconds{number % 50});
        else if (at % 3 == 1) co_await jumper::blocking([&] { wrong += Context::current().identity().subject() != me; });
        else co_await jumper::with(Context{}.with_identity(jumper::Identity{"other"}), [](int) -> Task<> { co_await jumper::sleep_for(0ms); }(0));
        wrong += Context::current().identity().subject() != me;
    }
    co_return wrong;
}
void the_context_stays() {
    machine m({.loops = 4, .blocking = {}, .plain = {}, .blocked_after = 10s});
    std::vector<Task<int>> all;
    for (int at = 0; at < 500; ++at) all.push_back(jumper::with(Context{}.with_identity(jumper::Identity{std::to_string(at)}), sees_itself(at)));
    for (const int wrong : m.loops.wait(jumper::all(std::move(all)))) CHECK_EQ(wrong, 0);
    CHECK_EQ(Context::current().identity().subject(), "");
}

void completions() {
    machine m;
    jumper::Completion<std::string> reply;
    std::jthread other([reply] {
        std::this_thread::sleep_for(10ms);
        CHECK(reply.complete("yes"));
        CHECK(!reply.complete("no"));
    });
    std::vector<Task<std::string>> all;
    for (int at = 0; at < 50; ++at) all.push_back(reply.wait());
    for (const std::string& one : m.loops.wait(jumper::all(std::move(all)))) CHECK_EQ(one, "yes");
    CHECK_EQ(m.loops.wait(reply.wait()), "yes");
}

// Every wait against a stop that comes at any moment. The sanitizers look at it.
void waits_against_a_stop() {
    machine m({.loops = 4, .blocking = {.threads = 4, .queue = 10}, .plain = {}, .blocked_after = 10s});
    for (int round = 0; round < 60; ++round) {
        jumper::TaskScope scope(m.loops);
        jumper::Completion<int> value;
        for (int at = 0; at < 40; ++at) {
            scope.start([](int kind, jumper::Completion<int> signal) -> Task<> {
                for (;;) {
                    try {
                        if (kind % 4 == 0) co_await jumper::sleep_for(std::chrono::microseconds{kind * 3});
                        if (kind % 4 == 1) co_await jumper::blocking([] { std::this_thread::yield(); });
                        if (kind % 4 == 2) co_await jumper::with_timeout(std::chrono::microseconds{kind * 5}, jumper::sleep_for(50us));
                        if (kind % 4 == 3) co_await jumper::first(jumper::sleep_for(30us), [](jumper::Completion<int> of) -> Task<> { co_await of.wait(); }(signal));
                    } catch (const jumper::Error&) { static_cast<void>(0); } // A full pool, or a time that was over.
                    co_await jumper::sleep_for(0ms);
                }
            }(at, value));
        }
        std::this_thread::sleep_for(std::chrono::microseconds{round * 40});
        if (round % 2 == 0) value.complete(1);
        scope.stop();
    }
}

struct Restocker {
    explicit Restocker(jumper::EventLoops& loops) : work_(loops) {}
    void start() { work_.start(run(this)); }
    void stop() { work_.stop(); }
    static Task<> run(Restocker* self) {
        for (;;) {
            ++self->rounds;
            co_await jumper::sleep_for(1ms);
        }
    }
    std::atomic<int> rounds = 0;
    jumper::TaskScope work_;
};
void in_an_application() {
    jumper::Application app(jumper::Config::of({{"logging.level.root", "off"}, {"jumper.async.loops", "1"}}), jumper::starters::async, [](jumper::Registry& one) {
        one.add<Restocker>(jumper::deps<jumper::EventLoops>{}).on_start(&Restocker::start).on_stop(&Restocker::stop);
    });
    app.start();
    CHECK(soon([&] { return app.component<Restocker>().rounds > 3; }));
    app.stop();
    CHECK(inner::processors_for_this_program() >= 1);
}

// 0 is the default of the setting (D-85).
void how_many_plain_threads() {
    const auto within = [](int machine, const char* says) {
        std::istringstream file(says);
        return inner::processors_within(machine, file);
    };
    CHECK_EQ(within(8, "max 100000"), 8);
    CHECK_EQ(within(8, ""), 8);
    CHECK_EQ(within(8, "100000 100000"), 1);
    CHECK_EQ(within(8, "150000 100000"), 2);
    CHECK_EQ(within(8, "10000 100000"), 1);
    CHECK_EQ(within(8, "9000000000000 1"), 8);
    CHECK_EQ(within(8, "0 100000"), 8);
    for (const auto& [processors, threads] : {std::pair{0, 20}, {1, 20}, {2, 40}, {4, 80}, {9, 180}, {10, 200}, {11, 200}, {1024, 200}}) CHECK_EQ(inner::plain_threads_for(processors), threads);

#if defined(__linux__)
    const std::string file = (std::filesystem::temp_directory_path() / ("jumper-cpu-max-" + std::to_string(getpid()))).string();
    std::ofstream(file) << "50000 100000\n";
    CHECK_EQ(inner::processors_for_this_program(file.c_str()), 1); // With one processor this proves nothing.
    std::filesystem::remove(file);
#endif

    const auto limits = [](inner::plain_settings plain) {
        const machine m({.loops = 1, .blocking = {}, .plain = plain, .blocked_after = 10s});
        const jumper::Error full = m.state.plain.full({});
        return full.faults().front().detail("threads")->value + " " + full.faults().front().detail("queue")->value;
    };
    CHECK_EQ(limits({}), std::to_string(inner::plain_threads_for(inner::processors_for_this_program())) + " 1000");
    CHECK_EQ(limits({.threads = 300, .queue = 7}), "300 7"); // A number that is set is taken as it is.

    const auto starts = [](std::string_view threads) { return jumper::Application(jumper::Config::of({{"jumper.async.plain.threads", threads}}), jumper::starters::async).check().empty(); };
    CHECK(starts("0") && starts("10000"));
    CHECK(!starts("-1") && !starts("10001"));
}

} // namespace

int main(int argc, char** argv) {
    return check::run(argc, argv,
                      {{"a_wait_and_its_result", a_wait_and_its_result}, {"a_stop_ends_every_wait", a_stop_ends_every_wait}, {"a_scope_lets_work_finish", a_scope_lets_work_finish},
                       {"tasks_together", tasks_together}, {"the_first_wins", the_first_wins}, {"a_time_limit", a_time_limit}, {"the_blocking_pool", the_blocking_pool},
                       {"plain_waits_that_are_refused", plain_waits_that_are_refused}, {"a_blocked_loop_is_logged_once", a_blocked_loop_is_logged_once},
                       {"failures_are_logged", failures_are_logged}, {"the_context_stays", the_context_stays}, {"completions", completions},
                       {"waits_against_a_stop", waits_against_a_stop}, {"in_an_application", in_an_application}, {"how_many_plain_threads", how_many_plain_threads}});
}
