// Trial 6. The tests: user code as C++20, against the public headers. Usage: works <test>
#include "trial/app.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <variant>
#include <vector>

using namespace std::chrono_literals;

namespace {

int failed = 0;
#define CHECK(what)                                                                                                                                            \
    do {                                                                                                                                                       \
        if (!(what)) {                                                                                                                                         \
            std::printf("works.cpp:%d: %s\n", __LINE__, #what);                                                                                                \
            std::fflush(stdout);                                                                                                                               \
            ++failed;                                                                                                                                          \
        }                                                                                                                                                      \
    } while (false)

// What happened, in its order. The test owns it, so it outlives the application.
class Story {
public:
    void tell(const std::string& line) {
        const std::lock_guard lock(mutex_);
        lines_.push_back(line);
    }
    std::size_t count(const std::string& line) {
        const std::lock_guard lock(mutex_);
        std::size_t found = 0;
        for (const std::string& one : lines_) found += one == line ? 1 : 0;
        return found;
    }
    bool has(const std::string& line) { return count(line) != 0; }
    // True when both happened, and `first` happened before `second`.
    bool in_order(const std::string& first, const std::string& second) {
        const std::lock_guard lock(mutex_);
        std::size_t at_first = lines_.size(), at_second = lines_.size();
        for (std::size_t at = 0; at < lines_.size(); ++at) {
            if (lines_[at] == first && at_first == lines_.size()) at_first = at;
            if (lines_[at] == second && at_second == lines_.size()) at_second = at;
        }
        return at_first < at_second && at_second < lines_.size();
    }
    void print() {
        const std::lock_guard lock(mutex_);
        for (const std::string& one : lines_) std::printf("    %s\n", one.c_str());
    }

private:
    std::mutex mutex_;
    std::vector<std::string> lines_;
};

// Tells the story a line when it is destroyed. As a local of an awaiting function: when the task has ended.
struct Tell {
    Story* story;
    std::string line;
    ~Tell() {
        if (story != nullptr) story->tell(line);
    }
};

// A component that others use. `touch` writes into it, so a use after its end is a fault that the sanitizer sees.
class Store {
public:
    explicit Store(Story& story) : story_(story) {}
    ~Store() { story_.tell("store destroyed"); }
    void save() { ++saved; }
    std::atomic<int> saved{0};

private:
    Story& story_;
};
// As a local of an awaiting function: uses the store when the task ends.
struct Uses {
    Store* store;
    ~Uses() { store->save(); }
};

class Gate {
public:
    void wait() {
        std::unique_lock lock(mutex_);
        opened_.wait(lock, [this] { return open_; });
    }
    void open() {
        {
            const std::lock_guard lock(mutex_);
            open_ = true;
        }
        opened_.notify_all();
    }

private:
    std::mutex mutex_;
    std::condition_variable opened_;
    bool open_ = false;
};

template <class F> bool soon(F&& is_so, std::chrono::milliseconds within = 10s) {
    const auto ends = std::chrono::steady_clock::now() + within;
    while (!is_so()) {
        if (std::chrono::steady_clock::now() > ends) return false;
        std::this_thread::sleep_for(1ms);
    }
    return true;
}
std::chrono::milliseconds since(std::chrono::steady_clock::time_point began) {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began);
}
bool kept_as(const std::vector<trial::Kept>& kept, const std::string& component, const std::string& why) {
    for (const trial::Kept& one : kept)
        if (one.component.find(component) != std::string::npos && one.why.find(why) != std::string::npos) return true;
    return false;
}

// ---- 1. A stop while work awaits (D-47, CTX-04, APP-03): the task has ended before its component is destroyed.
namespace stop_while_awaiting {

class Restocker {
public:
    Restocker(Store& store, jumper::EventLoops& loops, Story& story) : store_(store), story_(story), work_(loops) {}
    ~Restocker() { story_.tell("restocker destroyed"); }
    void start() { work_.start(run()); }
    void stop() {
        work_.stop();
        story_.tell("stop returned");
    }

private:
    jumper::Task<> run() {
        const Tell ended{&story_, "task ended"};
        const Uses uses{&store_};
        for (;;) {
            try {
                story_.tell("waits");
                co_await jumper::sleep_for(5min);
                co_await jumper::blocking([this] { store_.save(); });
            } catch (const std::exception&) {
                story_.tell("swallowed"); // jumper::Cancelled is no std::exception, so a stop never comes here.
            }
        }
    }
    Store& store_;
    Story& story_;
    jumper::TaskScope work_;
};
void restocking(jumper::Registry& app) {
    app.add<Store>(jumper::deps<Story>{});
    app.add<Restocker>(jumper::deps<Store, jumper::EventLoops, Story>{}).on_start(&Restocker::start).on_stop(&Restocker::stop);
}

void test() {
    Story story;
    trial::App app{{jumper::starters::async, restocking}};
    app.replace<Story>(story);
    app.start();
    CHECK(soon([&] { return story.has("waits"); }));
    std::this_thread::sleep_for(20ms); // The task is inside sleep_for now.
    const auto began = std::chrono::steady_clock::now();
    const std::vector<trial::Kept> kept = app.stop();
    CHECK(kept.empty());
    CHECK(since(began) < 2s); // The wait of five minutes ended at once.
    CHECK(story.in_order("task ended", "stop returned"));
    CHECK(story.in_order("stop returned", "restocker destroyed"));
    CHECK(story.in_order("restocker destroyed", "store destroyed"));
    CHECK(!story.has("swallowed"));
    CHECK(story.count("waits") == 1);
}

} // namespace stop_while_awaiting

// ---- 2. Work that ignores its cancellation (APP-03): kept alive, with what it needs, and reported by name.
namespace ignores_cancellation {

class Stubborn {
public:
    Stubborn(Store& store, jumper::EventLoops& loops, Story& story) : store_(store), story_(story), work_(loops) {}
    ~Stubborn() { story_.tell("stubborn destroyed"); }
    void start() { work_.start(run()); }
    void stop() { work_.stop(); }
    std::atomic<bool> let_go{false};
    std::atomic<long> rounds{0};

private:
    jumper::Task<> run() {
        const Tell ended{&story_, "task ended"};
        while (!let_go) {
            try {
                co_await jumper::sleep_for(1ms);
            } catch (...) {
                std::this_thread::sleep_for(200us); // Swallows the cancellation, and goes on.
            }
            store_.save(); // Uses a component that it needs, also after the stop.
            ++rounds;
        }
    }
    Store& store_;
    Story& story_;
    jumper::TaskScope work_;
};
void stubborn(jumper::Registry& app) {
    app.add<Store>(jumper::deps<Story>{});
    app.add<Stubborn>(jumper::deps<Store, jumper::EventLoops, Story>{}).on_start(&Stubborn::start).on_stop(&Stubborn::stop);
}

void test() {
    Story story;
    trial::Options options;
    options.stop_timeout = 300ms;
    trial::App app{{jumper::starters::async, stubborn}, options};
    app.replace<Story>(story);
    app.start();
    Stubborn& component = app.component<Stubborn>();
    CHECK(soon([&] { return component.rounds > 3; }));
    const auto began = std::chrono::steady_clock::now();
    const std::vector<trial::Kept> kept = app.stop();
    CHECK(since(began) >= 250ms); // The whole time of the stop.
    CHECK(since(began) < 3s);
    CHECK(kept_as(kept, "Stubborn", "stuck"));
    CHECK(kept_as(kept, "Store", "needed by"));
    CHECK(kept_as(kept, "EventLoops", "needed by"));
    CHECK(kept_as(kept, "Engine", "needed by")); // The event loops go on, because the task still runs on one.
    CHECK(trial::noted("JUMPER-APP-0003 stuck="));
    CHECK(!story.has("stubborn destroyed"));
    CHECK(!story.has("store destroyed"));
    CHECK(!story.has("task ended"));
    const long then = component.rounds;
    CHECK(soon([&] { return component.rounds > then + 3; })); // The task still runs, and what it uses is still there.
    component.let_go = true;
    app.release_kept();
    CHECK(story.in_order("task ended", "stubborn destroyed"));
    CHECK(story.in_order("stubborn destroyed", "store destroyed"));
}

} // namespace ignores_cancellation

// ---- 3. A time limit that ends in the middle (CTX-05), on a test clock.
namespace deadline {

jumper::Task<bool> has_a_limit() { co_return jumper::Context::current().time_left().has_value(); }

class Quotes {
public:
    Quotes(jumper::EventLoops& loops, Story& story) : loops_(loops), story_(story), work_(loops) {}
    void stop() { work_.stop(); }

    jumper::Task<int> ask(std::chrono::milliseconds takes, std::string who) {
        const Tell ended{&story_, who + " ended"};
        story_.tell(who + " started");
        co_await jumper::sleep_for(takes);
        story_.tell(who + " answered");
        co_return 7;
    }
    jumper::Task<std::string> quote(std::chrono::milliseconds limit) {
        try {
            auto [stock, prices] = co_await jumper::with_timeout(limit, jumper::all(ask(1s, "stock"), ask(5s, "prices")));
            co_return "quote " + std::to_string(stock + prices);
        } catch (const jumper::DeadlineExceeded& late) {
            story_.tell("late");
            co_return std::string(late.code().text()) + " after " + late.faults().front().detail("limit")->value;
        }
    }
    std::string quote_now(std::chrono::milliseconds limit) { return loops_.wait(quote(limit)); }

