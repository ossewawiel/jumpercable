#include <jumper/task.hpp>

#include <random>
#include <thread>

namespace jumper {

char const* name(Kind kind) noexcept {
    switch (kind) {
    case Kind::other: return "other";
    case Kind::serialization: return "serialization";
    case Kind::deadlock: return "deadlock";
    case Kind::lost_connection: return "lost_connection";
    case Kind::timeout: return "timeout";
    case Kind::duplicate: return "duplicate";
    case Kind::cancelled: return "cancelled";
    case Kind::rolled_back: return "rolled_back";
    case Kind::outcome_unknown: return "outcome_unknown";
    case Kind::retry_in_transaction: return "retry_in_transaction";
    case Kind::second_transaction: return "second_transaction";
    case Kind::other_database: return "other_database";
    }
    return "?";
}

Moment Clock::now() { return std::chrono::steady_clock::now(); }
void Clock::sleep(Duration time) { std::this_thread::sleep_for(time); }
double Clock::random() {
    thread_local std::minstd_rand source{std::random_device{}()};
    return std::uniform_real_distribution<>{0, 1}(source);
}
Clock& Clock::real() {
    static Clock clock;
    return clock;
}

namespace {
thread_local Request const* current = nullptr;
thread_local Loop* running = nullptr;
} // namespace

Request const& here() noexcept {
    static Request const nobody;
    return current ? *current : nobody;
}
Request const* detail::enter(Request const* request) noexcept { return std::exchange(current, request); }

void detail::refuse_retry() {
    throw Failure(Kind::retry_in_transaction,
        "JUMPER-RES-0004: a retry was called while this request has a transaction open. After a failure the transaction can only be "
        "undone, so a second attempt inside it cannot work. Put the retry outside: retry(policy, transaction(db, function)).");
}
void detail::refuse_transaction() {
    throw Failure(Kind::second_transaction,
        "JUMPER-TX-0001: a transaction was started while this request has one open. To take part in the open one, pass it as the first "
        "argument. To work apart from it, or in another database, use requires_new(db, function).");
}
void detail::refuse_database() {
    throw Failure(Kind::other_database,
        "JUMPER-TX-0004: this function belongs to another database than the transaction that it was given. Two databases never share one "
        "transaction. Use requires_new(db, function), and expect that one can be saved without the other.");
}

void Loop::start(Task<> task, Request request) {
    request.clock = &clock_;
    auto& [kept, mine] = tasks_.emplace_back(request, std::move(task));
    mine.frame_.promise().request = &kept;
    mine.frame_.promise().then = std::noop_coroutine();
    waiting_.emplace(clock_.now(), Waiting{mine.frame_, &kept});
}
void Loop::later(std::coroutine_handle<> what, Request const* request, Duration time) {
    running->waiting_.emplace(running->clock_.now() + time, Waiting{what, request});
}
void Loop::run() {
    auto* before = std::exchange(running, this);
    auto* outside = detail::enter(nullptr);
    while (!waiting_.empty()) {
        auto next = waiting_.extract(waiting_.begin());
        if (auto now = clock_.now(); next.key() > now) clock_.sleep(next.key() - now);
        detail::enter(next.mapped().request);
        next.mapped().what.resume();
        detail::enter(nullptr);
    }
    tasks_.clear();
    detail::enter(outside);
    running = before;
}

} // namespace jumper
