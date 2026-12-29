// The user's side, as C++20. Most cases run twice: with a plain function, and with an awaiting one.
#include "pretend.hpp"

#include <cstdio>
#include <thread>

namespace {

int checks = 0, wrong = 0;
void check(bool ok, char const* what, int line, std::string const& saw = {}) {
    ++checks;
    if (ok) return;
    ++wrong;
    std::printf("line %d: %s   saw: %s\n", line, what, saw.c_str());
}
#define CHECK(...) check((__VA_ARGS__), #__VA_ARGS__, __LINE__)
std::string text(std::string const& s) { return s; }
std::string text(Kind k) { return jumper::name(k); }
template <class T> std::string text(T const& t)
    requires requires { std::to_string(t); }
{
    return std::to_string(t);
}

template <class A, class B> void same(A const& saw, B const& expected, char const* what, int line) { check(saw == expected, what, line, text(saw)); }
#define SAME(a, b) same(a, b, #a " == " #b, __LINE__)

template <class F> Kind kind_of(F f) {
    try {
        f();
    } catch (Failure const& failure) {
        return failure.kind();
    }
    return Kind::other;
}

TestClock clock_;
Shop* shop;
std::function<void(Transaction&, int)> then; // what the function does after its statement
int calls;

struct Plain {
    static int place(Transaction& tx, int n) {
        ++calls;
        tx.run("insert " + std::to_string(n));
        if (then) then(tx, n);
        return n * 10;
    }
    static jumper::Result<int> decide(Transaction& tx, int n) {
        ++calls;
        tx.run("insert " + std::to_string(n));
        if (n < 0) return Failure(Kind::duplicate, "already there");
        return n * 10;
    }
    static void nothing(Transaction& tx) { tx.run("touch"); }
    static int load(int n) {
        ++calls;
        if (n < 0) throw Failure(Kind::timeout, "slow");
        return n * 10;
    }
    static jumper::Result<int> look(int n) {
        ++calls;
        if (n < 0) return Failure(Kind::timeout, "slow");
        return n * 10;
    }
    template <class F> static decltype(auto) go(F const& f, auto... a) {
        jumper::detail::Inside inside{request()};
        return f(a...);
    }
    static jumper::Request request() { return {nullptr, deadline, &clock_}; }
    static inline std::optional<jumper::Moment> deadline;
};
struct Later {
    static Task<int> place(Transaction& tx, int n) {
        ++calls;
        co_await tx.run_later("insert " + std::to_string(n));
        if (then) then(tx, n);
        co_return n * 10;
    }
    static Task<jumper::Result<int>> decide(Transaction& tx, int n) {
        ++calls;
        co_await tx.run_later("insert " + std::to_string(n));
        if (n < 0) co_return Failure(Kind::duplicate, "already there");
        co_return n * 10;
    }
    static Task<> nothing(Transaction& tx) { co_await tx.run_later("touch"); }
    static Task<int> load(int n) {
        ++calls;
        co_await jumper::Pause{1us};
        if (n < 0) throw Failure(Kind::timeout, "slow");
        co_return n * 10;
    }
    static Task<jumper::Result<int>> look(int n) {
        ++calls;
        co_await jumper::Pause{1us};
        if (n < 0) co_return Failure(Kind::timeout, "slow");
        co_return n * 10;
    }
    template <class F> static auto go(F const& f, auto... a) {
        jumper::Loop loop{clock_};
        return loop.wait(f(a...), Plain::request());
    }
};

jumper::RetryPolicy policy(int attempts = 3) {
    return {.attempts = attempts, .delay = 50ms, .jitter = 0ms, .on = {Kind::serialization, Kind::deadlock, Kind::lost_connection}};
}
void fresh(Shop& s) {
    shop = &s;
    then = nullptr;
    calls = 0;
    clock_ = {};
    Plain::deadline.reset();
}
// The pauses of a retry, without the short ones of the pretend database.
std::string pauses() {
    std::string all;
    for (auto d : clock_.slept)
        if (d >= 1ms) all += std::to_string(d / 1ms) + " ";
    return all;
}

template <class S> void right_nesting() {
    Shop db;
    fresh(db);
    auto const place = jumper::retry(policy(), jumper::transaction(db, &S::place));
    static_assert(std::is_same_v<typename decltype(place)::signature, decltype(S::load(1))(int)>); // the handle is gone, the rest is kept
    db.failures = {{"insert 7", Kind::serialization}, {"COMMIT", Kind::deadlock}};
    SAME(S::go(place, 7), 70);
    SAME(db.all(), "1 BEGIN; 1 insert 7; 1 ROLLBACK; 2 BEGIN; 2 insert 7; 2 COMMIT; 3 BEGIN; 3 insert 7; 3 COMMIT"); // a new one each time
    SAME(db.saved.size(), 1u);
    SAME(pauses(), "50 50 ");
    SAME(db.open + db.broken, 0);

    // A failure that is not on the list, and too many that are.
    db.failures = {{"insert 8", Kind::duplicate}};
    calls = 0;
    SAME(kind_of([&] { S::go(place, 8); }), Kind::duplicate);
    SAME(calls, 1);
    db.failures = {3, {"insert 8", Kind::deadlock}};
    calls = 0;
    SAME(kind_of([&] { S::go(place, 8); }), Kind::deadlock);
    SAME(calls, 3);
    SAME(db.saved.size(), 1u);
}

template <class S> void ends_of_a_transaction() {
    Shop db;
    fresh(db);
    auto const place = jumper::transaction(db, &S::place);
    then = [](Transaction&, int) { throw std::runtime_error("not ours"); };
    bool caught = false;
    try {
        S::go(place, 1);
    } catch (std::runtime_error const& e) {
        caught = std::string(e.what()) == "not ours";
    }
    CHECK(caught); // the original exception
    SAME(db.all(), "1 BEGIN; 1 insert 1; 1 ROLLBACK");

    // A returned failure undoes it too, and still arrives (TX-02).
    db.log.clear();
    auto const decide = jumper::transaction(db, &S::decide);
    CHECK(S::go(decide, -1).failure()->kind() == Kind::duplicate);
    SAME(db.all(), "2 BEGIN; 2 insert -1; 2 ROLLBACK");
    CHECK(S::go(decide, 4).value() == 40);
    SAME(db.saved.count("insert 4"), 1u);

    // A function that swallows the failure of a statement. PostgreSQL answers its COMMIT with a rollback, and no error.
    then = [&](Transaction& tx, int) {
        try {
            tx.run("audit");
        } catch (Failure const&) {
        }
    };
    db.failures = {{"audit", Kind::duplicate}};
    SAME(kind_of([&] { S::go(place, 5); }), Kind::rolled_back);
    SAME(db.saved.count("insert 5"), 0u);

    // The same, when the statement itself is awaited.
    if constexpr (std::is_same_v<S, Later>) {
        auto const swallows = jumper::transaction(db, [](Transaction& tx) -> Task<> {
            try {
                co_await tx.run_later("audit");
            } catch (Failure const&) {
            }
        });
        db.failures = {{"audit", Kind::duplicate}};
        SAME(kind_of([&] { S::go(swallows); }), Kind::rolled_back);
    }

    // Nothing to return.
    then = nullptr;
    S::go(jumper::transaction(db, &S::nothing));
    SAME(db.saved.count("touch"), 1u);

    // A rollback that fails: the first failure arrives, and the connection is never used again.
    db.failures = {{"insert 6", Kind::duplicate}, {"ROLLBACK", Kind::lost_connection}};
    SAME(kind_of([&] { S::go(place, 6); }), Kind::duplicate);
    SAME(db.broken, 1);
    SAME(db.open, 0);
}

// The connection breaks during COMMIT. The order may be saved, so a retry must not place it again.
template <class S> void lost_commit() {
    // Only a refusal of the database itself is sure. Everything else can hide a commit, also an exception that is not ours.
    for (auto [kind, foreign] : {std::pair{Kind::lost_connection, false}, {Kind::timeout, false}, {Kind::cancelled, false}, {Kind::other, false}, {Kind::other, true}}) {
        Shop db;
        fresh(db);
        db.commit_arrives = true;
        db.foreign = foreign;
        db.failures = {{"COMMIT", kind}};
        auto wide = policy();
        wide.on = {jumper::thrown<std::exception>("everything"), Kind::lost_connection, Kind::timeout, Kind::other};
        SAME(kind_of([&] { S::go(jumper::retry(wide, jumper::transaction(db, &S::place)), 7); }), Kind::outcome_unknown);
        SAME(db.saved.count("insert 7"), 1u);
        SAME(db.broken, 1);
        SAME(db.all(), "1 BEGIN; 1 insert 7; 1 COMMIT");
    }
    // The same failure before the commit is safe to repeat.
    Shop db;
    fresh(db);
    db.failures = {{"insert 7", Kind::lost_connection}};
    SAME(S::go(jumper::retry(policy(), jumper::transaction(db, &S::place)), 7), 70);
    // The author can say that twice is harmless.
    db.failures = {{"COMMIT", Kind::lost_connection}};
    auto again = policy();
    again.on = {Kind::outcome_unknown};
    SAME(S::go(jumper::retry(again, jumper::transaction(db, &S::place)), 8), 80);

    // The database can refuse a commit for a reason that has no kind of its own. The driver says that it was an answer, so the outcome is known.
    Shop strict;
    fresh(strict);
    strict.refusals.insert(Kind::other);
    strict.failures = {{"COMMIT", Kind::other}};
    SAME(kind_of([&] { S::go(jumper::transaction(strict, &S::place), 6); }), Kind::other);
    SAME(strict.all(), "1 BEGIN; 1 insert 6; 1 COMMIT");
    SAME(strict.broken, 0);

    // A statement without an answer leaves the connection busy. Not even a ROLLBACK may follow.
    for (Kind kind : {Kind::lost_connection, Kind::timeout, Kind::cancelled}) {
        Shop busy;
        fresh(busy);
        busy.failures = {{"insert 5", kind}};
        SAME(kind_of([&] { S::go(jumper::transaction(busy, &S::place), 5); }), kind);
        SAME(busy.all(), "1 BEGIN; 1 insert 5");
        SAME(busy.broken, 1);
    }

    // A BEGIN without an answer: nothing is lost, but nobody may use that connection again.
    Shop other;
    fresh(other);
    other.failures = {{"BEGIN", Kind::lost_connection}};
    SAME(S::go(jumper::retry(policy(), jumper::transaction(other, &S::place)), 9), 90);
    SAME(other.broken, 1);
    SAME(other.all(), "1 BEGIN; 2 BEGIN; 2 insert 9; 2 COMMIT");
}

// A paused task is destroyed. It runs no handler, so each point where it can wait is tried (TL-14).
void cut_off() {
    for (std::string const at : {"BEGIN", "insert 1", "COMMIT", "ROLLBACK"}) {
        Shop db;
        fresh(db);
        db.silent = at;
        if (at == "ROLLBACK") db.failures = {{"insert 1", Kind::duplicate}};
        jumper::Loop loop{clock_};
        loop.start([](Shop& s) -> Task<> { co_await jumper::transaction(s, &Later::place)(1); }(db));
        loop.run(); // ends when nothing can go on, and destroys what is left
        check(db.broken == 1 && db.open == 0 && db.saved.empty(), "the connection is dropped", __LINE__, at + ": " + db.all());
    }

    // The outer function gives up on a part of its work, and returns as if nothing happened. Half of that part must not be saved.
    auto half = [&](Shop& db, auto make, char const* expected, int broken) {
        fresh(db);
        auto const outer = jumper::transaction(db, [&](Transaction& tx) -> Task<> {
            co_await tx.run_later("a");
            auto part = make(tx);
            co_await GiveUpOn<void>{part, 10ms};
        });
        SAME(kind_of([&] { Later::go(outer); }), Kind::rolled_back);
        SAME(db.all(), expected);
        SAME(db.saved.size(), 0u);
        SAME(db.broken, broken);
        SAME(db.open, 0);
    };
    Shop between;
    auto const pauses_between = jumper::transaction(between, [](Transaction& tx) -> Task<> {
        co_await tx.run_later("b");
        co_await std::suspend_always{};
        co_await tx.run_later("c");
    });
    half(between, [&](Transaction& tx) -> Task<> { co_await pauses_between(tx); }, "1 BEGIN; 1 a; 1 b; 1 ROLLBACK", 0);
    Shop between_with_value;
    auto const pauses_with_value = jumper::transaction(between_with_value, [](Transaction& tx) -> Task<int> {
        co_await tx.run_later("b");
        co_await std::suspend_always{};
        co_return 1;
    });
    fresh(between_with_value);
    auto const outer = jumper::transaction(between_with_value, [&](Transaction& tx) -> Task<> {
        auto part = pauses_with_value(tx);
        co_await GiveUpOn<int>{part, 10ms};
    });
    SAME(kind_of([&] { Later::go(outer); }), Kind::rolled_back);
    SAME(between_with_value.saved.size(), 0u);
    // In the middle of a statement, the connection is still busy with it. So not even a ROLLBACK may follow.
    Shop inside;
    inside.silent = "b";
    half(inside, [](Transaction& tx) -> Task<> { co_await tx.run_later("b"); }, "1 BEGIN; 1 a; 1 b", 1);

    // The part that was given up lives on, also after the transaction. Its end comes too late to stop a commit, and must not touch the transaction.
    for (std::string const silent : {"", "b"}) {
        Shop db;
        fresh(db);
        db.silent = silent;
        std::optional<Task<>> kept;
        auto const part = jumper::transaction(db, [](Transaction& tx) -> Task<> {
            co_await tx.run_later("b");
            co_await std::suspend_always{};
        });
        auto const careless = jumper::transaction(db, [&](Transaction& tx) -> Task<> {
            kept.emplace(part(tx));
            co_await GiveUpOn<void>{*kept, 10ms};
        });
        SAME(kind_of([&] { Later::go(careless); }), Kind::rolled_back);
        SAME(db.all(), silent.empty() ? "1 BEGIN; 1 b; 1 ROLLBACK" : "1 BEGIN; 1 b");
        SAME(db.saved.size(), 0u);
    }
    // And no other statement may go out while the answer of the first can still come.
    Shop busy;
    fresh(busy);
    busy.silent = "b";
    auto const goes_on = jumper::transaction(busy, [](Transaction& tx) -> Task<> {
        auto first = tx.run_later("b");
        co_await GiveUpOn<void>{first, 10ms};
        try {
            co_await tx.run_later("c");
        } catch (Failure const& failure) {
            CHECK(std::string(failure.what()).starts_with("JUMPER-TX-0005"));
        }
    });
    SAME(kind_of([&] { Later::go(goes_on); }), Kind::rolled_back);
    SAME(busy.all(), "1 BEGIN; 1 b");
}

// A handle of one database, given to a function that belongs to another.
template <class S> void two_databases() {
    Shop a, b;
    fresh(a);
    auto const audit = jumper::transaction(b, &S::place);
    if constexpr (std::is_same_v<S, Plain>) {
        SAME(kind_of([&] { S::go(jumper::transaction(a, [&](Transaction& tx, int n) { return audit(tx, n); }), 1); }), Kind::other_database);
        auto const apart = jumper::requires_new(b, &S::place);
        SAME(S::go(jumper::transaction(a, [&](Transaction& tx, int n) { return Plain::place(tx, n) + apart(n); }), 1), 20);
    } else {
        SAME(kind_of([&] { S::go(jumper::transaction(a, [&](Transaction& tx, int n) -> Task<int> { co_return co_await audit(tx, n); }), 1); }), Kind::other_database);
        auto const apart = jumper::requires_new(b, &S::place);
        SAME(S::go(jumper::transaction(a, [&](Transaction& tx, int n) -> Task<int> {
            int const mine = co_await Later::place(tx, n);
            co_return mine + co_await apart(n);
        }), 1), 20);
    }
    SAME(a.all(), "1 BEGIN; 1 ROLLBACK; 2 BEGIN; 2 insert 1; 2 COMMIT");
    SAME(b.all(), "1 BEGIN; 1 insert 1; 1 COMMIT");
}

// One decorated function takes part in the transaction of another.
void taking_part() {
    Shop db;
    fresh(db);
    auto const stock = jumper::transaction(db, &Plain::place);
    auto const order = jumper::transaction(db, [&](Transaction& tx, int n) {
        tx.run("order");
        return stock(tx, n);
    });
    SAME(Plain::go(order, 3), 30);
    SAME(db.all(), "1 BEGIN; 1 order; 1 insert 3; 1 COMMIT");

    // The inner one fails, and the outer one goes on all the same (TX-03).
    then = [](Transaction&, int) { throw std::runtime_error("no stock"); };
    auto const careless = jumper::transaction(db, [&](Transaction& tx, int n) {
        try {
            return stock(tx, n);
        } catch (std::runtime_error const&) {
            return 0;
        }
    });
    SAME(kind_of([&] { Plain::go(careless, 4); }), Kind::rolled_back);
    auto const decide = jumper::transaction(db, &Plain::decide);
    auto const ignores = jumper::transaction(db, [&](Transaction& tx, int n) { return decide(tx, n) ? 1 : 0; });
    SAME(kind_of([&] { Plain::go(ignores, -4); }), Kind::rolled_back);
    SAME(db.saved.size(), 2u);
}
void taking_part_later() {
    Shop db;
    fresh(db);
    auto const stock = jumper::transaction(db, &Later::place);
    auto const order = jumper::transaction(db, [&](Transaction& tx, int n) -> Task<int> {
        co_await tx.run_later("order");
        co_return co_await stock(tx, n);
    });
    SAME(Later::go(order, 3), 30);
    SAME(db.all(), "1 BEGIN; 1 order; 1 insert 3; 1 COMMIT");
    then = [](Transaction&, int) { throw std::runtime_error("no stock"); };
    auto const careless = jumper::transaction(db, [&](Transaction& tx, int n) -> Task<int> {
        try {
            co_return co_await stock(tx, n);
        } catch (std::runtime_error const&) {
        }
        co_return 0;
    });
    SAME(kind_of([&] { Later::go(careless, 4); }), Kind::rolled_back);
    auto const decide = jumper::transaction(db, &Later::decide);
    auto const ignores = jumper::transaction(db, [&](Transaction& tx, int n) -> Task<int> {
        auto const result = co_await decide(tx, n);
        co_return result ? 1 : 0;
    });
    SAME(kind_of([&] { Later::go(ignores, -4); }), Kind::rolled_back);
    SAME(db.saved.size(), 2u);
}

// The compiler cannot see these: the function captured the handle, or uses none. The first call is refused, without any failure needed.
void hidden_nesting() {
    Shop db;
    fresh(db);
    int ran = 0;
    auto const captured = jumper::transaction(db, [&](Transaction& tx, int n) {
        return jumper::retry(policy(), [&](int m) {
            ++ran;
            tx.run("insert");
            return m;
        })(n);
    });
    SAME(kind_of([&] { Plain::go(captured, 1); }), Kind::retry_in_transaction);
    SAME(ran, 0);
    SAME(db.all(), "1 BEGIN; 1 ROLLBACK");

    auto const stock = jumper::transaction(db, &Plain::place);
    auto const forgot = jumper::transaction(db, [&](Transaction&, int n) { return stock(n); }); // forgot to pass the handle
    SAME(kind_of([&] { Plain::go(forgot, 1); }), Kind::second_transaction);
    SAME(db.saved.size(), 0u);

    db.log.clear();
    auto const audit = jumper::requires_new(db, [](Transaction& tx) { tx.run("audit"); });
    auto const audited = jumper::transaction(db, [&](Transaction& tx, int n) {
        audit();
        return Plain::place(tx, n);
    });
    then = [](Transaction&, int) { throw std::runtime_error("no"); };
    try {
        Plain::go(audited, 1);
    } catch (std::runtime_error const&) {
    }
    SAME(db.all(), "3 BEGIN; 4 BEGIN; 4 audit; 4 COMMIT; 3 insert 1; 3 ROLLBACK");
    SAME(db.saved.count("audit"), 1u);

    // After its end, the request has no transaction open.
    then = nullptr;
    auto const place = jumper::retry(policy(), jumper::transaction(db, &Plain::place));
    SAME(Plain::go([&](int n) { return place(n) + place(n); }, 2), 40);
}
void hidden_nesting_later() {
    Shop db;
    fresh(db);
    int ran = 0;
    auto const captured = jumper::transaction(db, [&](Transaction& tx, int n) -> Task<int> {
        auto const again = jumper::retry(policy(), [&](int m) -> Task<int> {
            ++ran;
            co_await tx.run_later("insert");
            co_return m;
        });
        co_return co_await again(n);
    });
    SAME(kind_of([&] { Later::go(captured, 1); }), Kind::retry_in_transaction);
    SAME(ran, 0);
    SAME(db.all(), "1 BEGIN; 1 ROLLBACK");
    auto const stock = jumper::transaction(db, &Later::place);
    auto const forgot = jumper::transaction(db, [&](Transaction&, int n) -> Task<int> { co_return co_await stock(n); });
    SAME(kind_of([&] { Later::go(forgot, 1); }), Kind::second_transaction);
}

// Two awaiting requests on one thread. One has a transaction open while the other retries, and neither sees the other's.
void two_requests() {
    Shop db;
    fresh(db);
    auto const slow = jumper::transaction(db, [&](Transaction& tx, int n) -> Task<int> {
        for (int i = 0; i < 20; ++i) co_await jumper::Pause{5ms};
        CHECK(jumper::here().open == &tx);
        co_await tx.run_later("slow");
        co_return n;
    });
    db.failures = {3, {"insert 2", Kind::deadlock}};
    auto const quick = jumper::retry(policy(4), jumper::transaction(db, &Later::place));
    int done = 0;
    auto use = [&](auto const& f, int n) -> Task<> {
        done += co_await f(n);
        CHECK(jumper::here().open == nullptr);
    };
    jumper::Loop loop{clock_};
    loop.start(use(slow, 1));
    loop.start(use(quick, 2));
    loop.run();
    SAME(done, 21);

    // A task that ran for another request, and never paused. Its caller goes on for its own.
    auto nested = [&]() -> Task<> {
        Transaction tx{db};
        jumper::Request const inner{&tx, {}, &clock_};
        auto look = [&]() -> Task<> {
            CHECK(jumper::here().open == &tx);
            co_return;
        };
        auto task = look();
        co_await std::move(task).under(inner);
        CHECK(jumper::here().open == nullptr);
    };
    loop.wait(nested());
    SAME(db.saved.size(), 2u);
}

template <class S> void when_a_retry_stops() {
    fresh(*shop);
    Shop db;
    shop = &db;
    auto p = policy(6);
    p.multiplier = 2;
    p.max_delay = 300ms;
    auto const place = jumper::retry(p, jumper::transaction(db, &S::place));
    db.failures = {5, {"insert 1", Kind::deadlock}};
    SAME(S::go(place, 1), 10);
    SAME(pauses(), "50 100 200 300 300 ");

    // Jitter goes both ways, but never below the first delay or above the longest.
    p.jitter = 40ms;
    for (auto [chance, expected] : {std::pair{0.0, "50 60 160 260 260 "}, {1.0, "90 140 240 300 300 "}}) {
        fresh(db);
        clock_.chance = chance;
        db.failures = {5, {"insert 1", Kind::deadlock}};
        S::go(jumper::retry(p, jumper::transaction(db, &S::place)), 1);
        SAME(pauses(), expected);
    }

    // The deadline cannot fit the third attempt (RES-02). The failure arrives at once, and not after a useless wait.
    fresh(db);
    Plain::deadline = clock_.time + 140ms;
    db.failures = {5, {"insert 1", Kind::deadlock}};
    SAME(kind_of([&] { S::go(place, 1); }), Kind::deadlock);
    SAME(pauses(), "50 ");
    SAME(calls, 2);

    // A returned failure counts like a thrown one.
    fresh(db);
    jumper::RetryPolicy slow{.attempts = 3, .delay = 1ms, .jitter = 0ms, .on = {Kind::timeout}};
    CHECK(S::go(jumper::retry(slow, &S::look), -1).failure()->kind() == Kind::timeout);
    SAME(calls, 3);
    calls = 0;
    CHECK(S::go(jumper::retry(policy(), &S::look), -1).failure()->kind() == Kind::timeout);
    SAME(calls, 1);
}

struct Refusal : std::runtime_error { using std::runtime_error::runtime_error; };
void what_a_retry_covers() {
    fresh(*shop);
    jumper::RetryPolicy own{.attempts = 3, .delay = 1ms, .jitter = 0ms, .on = {jumper::thrown<Refusal>("Refusal"), Kind::deadlock}};
    int n = 0;
    auto count = [&](auto thrower) {
        n = 0;
        try {
            Plain::go(jumper::retry(own, [&](int) { ++n; thrower(); }), 0);
        } catch (std::exception const&) {
        }
        return n;
    };
    SAME(count([] { throw Refusal("x"); }), 3);
    SAME(count([] { throw std::runtime_error("x"); }), 1);
    SAME(count([] { throw Failure(Kind::deadlock, "x"); }), 3);
    own.on = {jumper::thrown<std::exception>("everything")};
    SAME(count([] { throw std::runtime_error("x"); }), 3);
    SAME(count([] { throw Failure(Kind::cancelled, "x"); }), 1); // a request that must stop does not try again
    SAME(count([] { throw Failure(Kind::outcome_unknown, "x"); }), 1);

    auto refused = [](jumper::RetryPolicy p) {
        try {
            (void)jumper::retry(p, [](int i) { return i; });
        } catch (std::invalid_argument const&) {
            return true;
        }
        return false;
    };
    CHECK(!refused(policy(1)));
    CHECK(refused(policy(0)));
    CHECK(refused({.attempts = 2, .delay = -1ms, .jitter = 0ms, .on = {Kind::timeout}}));
    CHECK(refused({.attempts = 2, .delay = 1ms, .jitter = -1ms, .on = {Kind::timeout}}));
    CHECK(refused({.attempts = 2, .delay = 1ms, .jitter = 0ms, .on = {Kind::cancelled}}));
    CHECK(refused({.attempts = 2, .delay = 1ms, .jitter = 0ms, .on = {Kind::timeout, Kind::retry_in_transaction}}));
    CHECK(refused({.attempts = 2, .delay = 2ms, .jitter = 0ms, .on = {Kind::timeout}, .max_delay = 1ms}));

    // Every attempt gets the same arguments, also when the function takes them by value.
    std::string seen;
    auto take = [&](std::string name, std::vector<int> const& more) {
        seen += name + std::to_string(more.size());
        std::string gone = std::move(name);
        if (seen.size() < 9) throw Failure(Kind::deadlock, "x");
    };
    jumper::retry(own = policy(), take)("ab", std::vector<int>(5));
    SAME(seen, "ab5ab5ab5");
}

template <class S> void caching() {
    Shop db;
    fresh(db);
    jumper::Cache<int, int> prices{"prices"};
    auto const price = jumper::cached(prices, &S::load);
    SAME(S::go(price, 4) + S::go(price, 4), 80);
    SAME(calls, 1);
    SAME(S::go(price, 5), 50);
    SAME(calls, 2);
    prices.forget(4);
    SAME(S::go(price, 4), 40);
    SAME(calls, 3);

    // A failure is never kept, thrown or returned.
    calls = 0;
    SAME(kind_of([&] { S::go(price, -1); }), Kind::timeout);
    SAME(kind_of([&] { S::go(price, -1); }), Kind::timeout);
    auto const look = jumper::cached(prices, &S::look);
    CHECK(!S::go(look, -1));
    CHECK(!S::go(look, -1));
    SAME(calls, 4);
    CHECK(S::go(look, 6).value() == 60);
    CHECK(S::go(look, 6).value() == 60);
    SAME(calls, 5);

    // Around a transaction: a hit starts none.
    auto const read = jumper::retry(policy(), jumper::cached(prices, jumper::transaction(db, &S::place)));
    db.failures = {{"insert 9", Kind::deadlock}};
    SAME(S::go(read, 9) + S::go(read, 9), 180);
    SAME(db.sessions, 2);
}

void cache_in_a_transaction() {
    Shop db;
    fresh(db);
    // The loader reads through a captured handle. The transaction is undone, so its value must not stay behind.
    jumper::Cache<int, int> prices{"prices"};
    auto const work = jumper::transaction(db, [&](Transaction& tx, int n) -> int {
        int const v = jumper::cached(prices, [&](int m) { return Plain::place(tx, m); })(n);
        throw Failure(Kind::duplicate, std::to_string(v));
    });
    SAME(kind_of([&] { Plain::go(work, 3); }), Kind::duplicate);
    CHECK(!prices.find(3));

    // A value from before is welcome inside a transaction.
    prices.put(4, 44);
    auto const price = jumper::cached(prices, &Plain::load);
    SAME(Plain::go(jumper::transaction(db, [&](Transaction&, int n) { return price(n); }), 4), 44);

    // This one starts a transaction on a miss, so it is refused on a hit too. Otherwise it would fail only when the cache is cold.
    auto const reads = jumper::cached(prices, jumper::transaction(db, &Plain::place));
    auto const retries = jumper::cached(prices, jumper::retry(policy(), &Plain::load));
    SAME(Plain::go(reads, 4), 44);
    SAME(kind_of([&] { Plain::go(jumper::transaction(db, [&](Transaction&, int n) { return reads(n); }), 4); }), Kind::second_transaction);
    SAME(kind_of([&] { Plain::go(jumper::transaction(db, [&](Transaction&, int n) { return retries(n); }), 4); }), Kind::second_transaction);
    auto const apart = jumper::cached(prices, jumper::requires_new(db, &Plain::place));
    SAME(Plain::go(jumper::transaction(db, [&](Transaction&, int n) { return apart(n); }), 4), 44);

    // A key from several arguments.
    jumper::Cache<std::string, int> names{"names"};
    auto const both = jumper::cached(names, [](std::string const& a, int b) { return a + "/" + std::to_string(b); },
        [&](std::string const& a, int b) { ++calls; return static_cast<int>(a.size()) + b; });
    calls = 0;
    SAME(both("ab", 1) + both("ab", 1) + both("a", 2), 9);
    SAME(calls, 2);
}

void cache_in_a_transaction_later() {
    Shop db;
    fresh(db);
    jumper::Cache<int, int> prices{"prices"};
    auto const work = jumper::transaction(db, [&](Transaction& tx, int n) -> Task<int> {
        auto const price = jumper::cached(prices, [&](int m) -> Task<int> { co_return co_await Later::place(tx, m); });
        int const v = co_await price(n);
        if (v == 30) throw Failure(Kind::duplicate, "undo it");
        co_return v;
    });
    SAME(kind_of([&] { Later::go(work, 3); }), Kind::duplicate);
    CHECK(!prices.find(3));

    prices.put(4, 44);
    auto const inside = [&](auto const& f) {
        return jumper::transaction(db, [&](Transaction&, int n) -> Task<int> { co_return co_await f(n); });
    };
    SAME(Later::go(inside(jumper::cached(prices, &Later::load)), 4), 44);
    SAME(kind_of([&] { Later::go(inside(jumper::cached(prices, jumper::transaction(db, &Later::place))), 4); }), Kind::second_transaction);
    auto const apart = jumper::cached(prices, jumper::requires_new(db, &Later::place));
    SAME(Later::go(inside(apart), 4), 44);
    SAME(Later::go(inside(apart), 5), 50);
    SAME(db.saved.count("insert 5"), 1u);
}

// The order is saved, and only then the cache fails. The call must not fail, or a retry would save the order again.
struct Fragile {
    int n;
    explicit Fragile(int i) : n(i) {}
    Fragile(Fragile const&) { throw std::runtime_error("no room"); }
    Fragile(Fragile&& other) noexcept : n(other.n) {}
    Fragile& operator=(Fragile&&) = default;
};
void a_cache_that_cannot_keep() {
    Shop db;
    fresh(db);
    jumper::Cache<int, Fragile> cache{"fragile"};
    auto p = policy();
    p.on = {jumper::thrown<std::runtime_error>("anything")};
    auto const place = jumper::retry(p, jumper::cached(cache, jumper::transaction(db, [](Transaction& tx, int n) {
        tx.run("insert");
        return Fragile{n};
    })));
    SAME(Plain::go([&](int n) { return place(n).n; }, 3), 3);
    SAME(db.saved.size(), 1u);
    auto const later = jumper::retry(p, jumper::cached(cache, jumper::transaction(db, [](Transaction& tx, int n) -> Task<Fragile> {
        co_await tx.run_later("insert");
        co_return Fragile{n};
    })));
    SAME(Later::go([&](int n) -> Task<int> { co_return (co_await later(n)).n; }, 4), 4);
    SAME(db.saved.size(), 2u);
}

// A class of the user keeps plain signatures, and returns a task from a function that is not itself a coroutine: the wrapper is a temporary.
struct Orders {
    Shop& db;
    int place(int n) const {
        return jumper::retry(policy(), jumper::transaction(db, [&](Transaction& tx) { return Plain::place(tx, n); }))();
    }
    JUMPER_CORO_WRAPPER Task<int> place_later(int n) const {
        return jumper::retry(policy(), jumper::transaction(db, &Later::place))(n);
    }
};
void how_a_user_writes_it() {
    Shop db;
    fresh(db);
    Orders const orders{db};
    db.failures = {{"insert 1", Kind::deadlock}, {"insert 2", Kind::deadlock}};
    SAME(Plain::go([&](int n) { return orders.place(n); }, 1), 10);
    SAME(Later::go([&](int n) -> Task<int> { co_return co_await orders.place_later(n); }, 2), 20);
    SAME(db.saved.size(), 2u);

    // It fits in any holder of a function, so a route or a class member can keep it.
    std::function<int(int)> const held = jumper::retry(policy(), jumper::transaction(db, &Plain::place));
    SAME(held(5), 50);
    int row = 1;
    Plain::go(jumper::transaction(db, [&](Transaction&) -> int& { return row; })) = 6; // a reference stays one
    SAME(row, 6);

    jumper::Cache<int, int> prices{"prices"};
    std::string all;
    for (auto& layer : jumper::retry(policy(), jumper::cached(prices, jumper::transaction(db, &Plain::place))).layers()) all += layer + " > ";
    SAME(all, "retry: 3 attempts, 50 ms +/- 0 ms, on serialization deadlock lost_connection > cache prices > transaction > function > ");

    // Many threads share one decorated function.
    jumper::Cache<int, int> shared{"shared"};
    std::atomic<int> sum = 0;
    auto const load = jumper::retry(policy(), jumper::cached(shared, [](int n) { return n; }));
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; ++t)
        threads.emplace_back([&] {
            for (int i = 0; i < 1000; ++i) sum += load(i % 10);
        });
    for (auto& t : threads) t.join();
    SAME(sum.load(), 18000);
}

} // namespace

int main() {
    right_nesting<Plain>();
    right_nesting<Later>();
    ends_of_a_transaction<Plain>();
    ends_of_a_transaction<Later>();
    lost_commit<Plain>();
    lost_commit<Later>();
    cut_off();
    two_databases<Plain>();
    two_databases<Later>();
    taking_part();
    taking_part_later();
    hidden_nesting();
    hidden_nesting_later();
    two_requests();
    when_a_retry_stops<Plain>();
    when_a_retry_stops<Later>();
    what_a_retry_covers();
    caching<Plain>();
    caching<Later>();
    cache_in_a_transaction();
    cache_in_a_transaction_later();
    a_cache_that_cannot_keep();
    how_a_user_writes_it();
    std::printf("%d checks, %d wrong\n", checks, wrong);
    return wrong ? 1 : 0;
}