    // What an outgoing call may still take, after a wait.
    jumper::Task<long long> left_after(std::chrono::nanoseconds wait) {
        co_await jumper::sleep_for(wait);
        const std::optional<std::chrono::milliseconds> left = jumper::Context::current().time_left();
        co_return left ? left->count() : -1;
    }
    jumper::Task<long long> left(int which) {
        switch (which) {
        case 0: co_return co_await left_after(0ms);                                                                     // no limit
        case 1: co_return co_await jumper::with_timeout(2s, left_after(500ms));                                         // 1500
        case 2: co_return co_await jumper::with_timeout(10s, jumper::with_timeout(2s, left_after(0ms)));                // the nearer one
        case 3: co_return co_await jumper::with_timeout(2s, jumper::with_timeout(10s, left_after(0ms)));                // a limit only comes nearer
        case 4: co_return co_await jumper::with_timeout(1500us, left_after(0ms));                                       // rounds up: 2
        case 5: co_return co_await jumper::with_timeout(2s, left_after(1999999900ns));                                  // never zero: 1
        default: co_return co_await jumper::with_timeout(2s, ask(1s, "in time"));                                       // in time: the value
        }
    }
    long long left_now(int which) { return loops_.wait(left(which)); }

    // A stop inside a time limit is no DeadlineExceeded.
    void start_long() { work_.start(long_one()); }
    jumper::Task<> long_one() {
        try {
            story_.tell("long started");
            co_await jumper::with_timeout(1h, jumper::sleep_for(2h));
        } catch (const jumper::DeadlineExceeded&) { story_.tell("long was late"); } catch (const jumper::Cancelled&) {
            story_.tell("long was cancelled");
            throw;
        }
    }

private:
    jumper::EventLoops& loops_;
    Story& story_;
    jumper::TaskScope work_;
};
void quoting(jumper::Registry& app) { app.add<Quotes>(jumper::deps<jumper::EventLoops, Story>{}).on_stop(&Quotes::stop); }

// Runs a plain call on a thread of its own, and moves the clock until it has returned.
template <class F> auto with_moving_clock(jumper::TestClock& clock, F call) {
    decltype(call()) result{};
    std::atomic<bool> done{false};
    std::thread asks([&] {
        result = call();
        done = true;
    });
    while (!done) clock.advance(100ms);
    asks.join();
    return result;
}

void test() {
    Story story;
    jumper::TestClock clock;
    trial::App app{{jumper::starters::async, quoting}};
    app.replace<Story>(story);
    app.replace<jumper::Clock>(clock);
    app.start();
    Quotes& quotes = app.component<Quotes>();
    const auto began = std::chrono::steady_clock::now();

    std::string answer;
    std::thread asks([&] { answer = quotes.quote_now(2s); });
    CHECK(soon([&] { return story.has("stock started") && story.has("prices started"); }));
    clock.advance(1s);
    CHECK(story.has("stock answered")); // `advance` returned after the work that woke up had run.
    CHECK(!story.has("late"));
    clock.advance(999ms);
    CHECK(!story.has("late"));
    clock.advance(1ms); // The limit of two seconds ends here, in the middle of the second call.
    CHECK(story.has("late"));
    asks.join();
    CHECK(answer == "JUMPER-BASE-0004 after 2s");
    CHECK(!story.has("prices answered"));
    CHECK(story.in_order("prices ended", "late")); // The call that was cut off had ended before the caller heard of it.
    CHECK(story.in_order("stock ended", "late"));

    CHECK(with_moving_clock(clock, [&] { return quotes.left_now(0); }) == -1);
    CHECK(with_moving_clock(clock, [&] { return quotes.left_now(1); }) == 1500);
    CHECK(with_moving_clock(clock, [&] { return quotes.left_now(2); }) == 2000);
    CHECK(with_moving_clock(clock, [&] { return quotes.left_now(3); }) == 2000);
    CHECK(with_moving_clock(clock, [&] { return quotes.left_now(4); }) == 2);
    CHECK(with_moving_clock(clock, [&] { return quotes.left_now(5); }) == 1);
    CHECK(with_moving_clock(clock, [&] { return quotes.left_now(6); }) == 7);

    // A limit beyond the end of the clock is no limit: the work inside reads none.
    jumper::EventLoops& loops = app.component<jumper::EventLoops>();
    CHECK(!loops.wait(jumper::with_timeout(std::chrono::nanoseconds::max(), has_a_limit())));
    CHECK(loops.wait(jumper::with_timeout(1h, has_a_limit())));

    quotes.start_long();
    CHECK(soon([&] { return story.has("long started"); }));
    CHECK(app.stop().empty());
    CHECK(story.has("long was cancelled"));
    CHECK(!story.has("long was late"));
    CHECK(since(began) < 5s); // Hours passed on the clock of the test.
}

} // namespace deadline

// ---- 4. A child task outlives nothing (CTX-04).
namespace children {

jumper::Task<> fails_after(std::chrono::milliseconds time, Story* story, std::string who) {
    const Tell ended{story, who + " ended"};
    co_await jumper::sleep_for(time);
    throw std::runtime_error(who + " failed");
}
jumper::Task<int> gives_after(std::chrono::milliseconds time, int value, Story* story, std::string who) {
    const Tell ended{story, who + " ended"};
    co_await jumper::sleep_for(time);
    co_return value;
}
// Writes into a local of the function that awaits it, when it ends. After that function is gone, the sanitizer sees it.
struct WritesAtTheEnd {
    int* into;
    ~WritesAtTheEnd() { *into += 1; }
};
jumper::Task<int> uses_a_local(std::chrono::milliseconds time, int* local, Story* story, std::string who) {
    const WritesAtTheEnd writes{local};
    const Tell ended{story, who + " ended"};
    co_await jumper::sleep_for(time);
    co_return *local;
}
jumper::Task<> waits_and_tells(std::chrono::milliseconds time, Story* story, std::string who) {
    const Tell ended{story, who + " ended"};
    co_await jumper::sleep_for(time);
    story->tell(who + " done");
}

jumper::Task<std::string> the_failure_wins(Story* story) {
    int local = 0;
    std::vector<jumper::Task<>> tasks;
    tasks.push_back(waits_and_tells(1h, story, "slow"));
    tasks.push_back(fails_after(20ms, story, "broken"));
    try {
        co_await jumper::all(std::move(tasks));
    } catch (const std::runtime_error& failure) {
        story->tell("all threw");
        co_return failure.what() + std::to_string(local);
    }
    co_return "no failure";
}
jumper::Task<int> the_first_wins(Story* story) {
    int local = 0;
    const int got = co_await jumper::first(gives_after(20ms, 1, story, "fast"), uses_a_local(1h, &local, story, "loser"));
    story->tell("first returned");
    co_return got * 10 + local; // The loser has ended, and wrote 1.
}
jumper::Task<int> in_their_order() {
    std::vector<jumper::Task<int>> tasks;
    for (int at = 0; at < 50; ++at) tasks.push_back(gives_after(std::chrono::milliseconds{50 - at}, at, nullptr, {}));
    int wrong = 0, at = 0;
    for (const int value : co_await jumper::all(std::move(tasks))) wrong += value == at++ ? 0 : 1;
    co_return wrong;
}

// Several could win. The tasks start in the order of the list, so the first one that ends without waiting wins, and
// the tasks after it never start.
jumper::Task<int> gives_at_once(int value, Story* story, std::string who) {
    story->tell(who + " began");
    co_return value;
}
jumper::Task<int> the_first_listed_wins(Story* story) {
    const int two = co_await jumper::first(gives_at_once(1, story, "tie one"), gives_at_once(2, story, "tie two"), gives_after(1h, 3, story, "tie three"));
    const int three = co_await jumper::first(gives_after(1ms, 4, story, "waits"), gives_at_once(5, story, "does not wait"));
    co_return two * 10 + three; // 15: of two that do not wait the first one, and one that does not wait before one that does.
}
// A loser that has its result when it is asked to end: a call that nothing can interrupt. Its value is dropped.
struct OpensAtTheEnd {
    Gate* gate;
    ~OpensAtTheEnd() { gate->open(); }
};
jumper::Task<int> wins_when_the_call_runs(std::atomic<bool>* runs, Gate* gate) {
    const OpensAtTheEnd opens{gate}; // The call of the loser returns after this task has its result.
    while (!*runs) co_await jumper::sleep_for(1ms);
    co_return 1;
}
jumper::Task<int> gives_late(std::atomic<bool>* runs, Gate* gate) {
    co_return co_await jumper::blocking([runs, gate] {
        *runs = true;
        gate->wait();
        return 2;
    });
}
jumper::Task<int> the_late_value_is_dropped() {
    std::atomic<bool> runs{false};
    Gate gate;
    co_return co_await jumper::first(wins_when_the_call_runs(&runs, &gate), gives_late(&runs, &gate));
}

// A signal that is complete wins its tie, also under a time limit: its wait ends before the next task starts.
jumper::Task<> ready() { co_return; }
jumper::Task<std::size_t> the_signal_wins_a_tie() {
    const jumper::Completion<> done;
    done.complete();
    const std::size_t plain = co_await jumper::first(done.wait(), ready());
    const std::size_t limited = co_await jumper::first(jumper::with_timeout(1h, done.wait()), ready());
    const std::size_t inside = co_await jumper::with_timeout(1h, jumper::first(done.wait(), ready()));
    co_return plain + limited + inside; // 0: the signal won each time.
}

// A component that forgot its stop function. The scope is the last member, so its destructor ends the tasks first.
class Loose {
public:
    Loose(Store& store, jumper::EventLoops& loops, Story& story) : store_(store), story_(story), work_(loops) {}
    ~Loose() { story_.tell("loose destructor began"); }
    void start() {
        work_.start(fails_after(1ms, &story_, "broken"));
        work_.start(run());
    }

private:
    jumper::Task<> run() {
        const Tell ended{&story_, "loose task ended"};
        const Uses uses{&store_};
        for (;;) co_await jumper::sleep_for(1ms);
    }
    Store& store_;
    Story& story_;
    jumper::TaskScope work_;
};
void loose(jumper::Registry& app) {
    app.add<Store>(jumper::deps<Story>{});
    app.add<Loose>(jumper::deps<Store, jumper::EventLoops, Story>{}).on_start(&Loose::start);
}

void test() {
    Story story;
    trial::App app{{jumper::starters::async, loose}};
    app.replace<Story>(story);
    app.start();
    jumper::EventLoops& loops = app.component<jumper::EventLoops>();

    CHECK(loops.wait(the_failure_wins(&story)) == "broken failed0");
    CHECK(story.in_order("slow ended", "all threw")); // The other task was asked to end, and had ended.
    CHECK(!story.has("slow done"));

    CHECK(loops.wait(the_first_wins(&story)) == 11);
    CHECK(story.in_order("loser ended", "first returned"));

    CHECK(loops.wait(in_their_order()) == 0);

    CHECK(loops.wait(the_first_listed_wins(&story)) == 15);
    CHECK(story.has("tie one began"));
    CHECK(!story.has("tie two began")); // It never started: nothing that it would take is lost.
    CHECK(!story.has("tie three ended"));
    CHECK(story.has("does not wait began"));
    CHECK(loops.wait(the_late_value_is_dropped()) == 1);
    CHECK(loops.wait(the_signal_wins_a_tie()) == 0);
    for (const std::string& line : trial::notes()) // A dropped value is no failure, and nothing is logged for it.
        CHECK(line.find("JUMPER-ASYNC-0004") == std::string::npos || line.find("broken failed") != std::string::npos);

    // A scope task that fails is logged, and the other task of the scope goes on.
    CHECK(soon([] { return trial::noted("JUMPER-ASYNC-0004 task_failed said=broken failed"); }));
    CHECK(app.stop().empty());
    CHECK(trial::noted("JUMPER-ASYNC-0005 scope_not_stopped tasks=1"));
    CHECK(story.in_order("loose destructor began", "loose task ended"));
    CHECK(story.in_order("loose task ended", "store destroyed")); // The task used the store when it ended.
}

} // namespace children

// ---- 5. A blocking call (CTX-06).
namespace blocking {

struct Seen {
    std::thread::id loop, pool, after;
    std::string who_in_the_call, threw, on_a_loop, in_a_call, full, full_pool;
    int result = 0;
};

class Desk {
public:
    Desk(jumper::EventLoops& loops, Story& story) : loops_(loops), story_(story), work_(loops) {}
    void stop() { work_.stop(); }

