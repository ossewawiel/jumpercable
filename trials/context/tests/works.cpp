// The contracts CTX-01 to CTX-06, each with the ways in which they can break. User code, so C++20.
// Run one test with its name as the argument.
#include <jumper/engine.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <mutex>
#include <set>
#include <thread>

using namespace std::chrono_literals;
using jumper::Clock, jumper::Context, jumper::Outcome, jumper::Task, jumper::current;

static std::atomic<int> failures = 0;
#define CHECK(x) \
    do { if (!(x)) { ++failures; std::printf("%s:%d: %s\n", __FILE__, __LINE__, #x); } } while (false)

#if defined(__SANITIZE_THREAD__) || defined(__SANITIZE_ADDRESS__)
constexpr int slow = 10;
#elif defined(__has_feature)
#if __has_feature(thread_sanitizer) || __has_feature(address_sanitizer)
constexpr int slow = 10;
#else
constexpr int slow = 1;
#endif
#else
constexpr int slow = 1;
#endif
constexpr int rounds = 2000 / slow;

static std::string who() {
    const auto id = current().identity();
    return id ? id->subject : "nobody";
}
static jumper::Arrival from(std::string route, int n = 0) {
    const auto u = static_cast<std::uint64_t>(n);
    return {std::move(route), jumper::Identity{"user " + std::to_string(n)}, {u, ~u, u * 3}, Clock::now() + 10min + std::chrono::seconds(n)};
}
template <class E, class F> bool throws(F&& f) {
    try {
        f();
    } catch (const E&) { return true; } catch (...) {}
    return false;
}

// An awaitable that is not ours, and that resumes on a thread that is not ours.
struct Foreign {
    std::jthread* thread;
    std::thread::id* ran_on;
    bool await_ready() const noexcept { return false; }
    void await_suspend(std::coroutine_handle<> h) {
        *thread = std::jthread([h, on = ran_on] {
            CHECK(throws<jumper::NoRequest>([] { (void)current(); })); // Not ours, so it carries nobody.
            *on = std::this_thread::get_id();
            h.resume();
        });
    }
    int await_resume() const noexcept { return 7; }
};

// The same, resumed inline by code that is busy with another request.
struct Event {
    std::atomic<void*> waiting = nullptr;
    auto operator co_await() {
        struct Awaiter {
            Event* e;
            bool await_ready() const noexcept { return false; }
            void await_suspend(std::coroutine_handle<> h) { e->waiting = h.address(); }
            std::string await_resume() const { return who(); }
        };
        return Awaiter{this};
    }
};

struct Seen {
    std::string subject = who();
    jumper::Trace trace = current().trace();
    Clock::time_point deadline = current().deadline();
    std::stop_token stop = current().stop();
    std::string route = current().route();
    bool operator==(const Seen&) const = default;
    bool same_values(const Seen& o) const { return subject == o.subject && trace == o.trace && deadline == o.deadline && route == o.route; }
};
static Task<Seen> see() { co_return Seen{}; }

// ---- CTX-01: the four values are the same after a resume on another thread.
static void ctx01() {
    jumper::Engine engine({.loops = 2});
    auto handler = [&]() -> Task<> {
        const Seen first;
        CHECK(first.subject == "user 5" && first.trace.low == ~std::uint64_t{5} && first.deadline != Clock::time_point::max());
        const auto start = std::this_thread::get_id();
        std::set<std::thread::id> threads{start};
        auto look = [&] { CHECK(Seen{} == first); threads.insert(std::this_thread::get_id()); };

        for (unsigned i = 0; i < 6; ++i) { // One and the same coroutine changes its thread.
            co_await jumper::move_to(engine.loop(i % 2));
            look();
            co_await jumper::sleep_for(1ms);
            look();
        }
        CHECK(threads.size() == 2);

        const auto mine = std::this_thread::get_id();
        const auto [seen, thread] = co_await jumper::blocking([] { return std::pair(Seen{}, std::this_thread::get_id()); });
        CHECK(seen == first && thread != mine && !threads.contains(thread));
        CHECK(std::this_thread::get_id() == mine);
        look();

        std::jthread owned;
        std::thread::id elsewhere;
        CHECK(co_await Foreign(&owned, &elsewhere) == 7);
        CHECK(elsewhere != mine && std::this_thread::get_id() == mine);
        look();

        auto child = [](std::thread::id parent) -> Task<Seen> { CHECK(std::this_thread::get_id() != parent); co_return Seen{}; };
        CHECK(co_await jumper::on(engine.loop(0), child(mine)) == first); // This task ended on loop 1.
        CHECK(std::this_thread::get_id() == mine);
        look();
        // A child gets the same values, and a stop token of its own scope.
        const auto [a, b] = co_await jumper::all(see(), jumper::on(engine.loop(0), see()));
        CHECK(a.same_values(first) && b.same_values(first));
        look();
    };
    CHECK(engine.awaiting(from("GET /one", 5), handler).wait() == Outcome::done);

    CHECK(engine.plain(from("GET /plain", 5), [] {
        const Seen first;
        CHECK(first.subject == "user 5");
        CHECK(jumper::wait(see()) == first);
        jumper::wait(jumper::pause(1ms));
        CHECK(Seen{} == first);
        std::atomic<int> same = 0;
        jumper::parallel({[&] { same += Seen{}.same_values(first); }, [&] { same += Seen{}.same_values(first); }});
        CHECK(same == 2);
        std::jthread([&, look = jumper::carry([&] { CHECK(Seen{} == first); })]() mutable { look(); }).join();
        std::jthread([] { CHECK(throws<jumper::NoRequest>([] { (void)current(); })); }).join();
    }).wait() == Outcome::done);

    // Request 9 resumes something that request 8 waits for.
    Event event;
    auto waits = engine.awaiting(from("GET /8", 8), [&]() -> Task<> { CHECK(co_await event == "user 8"); CHECK(who() == "user 8"); });
    CHECK(engine.awaiting(from("GET /9", 9), [&]() -> Task<> {
        while (!event.waiting) co_await jumper::sleep_for(1ms);
        std::coroutine_handle<>::from_address(event.waiting).resume();
        CHECK(who() == "user 9");
    }).wait() == Outcome::done);
    CHECK(waits.wait() == Outcome::done);

    // A login in the middle: what runs inside has the new identity, and outside nothing changed.
    CHECK(engine.awaiting({.route = "GET /login"}, []() -> Task<> {
        CHECK(who() == "nobody");
        auto inner = []() -> Task<std::string> { co_await jumper::sleep_for(1ms); co_return who(); };
        CHECK(co_await jumper::with(current().with_identity({"ann"}), inner()) == "ann");
        CHECK(who() == "nobody");
        co_await jumper::sleep_for(1ms);
        CHECK(who() == "nobody");
    }).wait() == Outcome::done);
    CHECK(engine.plain({.route = "GET /login"}, [] {
        CHECK(jumper::with(current().with_identity({"ann"}), [] { return jumper::wait(jumper::pause(1ms)), who(); }) == "ann");
        CHECK(who() == "nobody");
    }).wait() == Outcome::done);
}

// ---- CTX-02: 1,000 requests in flight at once never see each other.
static void ctx02() {
    constexpr int count = 1000;
    jumper::Engine engine({.loops = 4, .handlers = 32, .blockers = 8});
    std::atomic<int> inside = 0, looks = 0, wrong = 0;
    const auto base = Clock::now() + 10min;
    auto route = [](int n) { return "GET /" + std::to_string(n % count); };
    auto deadline = [&](int n) { return base + std::chrono::seconds(n % count); };
    auto arrive = [&](int n) { auto a = from(route(n), n); a.deadline = deadline(n); return a; };
    auto look = [&](int n) {
        const Seen s;
        const auto u = static_cast<std::uint64_t>(n);
        ++looks;
        if (s.subject != "user " + std::to_string(n) || s.trace != jumper::Trace{u, ~u, u * 3} || s.route != route(n) || s.deadline != deadline(n)) ++wrong;
    };
    auto child = [&](int n, int ms) -> Task<> {
        look(n);
        co_await jumper::sleep_for(std::chrono::milliseconds(ms));
        look(n);
    };
    auto handler = [&](int n) -> Task<> {
        look(n);
        ++inside;
        while (inside < count) { co_await jumper::sleep_for(1ms); look(n); } // Nobody leaves before all are in.
        for (unsigned i = 0; i < 4; ++i) {
            co_await jumper::move_to(engine.loop((static_cast<unsigned>(n) + i) % 4));
            look(n);
            co_await jumper::blocking([&] { look(n); });
            look(n);
        }
        co_await jumper::all(child(n, n % 3), jumper::on(engine.loop(static_cast<unsigned>(n) % 4), child(n, 1)));
        look(n);
        co_await jumper::with(current().with_identity({"user " + std::to_string(n + count)}).with_trace(from("", n + count).trace), child(n + count, 1));
        look(n);
    };
    std::vector<jumper::Request> all;
    for (int n = 0; n < count; ++n) {
        all.push_back(engine.awaiting(arrive(n), [&, n]() -> Task<> { co_await handler(n); }));
        all.push_back(engine.plain(arrive(n), [&, n] {
            look(n);
            jumper::wait(child(n, n % 3));
            look(n);
            jumper::parallel({[&] { look(n); }, [&] { look(n); }, [&] { jumper::wait(child(n, 1)); }});
            look(n);
        }));
    }
    for (const auto& r : all) CHECK(r.wait() == Outcome::done);
    CHECK(inside == count);
    CHECK(looks >= count * 25);
    CHECK(wrong == 0);
}

// ---- CTX-03: a disconnect ends the request's tasks, wherever they wait.
// How long one run usually takes. The middle of 20, because one stall would spoil the average.
template <class F> static Clock::duration usual_time(F run) {
    std::array<Clock::duration, 20> times;
    for (auto& time : times) {
        const auto begin = Clock::now();
        run();
        time = Clock::now() - begin;
    }
    std::ranges::nth_element(times, times.begin() + 10);
    return times[10];
}
static void ctx03() {
    jumper::Engine engine;
    std::atomic<int> started = 0, stopped = 0;
    auto wait_long = [&]() -> Task<> {
        ++started;
        try {
            co_await jumper::sleep_for(1h);
        } catch (const jumper::Cancelled&) { ++stopped; throw; }
    };
    const auto begin = Clock::now();
    auto a = engine.awaiting(from("GET /slow"), [&]() -> Task<> { co_await jumper::all(wait_long(), jumper::on(engine.loop(1), wait_long()), wait_long()); });
    auto p = engine.plain(from("GET /slow"), [&] { jumper::parallel({[&] { jumper::wait(wait_long()); }, [&] { jumper::wait(wait_long()); }}); });
    auto other = engine.awaiting(from("GET /fast"), []() -> Task<> { co_await jumper::sleep_for(30ms); });
    while (started < 5) std::this_thread::sleep_for(1ms);
    a.disconnect();
    p.disconnect();
    CHECK(a.wait() == Outcome::cancelled);
    CHECK(p.wait() == Outcome::cancelled);
    CHECK(stopped == 5);
    CHECK(other.wait() == Outcome::done); // Nobody else is touched.
    CHECK(Clock::now() - begin < 30s);

    // The disconnect races with the timer. Each request ends once, in one way or the other. A pause of 50 us takes up to 16 ms on Windows, so the
    // disconnects are spread over twice the time that it takes here, and nothing sleeps to get there.
    auto race = [&] { return engine.awaiting(from("GET /race"), [&]() -> Task<> { co_await jumper::all(jumper::pause(50us), jumper::on(engine.loop(1), jumper::pause(60us))); }); };
    const auto usual = usual_time([&] { race().wait(); });
    const int races = static_cast<int>(std::min<long long>(rounds, 5s / usual));
    int done = 0, cancelled = 0;
    for (int i = 0; i < races; ++i) {
        const auto until = Clock::now() + usual * 2 * (i % 150) / 150;
        auto r = race();
        while (Clock::now() < until) std::this_thread::yield();
        r.disconnect();
        const auto outcome = r.wait();
        done += outcome == Outcome::done;
        cancelled += outcome == Outcome::cancelled;
    }
    std::printf("%d races: %d done, %d cancelled\n", races, done, cancelled);
    CHECK(races > 100 && done + cancelled == races);
    CHECK(done > races / 20 && cancelled > races / 20); // Both ways are common, so the disconnects land around the end of the timer.
}
static void ctx03_queue() { // A blocking call that is still in the queue never starts.
    jumper::Engine engine({.loops = 1, .blockers = 1});
    std::atomic<bool> busy = false, release = false, ran = false;
    auto a = engine.awaiting(from("GET /a"), [&]() -> Task<> { co_await jumper::blocking([&] { busy = true; while (!release) std::this_thread::sleep_for(1ms); }); });
    while (!busy) std::this_thread::sleep_for(1ms);
    auto b = engine.awaiting(from("GET /b"), [&]() -> Task<> { co_await jumper::blocking([&] { ran = true; }); });
    engine.awaiting(from("GET /c"), []() -> Task<> { co_return; }).wait(); // After this, b is in the queue.
    b.disconnect();
    release = true;
    CHECK(a.wait() == Outcome::done && b.wait() == Outcome::cancelled && !ran);
}
static void ctx03_close() { // An engine that closes cancels what still runs.
    std::optional<jumper::Request> left;
    {
        jumper::Engine engine;
        left = engine.awaiting(from("GET /slow"), []() -> Task<> { co_await jumper::sleep_for(1h); });
    }
    CHECK(left->wait() == Outcome::cancelled);
    { // Also a request that arrives while the engine closes.
        std::atomic<bool> started = false;
        jumper::Engine engine;
        (void)engine.awaiting(from("GET /slow"), [&]() -> Task<> {
            started = true;
            try { co_await jumper::sleep_for(1h); } catch (const jumper::Cancelled&) {}
            left = engine.awaiting(from("GET /new"), []() -> Task<> { co_await jumper::sleep_for(1h); });
        });
        while (!started) std::this_thread::sleep_for(1ms);
    }
    CHECK(left->wait() == Outcome::cancelled);
    { // A thread that a handler left behind stops waiting when the request ends.
        std::jthread thread;
        jumper::Engine engine;
        engine.plain(from("GET /left"), [&] { thread = std::jthread(jumper::carry([] { CHECK(throws<jumper::Cancelled>([] { jumper::wait(jumper::pause(1h)); })); })); }).wait();
        thread.join();
    }
    // The same for a thread that a child left behind. Its own scope ends before the request does.
    for (const bool plain : {true, false}) {
        std::jthread thread;
        jumper::Engine engine;
        auto leave = [&] { thread = std::jthread(jumper::carry([] { CHECK(throws<jumper::Cancelled>([] { jumper::wait(jumper::pause(1h)); })); })); };
        auto child = [&]() -> Task<> { leave(); co_return; };
        if (plain) engine.plain(from("GET /left"), [&] { jumper::parallel({leave, [] {}}); }).wait();
        else engine.awaiting(from("GET /left"), [&]() -> Task<> { co_await jumper::all(child(), jumper::pause(1ms)); }).wait();
        thread.join();
    }
}

// ---- CTX-04: children end before the state they use.
struct State {
    std::atomic<bool>* alive;
    int value = 42;
    explicit State(std::atomic<bool>* a) : alive(a) { *alive = true; }
    State(const State&) = delete;
    State& operator=(const State&) = delete;
    ~State() { *alive = false; }
};
struct ThrowsFirst { // No coroutine, so it throws before there is a task. A C++20 lambda cannot carry the mark that Clang wants.
    Task<> child;
    JUMPER_TASK_WRAPPER Task<> operator()(jumper::Scope& scope) {
        scope.start(std::move(child));
        if (current().route() == "GET /throws") throw std::runtime_error("no stock");
        return jumper::pause(1ms);
    }
};
static void ctx04() {
    jumper::Engine engine;
    std::atomic<bool> alive = false;
    std::atomic<int> ended = 0;
    auto child = [&](const State* s, std::chrono::milliseconds t) -> Task<> {
        try {
            co_await jumper::sleep_for(t);
        } catch (...) { CHECK(alive && s->value == 42); ++ended; throw; }
        co_await jumper::blocking([&] { std::this_thread::sleep_for(5ms); CHECK(alive && s->value == 42); });
        CHECK(alive && s->value == 42);
        ++ended;
    };
    auto fail = [](std::chrono::milliseconds t) -> Task<> { co_await jumper::sleep_for(t); throw std::runtime_error("no stock"); };

    // The handler ends first, and its children go on.
    CHECK(engine.awaiting(from("GET /a"), [&]() -> Task<> {
        State s(&alive);
        co_await jumper::scope([&](jumper::Scope& scope) -> Task<> {
            for (int i = 0; i < 5; ++i) scope.start(child(&s, std::chrono::milliseconds(i)));
            co_return;
        });
        CHECK(ended == 5);
    }).wait() == Outcome::done);
    CHECK(!alive && ended == 5);

    // The body throws while they run, and one child fails while the others wait for an hour.
    for (const bool body_throws : {true, false}) {
        ended = 0;
        CHECK(engine.awaiting(from("GET /b"), [&]() -> Task<> {
            State s(&alive);
            try {
                co_await jumper::scope([&](jumper::Scope& scope) -> Task<> {
                    for (int i = 0; i < 5; ++i) scope.start(child(&s, 1h));
                    co_await jumper::sleep_for(1ms);
                    if (body_throws) throw std::runtime_error("no stock");
                    scope.start(fail(1ms));
                    co_await jumper::sleep_for(1h);
                });
                CHECK(false);
            } catch (const std::runtime_error& e) { CHECK(std::string(e.what()) == "no stock"); }
            CHECK(ended == 5);
            CHECK(!current().stop().stop_requested()); // The request itself goes on.
            co_await jumper::sleep_for(1ms);
        }).wait() == Outcome::done);
        CHECK(!alive);
    }
    // A context that was made outside does not let a child escape, and a body may throw before it is a coroutine.
    ended = 0;
    CHECK(engine.awaiting(from("GET /with"), [&]() -> Task<> {
        State s(&alive);
        co_await jumper::all(jumper::with(current().with_deadline(Clock::now() + 2h), child(&s, 1h)), fail(1ms));
    }).wait() == Outcome::failed);
    CHECK(ended == 1);
    CHECK(engine.awaiting(from("GET /throws"), [&]() -> Task<> {
        State s(&alive);
        co_await jumper::scope(ThrowsFirst{child(&s, 1ms)});
    }).wait() == Outcome::failed);

    // A scope that cancels its own children has not failed.
    ended = 0;
    CHECK(engine.awaiting(from("GET /c"), [&]() -> Task<> {
        State s(&alive);
        co_await jumper::scope([&](jumper::Scope& scope) -> Task<> {
            scope.start(child(&s, 1h));
            co_await jumper::sleep_for(1ms);
            scope.cancel();
        });
    }).wait() == Outcome::done);
    CHECK(ended == 1);
    // The same with a disconnect at any moment: before, during and after the blocking call. Spread as in ctx03.
    std::atomic<int> reached = 0;
    auto leaves = [&] {
        return engine.awaiting(from("GET /d"), [&]() -> Task<> {
            std::atomic<bool> here = false;
            State s(&here);
            auto use = [&]() -> Task<> { co_await jumper::sleep_for(100us); co_await jumper::blocking([&] { ++reached; CHECK(here && s.value == 42); }); CHECK(here); };
            co_await jumper::all(use(), jumper::on(engine.loop(1), use()));
        });
    };
    const auto usual = usual_time([&] { leaves().wait(); });
    const int tries = static_cast<int>(std::min<long long>(200, 4s / usual));
    reached = 0;
    int cancelled_early = 0;
    for (int i = 0; i < tries; ++i) {
        const auto until = Clock::now() + usual * 2 * (i % 50) / 50;
        auto a = leaves();
        while (Clock::now() < until) std::this_thread::yield();
        a.disconnect();
        cancelled_early += a.wait() == Outcome::cancelled;
    }
    std::printf("%d disconnects: %d cancelled, %d blocking calls ran\n", tries, cancelled_early, reached.load());
    CHECK(tries >= 50 && reached > tries / 10 && cancelled_early > tries / 20);
    // And in plain code.
    CHECK(engine.plain(from("GET /e"), [&] {
        State s(&alive);
        const auto caller = std::this_thread::get_id();
        std::atomic<int> waiting = 0, cancelled = 0;
        auto slow_job = [&] {
            ++waiting;
            try { jumper::wait(jumper::pause(1h)); } catch (const jumper::Cancelled&) {
                if (std::this_thread::get_id() != caller) std::this_thread::sleep_for(50ms); // Long after the caller is ready.
                cancelled += alive && s.value == 42;
                throw;
            }
        };
        auto fails = [&] { while (waiting < 2) std::this_thread::sleep_for(1ms); throw std::runtime_error("no stock"); };
        CHECK(throws<std::runtime_error>([&] { jumper::parallel({fails, slow_job, slow_job}); }));
        CHECK(cancelled == 2);
    }).wait() == Outcome::done);
    CHECK(!alive);
}

// ---- CTX-05: an outgoing call gets the time that remains when it is sent.
struct Http { // Stands in for a client: it only notes what it was told.
    std::optional<std::chrono::milliseconds> told;
    Task<> get() { told = current().time_left(); co_return; }
};
struct Sql {
    std::string told;
    void query() {
        const auto left = current().time_left();
        told = left ? "SET statement_timeout = " + std::to_string(left->count()) : "";
    }
};
static void ctx05() {
    jumper::Engine engine;
    auto arrival = [](Clock::duration d) { auto a = from("GET /out"); a.deadline = Clock::now() + d; return a; };
    CHECK(engine.awaiting(arrival(60s), []() -> Task<> {
        Http http;
        co_await http.get();
        CHECK(http.told && *http.told > 0ms && *http.told <= 60s);
        const auto before = *http.told;
        co_await jumper::sleep_for(100ms);
        co_await http.get();
        CHECK(*http.told <= before - 99ms);
        // A step may take less than the request, and never more.
        co_await jumper::with(current().with_deadline(Clock::now() + 5s), http.get());
        CHECK(*http.told <= 5s);
        co_await jumper::with(current().with_deadline(Clock::now() + 1h), http.get());
        CHECK(*http.told > 5s && *http.told <= 60s);
        const auto outer = current();
        CHECK(outer.with_deadline(Clock::now() + 1h).deadline() == outer.deadline());
        // An older context, used inside a shorter step, does not bring the time back.
        auto step = [&]() -> Task<> { co_await jumper::with(outer, http.get()); };
        co_await jumper::with(outer.with_deadline(Clock::now() + 5s), step());
        CHECK(*http.told <= 5s);
        co_await jumper::all(http.get());
        CHECK(*http.told > 5s && *http.told <= 60s);
    }).wait() == Outcome::done);
    CHECK(engine.plain(arrival(60s), [] {
        Sql sql;
        jumper::wait(jumper::pause(20ms));
        sql.query();
        const int ms = std::stoi(sql.told.substr(sql.told.rfind(' ')));
        CHECK(ms > 0 && ms <= 59981);
    }).wait() == Outcome::done);
    // Less than a millisecond is not zero, because zero means "no limit".
    CHECK(engine.plain(arrival(1h), [] {
        for (int i = 0; i < 1000; ++i) {
            const auto c = current().with_deadline(Clock::now() + 500us);
            try { CHECK(c.time_left() == 1ms); } catch (const jumper::DeadlineExceeded&) {}
        }
        CHECK(throws<jumper::DeadlineExceeded>([] { (void)current().with_deadline(Clock::now() - 1ns).time_left(); }));
    }).wait() == Outcome::done);
    CHECK(engine.plain({.route = "GET /free"}, [] { CHECK(!current().time_left()); }).wait() == Outcome::done);
    // The deadline also ends a wait, in both styles, and a request that queued for too long never starts.
    CHECK(engine.awaiting(arrival(20ms), []() -> Task<> { co_await jumper::sleep_for(1h); }).wait() == Outcome::late);
    CHECK(engine.plain(arrival(20ms), [] { jumper::wait(jumper::pause(1h)); }).wait() == Outcome::late);
    bool ran = false;
    CHECK(engine.plain(arrival(-1ms), [&] { ran = true; }).wait() == Outcome::late);
    CHECK(engine.awaiting(arrival(-1ms), [&]() -> Task<> { ran = true; co_return; }).wait() == Outcome::late);
    CHECK(!ran);
}

// ---- CTX-06: blocking work leaves the loop alone, and a blocked loop is reported.
static void ctx06() {
    std::mutex mutex;
    std::vector<std::string> reports;
    auto count = [&] { std::lock_guard lock(mutex); return reports.size(); };
    jumper::Engine engine({.loops = 1, .stall = 100ms, .stalled = [&](std::string_view route, std::chrono::milliseconds t) {
        CHECK(t >= 100ms);
        std::lock_guard lock(mutex);
        reports.emplace_back(route);
    }});
    std::atomic<bool> release = false;
    auto held = engine.awaiting(from("GET /report"), [&]() -> Task<> { co_await jumper::blocking([&] { while (!release) std::this_thread::sleep_for(1ms); }); });
    // The only loop stays free: another request ends while the first one blocks.
    CHECK(engine.awaiting(from("GET /other"), []() -> Task<> { co_await jumper::sleep_for(300ms); }).wait() == Outcome::done);
    release = true;
    CHECK(held.wait() == Outcome::done);
    CHECK(count() == 0);

    // The report comes while the loop is still blocked, once, and with the right route.
    CHECK(engine.awaiting(from("GET /blocks"), [&]() -> Task<> {
        const auto begin = Clock::now();
        while (count() == 0 && Clock::now() - begin < 30s) std::this_thread::sleep_for(1ms);
        std::this_thread::sleep_for(250ms);
        co_return;
    }).wait() == Outcome::done);
    CHECK(count() == 1 && reports[0] == "GET /blocks");

    // Our own plain waits refuse to block a loop, and name the route.
    CHECK(engine.awaiting(from("GET /mixed"), []() -> Task<> {
        bool refused = false;
        try {
            jumper::wait(jumper::pause(1ms));
        } catch (const jumper::WouldBlock& e) { refused = std::string(e.what()).find("GET /mixed") != std::string::npos; }
        CHECK(refused);
        CHECK(throws<jumper::WouldBlock>([] { jumper::parallel({[] {}}); }));
        co_await jumper::blocking([] { CHECK(throws<jumper::WouldBlock>([] { jumper::wait(jumper::pause(1ms)); })); });
    }).wait() == Outcome::done);
    CHECK(engine.awaiting(from("GET /b"), []() -> Task<> { co_await jumper::blocking([] { throw std::runtime_error("disk"); }); }).wait() == Outcome::failed);
}

// ---- What else a server must survive.
static Task<int> one() { co_return 1; }
static void limits() {
    { // A long loop of short calls does not grow the stack.
        jumper::Engine engine;
        CHECK(engine.awaiting(from("GET /deep"), []() -> Task<> {
            int sum = 0;
            for (int i = 0; i < 300'000; ++i) sum += co_await one();
            CHECK(sum == 300'000);
        }).wait() == Outcome::done);
    }
    { // Children that each need the blocking pool, more of them than it has threads.
        jumper::Engine engine({.loops = 1, .handlers = 8, .blockers = 1});
        CHECK(engine.plain(from("GET /many"), [] {
            auto job = [] { jumper::wait([]() -> Task<> { co_await jumper::blocking([] { std::this_thread::sleep_for(1ms); }); }()); };
            jumper::parallel({job, job, job, job, job, job, job, job, job, job});
        }).wait() == Outcome::done);
    }
    { // A full queue refuses, in both styles.
        jumper::Engine engine({.loops = 1, .handlers = 1, .blockers = 1, .queue = 1});
        std::atomic<bool> release = false, busy = false;
        auto spin = [&] { busy = true; while (!release) std::this_thread::sleep_for(1ms); };
        auto hold = [&]() -> Task<> { co_await jumper::blocking(spin); };
        auto a = engine.awaiting(from("GET /a"), hold);
        while (!busy) std::this_thread::sleep_for(1ms);
        // The only thread for plain code is busy with the caller. Its children cannot deadlock, because the caller helps.
        CHECK(engine.plain(from("GET /b"), [&] {
            std::atomic<int> n = 0;
            auto inner = [&] { jumper::parallel({[&] { ++n; }, [&] { ++n; }}); };
            jumper::parallel({inner, inner, inner});
            CHECK(n == 6);
            // They left no helper behind, so the one place in the queue is free.
            bool taken = true;
            try { (void)engine.plain(from("GET /free"), [] {}); } catch (const jumper::Overloaded&) { taken = false; }
            CHECK(taken);
        }).wait() == Outcome::done);
        auto c = engine.awaiting(from("GET /c"), hold);
        CHECK(engine.awaiting(from("GET /d"), []() -> Task<> {
            bool full = false;
            try { co_await jumper::blocking([] {}); } catch (const jumper::Overloaded&) { full = true; }
            CHECK(full);
        }).wait() == Outcome::done);
        release = true;
        CHECK(a.wait() == Outcome::done && c.wait() == Outcome::done);

        busy = release = false;
        auto e = engine.plain(from("GET /e"), spin);
        while (!busy) std::this_thread::sleep_for(1ms);
        auto f = engine.plain(from("GET /f"), [] {});
        CHECK(throws<jumper::Overloaded>([&] { (void)engine.plain(from("GET /g"), [] {}); }));
        release = true;
        CHECK(e.wait() == Outcome::done && f.wait() == Outcome::done);
    }
}

int main(int argc, char** argv) {
    const std::pair<std::string_view, void (*)()> tests[] = {{"ctx01", ctx01}, {"ctx02", ctx02}, {"ctx03", ctx03}, {"ctx03_queue", ctx03_queue}, {"ctx03_close", ctx03_close},
                                                             {"ctx04", ctx04}, {"ctx05", ctx05}, {"ctx06", ctx06}, {"limits", limits}};
    int ran = 0;
    for (auto [name, test] : tests)
        if (argc < 2 || name == argv[1]) { test(); ++ran; }
    if (ran == 0) std::puts("no such test");
    return failures != 0 || ran == 0;
}