    jumper::Task<Seen> looks() {
        Seen seen;
        seen.loop = std::this_thread::get_id();
        seen.result = co_await jumper::blocking([&seen] {
            seen.pool = std::this_thread::get_id();
            seen.who_in_the_call = jumper::Context::current().identity().subject();
            return 41 + 1;
        });
        seen.after = std::this_thread::get_id();
        try {
            co_await jumper::blocking([] { throw std::runtime_error("the driver failed"); });
        } catch (const std::runtime_error& failure) { seen.threw = failure.what(); }
        try {
            loops_.wait(jumper::sleep_for(1ms)); // A plain wait on an event loop.
        } catch (const jumper::Error& refused) { seen.on_a_loop = refused.code().text(); }
        seen.in_a_call = co_await jumper::blocking([this]() -> std::string {
            try {
                loops_.wait(jumper::sleep_for(1ms)); // The blocking pool would wait for an event loop.
            } catch (const jumper::Error& refused) { return std::string(refused.code().text()); }
            return "not refused";
        });
        co_return seen;
    }

    // Holds a thread of the blocking pool until the gate opens.
    void hold(Gate* gate, std::string who) { work_.start(holds(gate, std::move(who))); }
    jumper::Task<> holds(Gate* gate, std::string who) {
        const Tell ended{&story_, who + " ended"};
        co_await jumper::blocking([this, gate, who] {
            story_.tell(who + " runs");
            gate->wait();
        });
        story_.tell(who + " got its result"); // A call that began runs to its end, and its result arrives.
    }
    void tick() { work_.start(ticks_on()); }
    jumper::Task<> ticks_on() {
        for (;;) {
            co_await jumper::sleep_for(1ms);
            ++ticks;
        }
    }
    jumper::Task<std::string> one_more() {
        try {
            co_await jumper::blocking([] {});
        } catch (const jumper::Error& full) { co_return std::string(full.code().text()) + " " + full.faults().front().detail("pool")->value + " " + full.faults().front().detail("threads")->value; }
        co_return "there was room";
    }
    void hold_up_the_loop(Gate* until) { work_.start(jumper::with(jumper::Context{}.with_name("GET /slow"), holds_up(until))); }
    jumper::Task<> holds_up(Gate* until) {
        until->wait(); // Plain code that blocks, on an event loop.
        co_return;
    }
    void stop_the_work() { work_.stop(); }
    std::atomic<int> ticks{0};

private:
    jumper::EventLoops& loops_;
    Story& story_;
    jumper::TaskScope work_;
};
void desk(jumper::Registry& app) {
    app.add<Desk>(jumper::deps<jumper::EventLoops, Story>{}).on_stop(&Desk::stop);
}

void test() {
    Story story;
    trial::Options options;
    options.loops = 1; // One loop: what blocks it, stops everything.
    options.blocking_threads = 1;
    options.blocking_queue = 1;
    options.blocked_after = 50ms;
    trial::App app{{jumper::starters::async, desk}, options};
    app.replace<Story>(story);
    app.start();
    Desk& at_desk = app.component<Desk>();
    jumper::EventLoops& loops = app.component<jumper::EventLoops>();

    const Seen seen = jumper::with(jumper::Context{}.with_identity(jumper::Identity{"ann"}), [&] { return loops.wait(at_desk.looks()); });
    CHECK(seen.result == 42);
    CHECK(seen.pool != seen.loop);              // The call ran on another thread,
    CHECK(seen.pool != std::this_thread::get_id());
    CHECK(seen.after == seen.loop);             // and the task went on where it was.
    CHECK(seen.who_in_the_call == "ann");       // The call ran for the same request.
    CHECK(seen.threw == "the driver failed");
    CHECK(seen.on_a_loop == "JUMPER-ASYNC-0001");
    CHECK(seen.in_a_call == "JUMPER-ASYNC-0002");

    // A blocked loop is logged with the name of the work, once for the step that blocks it.
    Gate held_up;
    at_desk.hold_up_the_loop(&held_up);
    CHECK(soon([&] { return trial::noted("JUMPER-ASYNC-0003 loop_blocked work=GET /slow blocked_for="); }));
    std::this_thread::sleep_for(300ms); // The step still holds its loop, six times as long as the report needs.
    std::size_t reports = 0;
    for (const std::string& line : trial::notes()) reports += line.find("JUMPER-ASYNC-0003 loop_blocked work=GET /slow") != std::string::npos ? 1 : 0;
    CHECK(reports == 1);
    held_up.open();

    // The loop stays free while a call blocks.
    Gate gate;
    at_desk.tick();
    at_desk.hold(&gate, "first");
    CHECK(soon([&] { return story.has("first runs"); }));
    const int then = at_desk.ticks;
    CHECK(soon([&] { return at_desk.ticks > then + 5; }));

    // One thread and one place in the queue: the third call is refused, with the pool and its size.
    at_desk.hold(&gate, "second");
    CHECK(loops.wait(at_desk.one_more()) == "JUMPER-ASYNC-0006 blocking 1");
    CHECK(!story.has("second runs"));

    // A stop: the call in the queue never starts. The call that runs cannot be interrupted, so the stop waits for it.
    std::atomic<bool> stopped{false};
    std::thread stops([&] {
        at_desk.stop_the_work();
        stopped = true;
    });
    CHECK(soon([&] { return story.has("second ended"); }));
    std::this_thread::sleep_for(50ms);
    CHECK(!stopped);
    CHECK(!story.has("first ended"));
    gate.open();
    stops.join();
    CHECK(story.has("first got its result"));
    CHECK(!story.has("second runs"));
    CHECK(!story.has("second got its result"));

    CHECK(app.stop().empty());
}

} // namespace blocking

// ---- 6. A test clock (TST-04): the example `test-with-a-moved-clock.cpp`, running.
namespace test_clock {

class Shelf {
public:
    void save(std::chrono::system_clock::time_point when) {
        const std::lock_guard lock(mutex_);
        saved_.push_back(when);
    }
    std::vector<std::chrono::system_clock::time_point> saved() {
        const std::lock_guard lock(mutex_);
        return saved_;
    }

private:
    std::mutex mutex_;
    std::vector<std::chrono::system_clock::time_point> saved_;
};

class Restocker {
public:
    Restocker(Shelf& shelf, jumper::Clock& clock, jumper::EventLoops& loops) : shelf_(shelf), clock_(clock), loops_(loops), work_(loops) {}
    void start() { work_.start(run()); }
    void stop() { work_.stop(); }
    std::string moves_the_clock(jumper::TestClock* clock) { return loops_.wait(moves(clock)); }

private:
    jumper::Task<> run() {
        for (;;) {
            co_await jumper::sleep_for(5min);
            co_await jumper::blocking([this] { shelf_.save(clock_.now()); });
        }
    }
    jumper::Task<std::string> moves(jumper::TestClock* clock) {
        std::string codes;
        try {
            clock->advance(1s); // On an event loop.
        } catch (const jumper::Error& refused) { codes += refused.code().text(); }
        codes += co_await jumper::blocking([clock]() -> std::string {
            try {
                clock->advance(1s); // On the blocking pool.
            } catch (const jumper::Error& refused) { return std::string(refused.code().text()); }
            return "moved";
        });
        co_return codes;
    }
    Shelf& shelf_;
    jumper::Clock& clock_;
    jumper::EventLoops& loops_;
    jumper::TaskScope work_;
};
void restocking(jumper::Registry& app) {
    app.add<Restocker>(jumper::deps<Shelf, jumper::Clock, jumper::EventLoops>{}).on_start(&Restocker::start).on_stop(&Restocker::stop);
}
jumper::Task<int> sleeps_in_a_row() {
    for (int at = 0; at < 100; ++at) co_await jumper::sleep_for(1h);
    co_return 100;
}

void test() {
    Shelf shelf;
    jumper::TestClock clock;
    const auto began = clock.now();
    CHECK(began == std::chrono::system_clock::time_point(std::chrono::seconds{946684800})); // Midnight on 1 January 2000.
    const auto real_began = std::chrono::steady_clock::now();
    {
        trial::App app{{jumper::starters::async, restocking}};
        app.replace<Shelf>(shelf);
        app.replace<jumper::Clock>(clock);
        app.start();

        clock.advance(4min);
        CHECK(shelf.saved().empty()); // Too early.
        CHECK(clock.now() == began + 4min);
        clock.advance(1min); // The fifth minute: the round runs before this returns, also its call on the blocking pool.
        CHECK(shelf.saved().size() == 1);
        clock.advance(10min); // Two rounds, each at its own time.
        const std::vector<std::chrono::system_clock::time_point> saved = shelf.saved();
        CHECK(saved.size() == 3);
        CHECK(saved.size() == 3 && saved[0] == began + 5min && saved[1] == began + 10min && saved[2] == began + 15min);
        CHECK(clock.now() == began + 15min);

        // A hundred hours of waits in a row.
        jumper::EventLoops& loops = app.component<jumper::EventLoops>();
        int slept = 0;
        std::atomic<bool> done{false};
        std::thread asks([&] {
            slept = loops.wait(sleeps_in_a_row());
            done = true;
        });
        while (!done) clock.advance(1h);
        asks.join();
        CHECK(slept == 100);

        // Only the test moves the clock, and only forward.
        try {
            clock.advance(-1s);
            CHECK(false);
        } catch (const jumper::Error& refused) { CHECK(refused.code() == jumper::codes::test_clock_refused); }
        CHECK(app.component<Restocker>().moves_the_clock(&clock) == "JUMPER-BASE-0005JUMPER-BASE-0005");
        CHECK(app.stop().empty());
    }
    CHECK(since(real_began) < 5s);

    // Without a test, the clock is the real one, and a wait takes its time.
    trial::App app{{jumper::starters::async}};
    app.start();
    const auto now = app.component<jumper::Clock>().now();
    CHECK(now > std::chrono::system_clock::now() - 1min && now < std::chrono::system_clock::now() + 1min);
    const auto before = std::chrono::steady_clock::now();
    app.component<jumper::EventLoops>().wait(jumper::sleep_for(30ms));
    CHECK(since(before) >= 30ms);
    CHECK(app.stop().empty());
}

} // namespace test_clock

// ---- 7. The context (CTX-01, CTX-02), and "none" outside a request.
namespace context {

bool is_none() {
    const jumper::Context here = jumper::Context::current();
    here.check(); // Throws nothing.
    return !here.identity() && here.identity().subject().empty() && !here.trace() && here.name().empty() && !here.time_left() &&
           !here.stop_token().stop_possible();
}

class Probe {
public:
    explicit Probe(jumper::EventLoops& loops) : work_(loops) { none_in_the_constructor = is_none(); }
    void start() { none_in_start = is_none(); }
    void stop() {
        none_in_stop = is_none();
        work_.stop();
    }
    void begin(jumper::Task<> task) { work_.start(std::move(task)); }
    static inline bool none_in_the_constructor = false, none_in_start = false, none_in_stop = false;

private:
    jumper::TaskScope work_;
};
void probing(jumper::Registry& app) { app.add<Probe>(jumper::deps<jumper::EventLoops>{}).on_start(&Probe::start).on_stop(&Probe::stop); }

std::atomic<int> wrong{0}, done{0};

jumper::Task<> one_request(std::string who) {
    for (int round = 0; round < 3; ++round) {
        co_await jumper::sleep_for(round == 1 ? 1ms : 0ms);
        if (jumper::Context::current().identity().subject() != who) ++wrong;
        co_await jumper::blocking([&who] {
            if (jumper::Context::current().identity().subject() != who) ++wrong;
        });
        if (jumper::Context::current().identity().subject() != who) ++wrong;
    }
    ++done;
}
jumper::Task<std::string> who_asks() {
    co_await jumper::sleep_for(1ms);
    co_return jumper::Context::current().identity().subject() + (jumper::Context::current().trace() ? " traced" : "");
}
jumper::Task<> tells_who(std::string* into, std::atomic<bool>* told) {
    *into = co_await who_asks();
    *told = true;
}
jumper::Task<std::string> limit_is_kept() {
    co_await jumper::sleep_for(0ms);
    co_return jumper::with(jumper::Context{}.with_identity(jumper::Identity{"carl"}), [] {
        const jumper::Context here = jumper::Context::current();
        return std::string(here.time_left() ? ">limit kept for " : ">limit lost for ") + here.identity().subject();
    });
}

jumper::Task<std::string> as_another() {
    std::string seen = jumper::Context::current().identity().subject();
    seen += ">" + co_await jumper::with(jumper::Context::current().with_identity(jumper::Identity{"bob"}), who_asks());
    seen += ">" + jumper::Context::current().identity().subject(); // Back to the caller's.
    // Plain code under another context keeps the time limit of the place where it runs.
    seen += co_await jumper::with_timeout(1h, limit_is_kept());
    co_return seen;
}
void test() {
    CHECK(is_none()); // Before any application.
    trial::Options options;
    options.loops = 4;
    options.blocking_threads = 4;
    options.blocking_queue = 4000;
    trial::App app{{jumper::starters::async, probing}, options};
    app.start();
    CHECK(Probe::none_in_the_constructor);
    CHECK(Probe::none_in_start);
    CHECK(is_none());
    bool none_on_a_thread = false;
    std::thread other([&] { none_on_a_thread = is_none(); });
    other.join();
    CHECK(none_on_a_thread);

    // A thousand requests at the same time, on four loops: each one sees itself after every wait.
    Probe& probe = app.component<Probe>();
    for (int at = 0; at < 1000; ++at) {
        const std::string who = "user-" + std::to_string(at);
        probe.begin(jumper::with(jumper::Context{}.with_identity(jumper::Identity{who}), one_request(who)));
    }
    CHECK(soon([] { return done == 1000; }, 60s));
    CHECK(wrong == 0);

    // Plain code that waits passes its request on.
    jumper::EventLoops& loops = app.component<jumper::EventLoops>();
    jumper::Trace trace;
    trace.trace_id[0] = 1;
    const jumper::Context ann = jumper::Context{}.with_identity(jumper::Identity{"ann"}).with_trace(trace);
    CHECK(jumper::with(ann, [&] { return loops.wait(who_asks()); }) == "ann traced");
    CHECK(is_none()); // And it is gone after `with`.
    CHECK(jumper::with(ann, [&] { return loops.wait(as_another()); }) == "ann>bob traced>ann>limit kept for carl");

    // A task of a scope starts with no request, unless the caller hands its own on.
    std::string alone = "?", handed = "?";
    std::atomic<bool> told_alone{false}, told_handed{false};
    jumper::with(ann, [&] {
        probe.begin(tells_who(&alone, &told_alone));
        probe.begin(jumper::with(jumper::Context::current(), tells_who(&handed, &told_handed)));
    });
    CHECK(soon([&] { return told_alone && told_handed; }));
    CHECK(alone.empty());
    CHECK(handed == "ann traced");

    CHECK(app.stop().empty());
    CHECK(Probe::none_in_stop);
}

} // namespace context

// ---- 8. A stop function that learns its time, and a scope that lets its work finish (APP-02, APP-03).
namespace stop_with_limit {

class Mailroom {
public:
    Mailroom(jumper::EventLoops& loops, Story& story) : story_(story), letters_(loops) {}
    ~Mailroom() { story_.tell("mailroom destroyed"); }
    void send(std::chrono::milliseconds takes, std::string who) { letters_.start(letter(takes, std::move(who))); }
    void stop(std::chrono::milliseconds limit) {
        limit_seen = limit;
        letters_.stop(limit - 300ms);
        story_.tell("stop returned");
    }
    static inline std::chrono::milliseconds limit_seen{};

private:
    jumper::Task<> letter(std::chrono::milliseconds takes, std::string who) {
        const Tell ended{&story_, who + " ended"};
        try {
            co_await jumper::sleep_for(takes);
            story_.tell(who + " sent");
        } catch (const jumper::Cancelled&) {
            story_.tell(who + " cut off");
            throw;
        }
    }
    Story& story_;
    jumper::TaskScope letters_;
};
void mailing(jumper::Registry& app) { app.add<Mailroom>(jumper::deps<jumper::EventLoops, Story>{}).on_stop(&Mailroom::stop, 600ms); }

void test() {
    {
        Story story;
        trial::App app{{jumper::starters::async, mailing}};
        app.replace<Story>(story);
        app.start();
        app.component<Mailroom>().send(100ms, "short");
        app.component<Mailroom>().send(1h, "long");
        const auto began = std::chrono::steady_clock::now();
        CHECK(app.stop().empty());
        CHECK(Mailroom::limit_seen == 600ms);         // Its own limit, because the whole stop has more.
        CHECK(since(began) >= 300ms);                 // It waited for the long letter, as long as it could.
        CHECK(since(began) < 2s);
        CHECK(story.has("short sent"));               // The short letter finished by itself.
        CHECK(story.has("long cut off"));
        CHECK(story.in_order("short ended", "stop returned"));
        CHECK(story.in_order("long ended", "stop returned")); // The stop function returned after the last task.
        CHECK(story.in_order("stop returned", "mailroom destroyed"));
    }
    {
        Story story;
        trial::Options options;
        options.stop_timeout = 400ms; // The whole stop has less than the function's own limit.
        trial::App app{{jumper::starters::async, mailing}, options};
        app.replace<Story>(story);
        app.start();
        app.component<Mailroom>().send(1h, "long");
        CHECK(app.stop().empty());
        CHECK(Mailroom::limit_seen <= 400ms);
        CHECK(Mailroom::limit_seen > 300ms);
        CHECK(story.in_order("long ended", "stop returned"));
    }
}

} // namespace stop_with_limit

// ---- 9. What a web server would do (the sketch for the author of a server starter): accept, one task for each request,
// a client that goes away, a time limit, and a stop that lets requests finish. Public names only. The wire is a pretence.
namespace server {

struct Wire {
    std::string route;
    std::chrono::milliseconds takes{0}, limit{5000};
    bool plain = false;
    std::atomic<bool> gone{false}; // The client went away.
    std::atomic<int> status{0};    // What the server wrote. 0: nothing.
    std::string name_in_the_handler, plain_in_plain;
};

class Listener {
public:
    void arrive(Wire* wire) {
        const std::lock_guard lock(mutex_);
        waiting_.push_back(wire);
    }
    void close() { closed_ = true; }
    jumper::Task<Wire*> accept() {
        for (;;) {
            if (closed_) co_return nullptr;
            if (Wire* wire = take()) co_return wire;
            co_await jumper::sleep_for(1ms);
        }
    }

private:
    Wire* take() {
        const std::lock_guard lock(mutex_);
        if (waiting_.empty()) return nullptr;
        Wire* wire = waiting_.front();
        waiting_.pop_front();
        return wire;
    }
    std::mutex mutex_;
    std::deque<Wire*> waiting_;
    std::atomic<bool> closed_{false};
};

class Server {
public:
    Server(Listener& listener, jumper::EventLoops& loops, Story& story) : listener_(listener), loops_(loops), story_(story), requests_(loops) {}
    ~Server() { story_.tell("server destroyed"); }
    void start() { requests_.start(accept()); }
    void stop(std::chrono::milliseconds limit) {
        listener_.close();               // Stop accepting.
        requests_.stop(limit - 300ms);   // Let the requests finish, then cut off the rest, then wait for them.
        story_.tell("stop returned");
    }

private:
    jumper::Task<> accept() {
        while (Wire* wire = co_await listener_.accept()) requests_.start(serve(wire)); // One task for each request.
        story_.tell("accepting ended");
    }
    jumper::Task<> serve(Wire* wire) {
        const Tell ended{&story_, wire->route + " ended"};
        const jumper::Context context = jumper::Context{}.with_name(wire->route);
        // The first to end wins: the answer, or the client that goes away. The other one is cancelled (CTX-03).
        co_await jumper::first(closed(wire), jumper::with(context, answer(wire)));
    }
    jumper::Task<> closed(Wire* wire) {
        while (!wire->gone) co_await jumper::sleep_for(1ms);
    }
    jumper::Task<> answer(Wire* wire) {
        int status = 0;
        try {
            status = co_await jumper::with_timeout(wire->limit, handle(wire));
        } catch (const jumper::DeadlineExceeded&) { status = 503; }
        wire->status = status;
    }
    jumper::Task<int> handle(Wire* wire) {
        if (wire->plain) co_return co_await jumper::plain_handler([this, wire] { return plain_handler(wire); });
        co_await jumper::sleep_for(wire->takes);
        co_return 200;
    }
    // A plain handler: it has a thread of its own, it may block, and it may wait for an awaiting function.
    int plain_handler(Wire* wire) {
        wire->name_in_the_handler = jumper::Context::current().name();
        std::this_thread::sleep_for(wire->takes);
        wire->plain_in_plain = loops_.wait(plain_again());
        return 200;
    }
    jumper::Task<std::string> plain_again() {
        try {
            co_await jumper::plain_handler([] {}); // The plain pool would wait for itself.
        } catch (const jumper::Error& refused) { co_return std::string(refused.code().text()); }
        co_return "not refused";
    }
    Listener& listener_;
    jumper::EventLoops& loops_;
    Story& story_;
    jumper::TaskScope requests_;
};
void serving(jumper::Registry& app) {
    app.add<Server>(jumper::deps<Listener, jumper::EventLoops, Story>{}).on_start(&Server::start).on_stop(&Server::stop, 1s);
}

void test() {
    Story story;
    Listener listener;
    Wire fast, gone, late, finishing, endless, after;
    fast.route = "GET /fast", fast.plain = true, fast.takes = 10ms;
    gone.route = "GET /gone", gone.takes = 1h, gone.limit = 2h;
    late.route = "GET /late", late.takes = 1h, late.limit = 50ms;
    finishing.route = "GET /finishing", finishing.takes = 150ms;
    endless.route = "GET /endless", endless.takes = 1h, endless.limit = 2h;
    after.route = "GET /after";
    trial::App app{{jumper::starters::async, serving}};
    app.replace<Story>(story);
    app.replace<Listener>(listener);
    app.start();

    listener.arrive(&fast);
    listener.arrive(&gone);
    listener.arrive(&late);
    CHECK(soon([&] { return fast.status == 200; }));
    CHECK(fast.name_in_the_handler == "GET /fast");       // The plain handler ran for its request, on a thread of its own.
    CHECK(fast.plain_in_plain == "JUMPER-ASYNC-0002");
    CHECK(soon([&] { return late.status == 503; }));       // The time limit answered.
    CHECK(soon([&] { return story.has("GET /late ended"); }));
    CHECK(!story.has("GET /gone ended"));
    gone.gone = true;                                      // The client goes away: its request is cancelled.
    CHECK(soon([&] { return story.has("GET /gone ended"); }));
    CHECK(gone.status == 0);

    listener.arrive(&finishing);
    listener.arrive(&endless);
    std::this_thread::sleep_for(30ms); // Both requests are in flight.
    const auto began = std::chrono::steady_clock::now();
    CHECK(app.stop().empty());
    CHECK(since(began) >= 700ms); // The stop waited for the endless request as long as it could,
    CHECK(since(began) < 3s);     // and then cut it off.
    CHECK(finishing.status == 200); // The request in flight finished.
    CHECK(endless.status == 0);
    CHECK(story.in_order("accepting ended", "stop returned"));
    CHECK(story.in_order("GET /finishing ended", "stop returned"));
    CHECK(story.in_order("GET /endless ended", "stop returned"));
    CHECK(story.in_order("stop returned", "server destroyed")); // No request outlived the server.
    listener.arrive(&after);
    std::this_thread::sleep_for(20ms);
    CHECK(after.status == 0);
}

} // namespace server

// ---- 10. What is refused, and with which code: a scope where its destructor would block, a stop that would wait for
// its caller, and a task that is used twice.
namespace refusals {

std::string code_of(const jumper::Error& error) { return std::string(error.code().text()); }

class Desk {
public:
    explicit Desk(jumper::EventLoops& loops) : loops_(loops), work_(loops) {}
    void stop() { work_.stop(); }

    // A scope as a local of an awaiting function: its destructor would hold up the loop that its task needs.
    jumper::Task<std::string> scope_on_a_loop() {
        try {
            jumper::TaskScope local(loops_);
            local.start(jumper::sleep_for(1ms));
        } catch (const jumper::Error& refused) { co_return code_of(refused); }
        co_return "not refused";
    }
    jumper::Task<std::string> scope_in_a_call() {
        co_return co_await jumper::blocking([this]() -> std::string {
            try {
                const jumper::TaskScope local(loops_);
            } catch (const jumper::Error& refused) { return code_of(refused); }
            return "not refused";
        });
    }
    jumper::Task<std::string> stop_on_a_loop() {
        try {
            work_.stop();
        } catch (const jumper::Error& refused) { co_return code_of(refused); }
        co_return "not refused";
    }
    jumper::Task<std::string> stop_in_a_call() {
        co_return co_await jumper::blocking([this]() -> std::string {
            try {
                work_.stop();
            } catch (const jumper::Error& refused) { return code_of(refused); }
            return "not refused";
        });
    }
    // A plain handler stops the scope of the task that awaits it: the stop would wait for that task, which waits for the handler.
    void stop_from_a_handler() { work_.start(runs_a_handler()); }
    jumper::Task<> runs_a_handler() {
        from_a_handler = co_await jumper::plain_handler([this]() -> std::string {
            try {
                work_.stop();
            } catch (const jumper::Error& refused) { return code_of(refused); }
            return "not refused";
        });
        handled = true;
    }
    jumper::Task<int> one() { co_return 1; }
    jumper::Task<std::string> awaited_twice() {
        jumper::Task<int> task = one();
        const int first = co_await std::move(task);
        try {
            co_await std::move(task); // What a retry loop does by mistake.
        } catch (const jumper::Error& refused) { co_return code_of(refused) + " after " + std::to_string(first); }
        co_return "not refused";
    }
    std::string from_a_handler;
    std::atomic<bool> handled{false};

private:
    jumper::EventLoops& loops_;
    jumper::TaskScope work_;
};
void desk(jumper::Registry& app) { app.add<Desk>(jumper::deps<jumper::EventLoops>{}).on_stop(&Desk::stop); }

void test() {
    trial::Options options;
    options.loops = 1; // One loop: a scope that blocks it has nobody left to run its task.
    trial::App app{{jumper::starters::async, desk}, options};
    app.start();
    Desk& at_desk = app.component<Desk>();
    jumper::EventLoops& loops = app.component<jumper::EventLoops>();
    CHECK(loops.wait(at_desk.scope_on_a_loop()) == "JUMPER-ASYNC-0001");
    CHECK(loops.wait(at_desk.scope_in_a_call()) == "JUMPER-ASYNC-0002");
    CHECK(loops.wait(at_desk.stop_on_a_loop()) == "JUMPER-ASYNC-0001");
    CHECK(loops.wait(at_desk.stop_in_a_call()) == "JUMPER-ASYNC-0002");
    at_desk.stop_from_a_handler();
    CHECK(soon([&] { return at_desk.handled.load(); }));
    CHECK(at_desk.from_a_handler == "JUMPER-ASYNC-0002");
    CHECK(loops.wait(at_desk.awaited_twice()) == "JUMPER-ASYNC-0007 after 1");
    jumper::Task<int> task = at_desk.one();
    CHECK(loops.wait(std::move(task)) == 1);
    std::string second = "not refused";
    try {
        static_cast<void>(loops.wait(std::move(task)));
    } catch (const jumper::Error& refused) { second = code_of(refused); }
    CHECK(second == "JUMPER-ASYNC-0007");
    CHECK(app.stop().empty());
}

} // namespace refusals

// ---- 11. The rules of a scope: nothing starts after the stop, a second stop waits like the first, the grace is real
// time, and a scope that nobody stopped says what still ran.
namespace scope_rules {

class Desk {
public:
    Desk(jumper::EventLoops& loops, Story& story) : story_(story), work_(loops) {}
    void stop() { work_.stop(); }
    bool start_one(std::string who, std::chrono::milliseconds lasts) { return work_.start(runs(std::move(who), lasts)); }
    void hold(Gate* gate) { work_.start(holds(gate)); }
    void stop_work(std::chrono::milliseconds grace) { work_.stop(grace); }
    bool start_with(std::shared_ptr<std::atomic<int>> held) { return work_.start(holds_a_value(std::move(held))); }
    bool start_until(std::atomic<bool>* told) { return work_.start(runs_until(told)); }

private:
    jumper::Task<> runs(std::string who, std::chrono::milliseconds lasts) {
        story_.tell(who + " began"); // Before its first wait.
        const Tell ended{&story_, who + " ended"};
        co_await jumper::sleep_for(lasts);
        story_.tell(who + " done"); // Its wait ended by itself, and not by a cancellation.
    }
    jumper::Task<> holds(Gate* gate) {
        const Tell ended{&story_, "held ended"};
        co_await jumper::blocking([this, gate] {
            story_.tell("held runs");
            gate->wait();
        });
    }
    jumper::Task<> holds_a_value(std::shared_ptr<std::atomic<int>> held) {
        co_await jumper::sleep_for(1ms);
        *held += 1;
    }
    jumper::Task<> runs_until(std::atomic<bool>* told) {
        const Tell ended{&story_, "told ended"};
        while (!*told) co_await jumper::sleep_for(1ms);
    }
    Story& story_;
    jumper::TaskScope work_;
};
// A component that forgot its stop function. Its scope ends the task in its destructor, and says so.
class Forgetful {
public:
    explicit Forgetful(jumper::EventLoops& loops) : work_(loops) {}
    void start() { work_.start(jumper::with(jumper::Context{}.with_name("nightly"), nightly())); }

private:
    jumper::Task<> nightly() { co_await jumper::sleep_for(1h); }
    jumper::TaskScope work_;
};
void desks(jumper::Registry& app) {
    app.add<Desk>(jumper::deps<jumper::EventLoops, Story>{}).on_stop(&Desk::stop);
    app.add<Forgetful>(jumper::deps<jumper::EventLoops>{}).on_start(&Forgetful::start);
}

void test() {
    Story story;
    {
        trial::App app{{jumper::starters::async, desks}};
        app.replace<Story>(story);
        app.start();
        Desk& desk = app.component<Desk>();
        CHECK(desk.start_one("endless", 1h));
        Gate gate;
        desk.hold(&gate);
        CHECK(soon([&] { return story.has("endless began") && story.has("held runs"); }));

        // A task that has ended is destroyed at once, with what it held: the scope lives on, and keeps nothing of it.
        const auto held = std::make_shared<std::atomic<int>>(0);
        for (int at = 0; at < 100; ++at) CHECK(desk.start_with(held));
        CHECK(soon([&] { return held.use_count() == 1; }));
        CHECK(*held == 100);

        // Two calls of stop, the first with a grace below zero. Neither returns while a call runs that nothing can interrupt.
        std::atomic<int> returned{0};
        std::thread first([&] {
            desk.stop_work(-1s);
            ++returned;
        });
        std::this_thread::sleep_for(30ms);
        std::thread second([&] {
            desk.stop_work(0ms);
            ++returned;
        });
        CHECK(soon([&] { return story.has("endless ended"); }, 3s)); // A grace below zero did not wait.
        std::this_thread::sleep_for(50ms);
        CHECK(returned == 0);
        gate.open();
        first.join();
        second.join();
        CHECK(returned == 2);
        CHECK(story.has("held ended"));

        // After the stop no task starts: not even its first step runs.
        CHECK(!desk.start_one("late", 1ms));
        std::this_thread::sleep_for(30ms);
        CHECK(!story.has("late began"));
        CHECK(app.stop().empty());
        CHECK(trial::noted("JUMPER-ASYNC-0005 scope_not_stopped tasks=1 work=nightly"));
    }
    {
        // The grace is real time, also when a test clock stands still.
        jumper::TestClock clock;
        trial::App app{{jumper::starters::async, desks}};
        app.replace<Story>(story);
        app.replace<jumper::Clock>(clock);
        app.start();
        Desk& desk = app.component<Desk>();
        CHECK(desk.start_one("sleeper", 1h));
        clock.advance(0s);
        CHECK(story.has("sleeper began")); // `advance` lets what was just started reach its first wait.
        const auto began = std::chrono::steady_clock::now();
        desk.stop_work(200ms);
        CHECK(since(began) >= 150ms);
        CHECK(since(began) < 5s);
        CHECK(story.has("sleeper ended"));
        CHECK(app.stop().empty());
    }
    {
        // In the grace step the scope still starts tasks, and waits for them. After it, it starts none.
        trial::App app{{jumper::starters::async, desks}};
        app.replace<Story>(story);
        app.start();
        Desk& desk = app.component<Desk>();
        std::atomic<bool> told{false};
        CHECK(desk.start_until(&told));
        const auto began = std::chrono::steady_clock::now();
        std::thread stopper([&] { desk.stop_work(20s); });
        std::this_thread::sleep_for(100ms); // The stop waits in its grace step.
        CHECK(desk.start_one("in the grace", 300ms));
        told = true; // The first task ends at once. The grace step goes on for the task that started in it.
        stopper.join();
        CHECK(since(began) < 10s); // Both ended by themselves, so the grace step ended long before its time.
        CHECK(story.has("told ended"));
        CHECK(story.has("in the grace done")); // It finished its wait: nothing cut it off.
        CHECK(!desk.start_one("after the grace", 1ms));
        CHECK(app.stop().empty());
    }
}

} // namespace scope_rules

// ---- 12. No failure is lost, and no result (S2).
namespace failures {

jumper::Task<> fails_when_cancelled(std::string says) {
    try {
        co_await jumper::sleep_for(1h);
    } catch (const jumper::Cancelled&) { throw std::runtime_error(says); }
}
jumper::Task<> fails_after(std::chrono::milliseconds time, std::string says) {
    co_await jumper::sleep_for(time);
    throw std::runtime_error(says);
}
// Calls that nothing can interrupt, and that end after the time limit around them.
jumper::Task<int> slow_call(int value) {
    co_return co_await jumper::blocking([value] {
        std::this_thread::sleep_for(80ms);
        return value;
    });
}
jumper::Task<int> slow_call_that_fails() {
    co_return co_await jumper::blocking([]() -> int {
        std::this_thread::sleep_for(80ms);
        throw std::runtime_error("the card was charged twice");
    });
}

jumper::Task<std::string> the_loser_fails() {
    const std::size_t winner = co_await jumper::first(jumper::sleep_for(10ms), fails_when_cancelled("the rollback failed"));
    co_return "won by " + std::to_string(winner);
}
jumper::Task<std::string> the_second_failure() {
    try {
        co_await jumper::all(fails_after(10ms, "the first failure"), fails_when_cancelled("the second failure"));
    } catch (const std::runtime_error& failure) { co_return failure.what(); }
    co_return "no failure";
}
jumper::Task<std::string> fails_after_the_limit() {
    try {
        co_await jumper::with_timeout(20ms, jumper::all(slow_call_that_fails(), slow_call(1)));
    } catch (const jumper::DeadlineExceeded&) { co_return "only the limit"; } catch (const std::runtime_error& failure) {
        co_return failure.what();
    }
    co_return "no failure";
}
jumper::Task<std::string> results_after_the_limit() {
    try {
        auto [one, two] = co_await jumper::with_timeout(20ms, jumper::all(slow_call(1), slow_call(2)));
        co_return std::to_string(one) + " and " + std::to_string(two);
    } catch (const jumper::DeadlineExceeded&) { co_return "only the limit"; }
}
// A value and nothing, together: the place of the task that gives nothing holds a std::monostate.
jumper::Task<int> mixed() {
    auto [value, nothing] = co_await jumper::all(slow_call(4), jumper::sleep_for(1ms));
    static_cast<void>(nothing);
    co_return value;
}

void test() {
    trial::App app{{jumper::starters::async}};
    app.start();
    jumper::EventLoops& loops = app.component<jumper::EventLoops>();
    CHECK(loops.wait(the_loser_fails()) == "won by 0");
    CHECK(trial::noted("JUMPER-ASYNC-0004 task_failed said=the rollback failed"));
    CHECK(loops.wait(the_second_failure()) == "the first failure");
    CHECK(trial::noted("JUMPER-ASYNC-0004 task_failed said=the second failure"));
    CHECK(loops.wait(fails_after_the_limit()) == "the card was charged twice");
    CHECK(loops.wait(results_after_the_limit()) == "1 and 2");
    CHECK(loops.wait(mixed()) == 4);
    CHECK(app.stop().empty());
}

} // namespace failures

// ---- 13. Something from outside ends a wait: jumper::Completion.
namespace completion {

jumper::Task<int> waits_for(jumper::Completion<int> number) { co_return co_await number.wait(); }
jumper::Task<std::string> who_goes_on(jumper::Completion<> signal) {
    const std::thread::id before = std::this_thread::get_id();
    co_await signal.wait();
    co_return std::string(std::this_thread::get_id() == before ? "the same loop" : "ANOTHER THREAD") + " as " + jumper::Context::current().identity().subject();
}
jumper::Task<std::string> with_a_limit(jumper::Completion<int> never) {
    try {
        co_await jumper::with_timeout(20ms, never.wait());
    } catch (const jumper::DeadlineExceeded&) { co_return "the limit"; }
    co_return "it came";
}

// A value whose move throws when the test says so.
struct Fussy {
    explicit Fussy(int of) : value(of) {}
    Fussy(const Fussy& other) : value(other.value) {}
    Fussy(Fussy&& other) : value(other.value) {
        if (++moves == throws_at) throw std::runtime_error("the value could not be moved");
    }
    int value;
    static inline int moves = 0, throws_at = 0;
};
jumper::Task<int> value_of(jumper::Completion<Fussy> from) { co_return (co_await from.wait()).value; }

// The value comes, and then the work is asked to end, before the task that waits has run again. The value counts.
jumper::Task<> keeps_in(jumper::Completion<int> number, std::atomic<int>* got) { *got = co_await number.wait(); }
jumper::Task<> completes(jumper::Completion<int> number) {
    number.complete(5);
    co_return; // This task wins, so `first` asks the other one to end.
}
jumper::Task<int> a_value_beside_a_cancellation() {
    const jumper::Completion<int> number;
    std::atomic<int> got{0};
    co_await jumper::first(keeps_in(number, &got), completes(number));
    co_return got.load();
}

// What every request of a server does with the one signal of its stop: a wait that ends because something else won.
jumper::Task<> many_waits_that_lose(jumper::Completion<> stop_began) {
    for (int at = 0; at < 100; ++at) co_await jumper::first(stop_began.wait(), jumper::sleep_for(0ms));
}

class Waiters {
public:
    explicit Waiters(jumper::EventLoops& loops) : work_(loops) {}
    void stop() { work_.stop(); }
    void count_at(jumper::Completion<> signal) { work_.start(counts(signal)); }
    void keep(jumper::Completion<int> number) { work_.start(keeps(number)); }
    std::atomic<int> counted{0}, got{0};
    std::atomic<bool> ended{false};

private:
    jumper::Task<> counts(jumper::Completion<> signal) {
        co_await signal.wait();
        ++counted;
    }
    jumper::Task<> keeps(jumper::Completion<int> number) {
        struct Sets {
            std::atomic<bool>* flag;
            ~Sets() { *flag = true; }
        } const at_the_end{&ended};
        got = co_await number.wait();
    }
    jumper::TaskScope work_;
};
void waiting(jumper::Registry& app) { app.add<Waiters>(jumper::deps<jumper::EventLoops>{}).on_stop(&Waiters::stop); }

void test() {
    jumper::Completion<int> late, orphan;
    {
        trial::App app{{jumper::starters::async, waiting}};
        app.start();
        jumper::EventLoops& loops = app.component<jumper::EventLoops>();
        Waiters& waiters = app.component<Waiters>();

        // Before the wait, and twice: the first value stays, and every wait gets it.
        const jumper::Completion<int> early;
        CHECK(early.complete(5));
        CHECK(!early.complete(6));
        CHECK(loops.wait(waits_for(early)) == 5);
        CHECK(loops.wait(waits_for(early)) == 5);

        // From a thread of the user, for somebody else: the task goes on on its own loop, as who it was.
        const jumper::Completion<> signal;
        std::thread giver([signal] {
            std::this_thread::sleep_for(30ms);
            jumper::with(jumper::Context{}.with_identity(jumper::Identity{"bob"}), [&] { signal.complete(); });
        });
        CHECK(jumper::with(jumper::Context{}.with_identity(jumper::Identity{"ann"}), [&] { return loops.wait(who_goes_on(signal)); }) == "the same loop as ann");
        giver.join();

        // One signal for many tasks.
        const jumper::Completion<> all_of_you;
        for (int at = 0; at < 5; ++at) waiters.count_at(all_of_you);
        std::this_thread::sleep_for(20ms);
        CHECK(waiters.counted == 0);
        CHECK(all_of_you.complete());
        CHECK(soon([&] { return waiters.counted == 5; }));

        // A handle that was moved from still works: a move is a copy.
        jumper::Completion<int> moved_from;
        const jumper::Completion<int> moved_to = std::move(moved_from);
        CHECK(moved_from.complete(3)); // NOLINT(bugprone-use-after-move): that is the point.
        CHECK(loops.wait(waits_for(moved_to)) == 3);

        // A value that cannot be stored: the call throws, nothing is completed, and the next call counts.
        Fussy::moves = 0;
        jumper::Completion<Fussy>{}.complete(Fussy{0}); // Counts the moves of one call. The last one stores the value.
        Fussy::throws_at = std::exchange(Fussy::moves, 0);
        const jumper::Completion<Fussy> fussy;
        bool threw = false;
        try {
            fussy.complete(Fussy{1});
        } catch (const std::runtime_error&) { threw = true; }
        Fussy::throws_at = 0;
        CHECK(threw);
        CHECK(fussy.complete(Fussy{2}));
        CHECK(loops.wait(value_of(fussy)) == 2);

        CHECK(loops.wait(a_value_beside_a_cancellation()) == 5);

        // A wait that has ended leaves nothing behind, so one signal that lives long does not grow with the requests.
        const jumper::Completion<> lives_long;
        loops.wait(many_waits_that_lose(lives_long));
        CHECK(trial::waits_in_completions() == 0);

        // Never: only the end of the work ends the wait. Here a time limit does.
        CHECK(loops.wait(with_a_limit(jumper::Completion<int>{})) == "the limit");

        // A cancellation ends the wait. A value that comes later is kept, and a later wait gets it.
        waiters.keep(late);
        waiters.keep(orphan);
        CHECK(soon([] { return trial::waits_in_completions() == 2; })); // Both wait.
        waiters.stop();
        CHECK(trial::waits_in_completions() == 0);
        CHECK(waiters.ended);
        CHECK(waiters.got == 0);
        CHECK(app.stop().empty());
    }
    // A callback that comes after the task, its scope and the whole application are gone.
    CHECK(late.complete(9));
    CHECK(!late.complete(10));
    {
        trial::App app{{jumper::starters::async, waiting}};
        app.start();
        CHECK(app.component<jumper::EventLoops>().wait(waits_for(late)) == 9);
        CHECK(app.stop().empty());
    }
    std::thread after_all([orphan] { orphan.complete(1); });
    after_all.join();
}

} // namespace completion

// ---- 14. A stop does not wait for connections that only wait for their next request. One signal tells them all.
namespace drain {

struct Line {
    std::atomic<int> sent{0}, answered{0};
    std::chrono::milliseconds takes{0};
};

class Server {
public:
    Server(jumper::EventLoops& loops, Story& story) : story_(story), connections_(loops) {}
    void open(Line* line) { connections_.start(serve(line)); }
    void stop(std::chrono::milliseconds limit) {
        stop_began_.complete();           // A connection that waits for its next request ends now.
        connections_.stop(limit - 200ms); // A request in flight finishes. What still runs then is cut off.
        story_.tell("stop returned");
    }

private:
    // One task for each connection, request after request.
    jumper::Task<> serve(Line* line) {
        const Tell ended{&story_, "connection ended"};
        for (;;) {
            // The stop is first in the list, so it wins a tie. The other wait takes nothing, so nothing is lost when it loses.
            if (co_await jumper::first(stop_began_.wait(), readable(line)) == 0) co_return;
            const int request = line->sent; // Stands in for the read. It is outside the race.
            co_await jumper::sleep_for(line->takes);
            line->answered = request;
        }
    }
    // Stands in for a wait of the net library that takes nothing: it only says that a request is there.
    jumper::Task<> readable(Line* line) {
        while (line->sent == line->answered) co_await jumper::sleep_for(1ms);
    }
    Story& story_;
    jumper::Completion<> stop_began_;
    jumper::TaskScope connections_;
};
void serving(jumper::Registry& app) { app.add<Server>(jumper::deps<jumper::EventLoops, Story>{}).on_stop(&Server::stop, 2s); }

void test() {
    Story story;
    Line idle[3], busy;
    busy.takes = 150ms;
    trial::App app{{jumper::starters::async, serving}};
    app.replace<Story>(story);
    app.start();
    Server& server = app.component<Server>();
    for (Line& line : idle) server.open(&line);
    server.open(&busy);
    idle[0].sent = 1; // A connection that answered one request, and waits for the next.
    CHECK(soon([&] { return idle[0].answered == 1; }));
    const auto sent = std::chrono::steady_clock::now();
    busy.sent = 1;
    std::this_thread::sleep_for(30ms); // The request is in flight.
    const auto began = std::chrono::steady_clock::now();
    CHECK(app.stop().empty());
    CHECK(busy.answered == 1);    // The request in flight finished: the stop waited for it,
    CHECK(since(sent) >= 150ms);
    CHECK(since(began) < 1s);     // and nobody waited for the idle connections: the stop had 1.8 seconds for that.
    CHECK(story.count("connection ended") == 4);
    CHECK(story.in_order("connection ended", "stop returned"));
}

} // namespace drain

// ---- 15. A task that awaits only tasks that never wait: the others still run, and a stop still ends it (S4).
namespace starve {

jumper::Task<> ready() { co_return; }
class Spinner {
public:
    explicit Spinner(jumper::EventLoops& loops) : work_(loops) {}
    void start() {
        work_.start(spins());
        work_.start(ticks_on());
    }
    void stop() { work_.stop(); }
    std::atomic<long> spun{0};
    std::atomic<int> ticks{0};

private:
    jumper::Task<> spins() {
        for (;;) {
            co_await ready();
            ++spun;
        }
    }
    jumper::Task<> ticks_on() {
        for (;;) {
            co_await jumper::sleep_for(1ms);
            ++ticks;
        }
    }
    jumper::TaskScope work_;
};
void spinning(jumper::Registry& app) { app.add<Spinner>(jumper::deps<jumper::EventLoops>{}).on_start(&Spinner::start).on_stop(&Spinner::stop, 2s); }

void test() {
    trial::Options options;
    options.loops = 1;
    trial::App app{{jumper::starters::async, spinning}, options};
    app.start();
    Spinner& spinner = app.component<Spinner>();
    CHECK(soon([&] { return spinner.ticks > 20; }, 5s)); // The loop ran the other task in turn.
    CHECK(spinner.spun > 0);
    const std::vector<trial::Kept> kept = app.stop();
    CHECK(kept.empty()); // The stop ended the task: awaiting a task is a wait.
    if (!kept.empty()) std::_Exit(1); // A task that spins for ever cannot be released.
}

} // namespace starve

// ---- 16. More rules of the context and of time: a callback on the cancellation, a context that somebody kept, an
// empty subject, a wait without end, and a plain handler that waits under a test clock.
namespace context_rules {

jumper::Task<> keeps(jumper::Context* into) {
    *into = jumper::Context::current();
    co_return;
}
std::string is_over(const jumper::Context& kept) {
    try {
        kept.check();
    } catch (const jumper::Cancelled&) { return "over"; }
    return "goes on";
}
jumper::Task<std::string> kept_contexts() {
    jumper::Context in_all, in_limit;
    const jumper::Context mine = jumper::Context::current();
    co_await jumper::all(keeps(&in_all), jumper::sleep_for(1ms));
    co_await jumper::with_timeout(1h, keeps(&in_limit));
    co_return is_over(in_all) + ", " + is_over(in_limit) + ", " + is_over(mine);
}
jumper::Task<std::string> no_limit() {
    co_await jumper::with_timeout(std::chrono::nanoseconds::max(), jumper::sleep_for(5ms));
    co_return "no limit";
}

class Desk {
public:
    Desk(jumper::EventLoops& loops, Story& story) : loops_(loops), story_(story), work_(loops), short_work_(loops) {}
    void stop() {
        work_.stop();
        short_work_.stop();
    }
    void watch() { work_.start(jumper::with(jumper::Context{}.with_identity(jumper::Identity{"ann"}), watches())); }
    void stop_work() { work_.stop(); }
    void run_short() { short_work_.start(keeps_one()); }
    void sleep_without_end() { short_work_.start(sleeps_without_end()); }
    void handle() { short_work_.start(handles()); }
    std::string seen_by_the_callback = "not called";
    jumper::Context kept_by_a_short_task;
    std::atomic<bool> watching{false}, handled{false}, kept{false};

private:
    jumper::Task<> watches() {
        // What code does that waits with the standard library: it hangs a callback on the cancellation of its work.
        const std::stop_callback on_cancel(jumper::Context::current().stop_token(), [this] { seen_by_the_callback = "[" + jumper::Context::current().identity().subject() + "]"; });
        watching = true;
        co_await jumper::sleep_for(1h);
    }
    jumper::Task<> keeps_one() {
        kept_by_a_short_task = jumper::Context::current();
        kept = true; // The test reads the context only after this.
        co_return;
    }
    jumper::Task<> sleeps_without_end() {
        const Tell ended{&story_, "the sleep without end ended"};
        co_await jumper::sleep_for(std::chrono::nanoseconds::max());
    }
    jumper::Task<> handles() {
        co_await jumper::plain_handler([this] { loops_.wait(jumper::sleep_for(1min)); });
        handled = true;
    }
    jumper::EventLoops& loops_;
    Story& story_;
    jumper::TaskScope work_, short_work_;
};
void desk(jumper::Registry& app) { app.add<Desk>(jumper::deps<jumper::EventLoops, Story>{}).on_stop(&Desk::stop); }

void test() {
    Story story;
    CHECK(!jumper::Identity{""}); // An empty subject is nobody.
    CHECK(static_cast<bool>(jumper::Identity{"ann"}));
    {
        trial::App app{{jumper::starters::async, desk}};
        app.replace<Story>(story);
        app.start();
        Desk& at_desk = app.component<Desk>();
        jumper::EventLoops& loops = app.component<jumper::EventLoops>();

        // Bob ends the work of ann. Her callback runs on his thread, and it does not see him.
        at_desk.watch();
        CHECK(soon([&] { return at_desk.watching.load(); }));
        jumper::with(jumper::Context{}.with_identity(jumper::Identity{"bob"}), [&] { at_desk.stop_work(); });
        CHECK(at_desk.seen_by_the_callback == "[]");

        // A context that somebody kept is over when its work has ended, and not before.
        at_desk.run_short();
        CHECK(soon([&] { return at_desk.kept && is_over(at_desk.kept_by_a_short_task) == "over"; }, 2s));
        CHECK(loops.wait(kept_contexts()) == "over, over, goes on");

        // A time beyond the end of the clock: the sleep waits until the stop, and the limit is none.
        at_desk.sleep_without_end();
        CHECK(loops.wait(no_limit()) == "no limit");
        std::this_thread::sleep_for(50ms);
        CHECK(!story.has("the sleep without end ended"));
        CHECK(app.stop().empty());
        CHECK(story.has("the sleep without end ended"));
    }
    {
        // A plain handler waits for an awaiting function that sleeps. The test clock can move: the handler counts as waiting.
        jumper::TestClock clock;
        trial::App app{{jumper::starters::async, desk}};
        app.replace<Story>(story);
        app.replace<jumper::Clock>(clock);
        app.start();
        Desk& at_desk = app.component<Desk>();
        at_desk.handle();
        clock.advance(30s);
        CHECK(!at_desk.handled);
        clock.advance(30s);
        CHECK(at_desk.handled);
        CHECK(app.stop().empty());
    }
}

} // namespace context_rules

} // namespace

int main(int count, char** arguments) {
    const std::string name = count > 1 ? arguments[1] : "";
    if (name == "stop_while_awaiting") stop_while_awaiting::test();
    else if (name == "ignores_cancellation") ignores_cancellation::test();
    else if (name == "deadline") deadline::test();
    else if (name == "children") children::test();
    else if (name == "blocking") blocking::test();
    else if (name == "test_clock") test_clock::test();
    else if (name == "context") context::test();
    else if (name == "stop_with_limit") stop_with_limit::test();
    else if (name == "server") server::test();
    else if (name == "refusals") refusals::test();
    else if (name == "scope_rules") scope_rules::test();
    else if (name == "failures") failures::test();
    else if (name == "completion") completion::test();
    else if (name == "drain") drain::test();
    else if (name == "starve") starve::test();
    else if (name == "context_rules") context_rules::test();
    else return std::printf("usage: works <test>\n"), 2;
    if (failed != 0) {
        std::printf("%s: %d failed. The notes of the trial:\n", name.c_str(), failed);
        for (const std::string& line : trial::notes()) std::printf("    %s\n", line.c_str());
    }
    return failed == 0 ? 0 : 1;
}
