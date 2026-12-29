#include <jumper/decorators.hpp>

#include <algorithm>

namespace jumper {

// Every statement goes through one of these two. Until its answer is there, the connection is busy, also when nobody waits for it any more. A task
// that was given up runs no handler, and it can live longer than the transaction. So the state is set before the wait, and never by a destructor.
void Transaction::say(std::string_view statement) {
    if (waiting_) refuse_busy();
    waiting_ = true;
    try {
        session_->run(statement);
    } catch (Failure const& failure) {
        waiting_ = !failure.answered();
        throw;
    }
    waiting_ = false;
}
Task<> Transaction::say_later(std::string_view statement) {
    if (waiting_) refuse_busy();
    waiting_ = true;
    try {
        co_await session_->run_later(statement);
    } catch (Failure const& failure) {
        waiting_ = !failure.answered();
        throw;
    }
    waiting_ = false;
}
void Transaction::refuse_busy() {
    throw Failure(Kind::other, "JUMPER-TX-0005: an earlier statement of this transaction has no answer yet. A transaction runs one statement at a time, and "
                               "after a timeout or a lost connection nothing more can run in it.");
}

// A failed statement makes the whole transaction useless, also when the function swallows the exception. PostgreSQL then answers a COMMIT with
// a rollback, and without an error. So the handle remembers it.
void Transaction::run(std::string_view statement) {
    try {
        say(statement);
    } catch (...) {
        only_undo_ = true;
        throw;
    }
}
Task<> Transaction::run_later(std::string_view statement) {
    try {
        co_await say_later(statement);
    } catch (...) {
        only_undo_ = true;
        throw;
    }
}

Transaction::~Transaction() {
    if (open_) session_->broken(); // a destructor cannot wait for a rollback (TL-14)
}
// Open from the moment that BEGIN leaves. When its answer never comes, nobody knows the state of the connection.
void Transaction::begin() {
    open_ = true;
    say("BEGIN");
}
Task<> Transaction::begin_later() {
    open_ = true;
    co_await say_later("BEGIN");
}

bool Transaction::can_commit() const noexcept { return !only_undo_ && !waiting_ && unfinished_ == 0; }
void Transaction::refuse_commit() {
    throw Failure(Kind::rolled_back, "JUMPER-TX-0002: nothing was saved. Something inside this transaction failed or did not finish, so it was undone and not committed.");
}
// Called while the failure of a COMMIT is handled. Only an answer of the database is sure. Every other failure can hide a commit that happened.
// A retry could do the work twice, so it must not look like an ordinary failure.
void Transaction::commit_failed() {
    if (!waiting_) {
        open_ = false; // the database refused, and has undone the work
        throw;
    }
    std::string why = "an unknown exception";
    try {
        throw;
    } catch (std::exception const& failure) {
        why = failure.what();
    } catch (...) {
    }
    throw Failure(Kind::outcome_unknown, "JUMPER-TX-0003: the commit got no answer, so nobody knows whether it happened: " + why);
}
void Transaction::commit() {
    if (!can_commit()) {
        undo();
        refuse_commit();
    }
    try {
        say("COMMIT");
    } catch (...) {
        commit_failed();
    }
    open_ = false;
}
Task<> Transaction::commit_later() {
    if (!can_commit()) {
        co_await undo_later();
        refuse_commit();
    }
    try {
        co_await say_later("COMMIT");
    } catch (...) {
        commit_failed();
    }
    open_ = false;
}
// On a busy connection the ROLLBACK is refused as well.
void Transaction::undo() noexcept {
    if (!open_) return;
    try {
        say("ROLLBACK");
        open_ = false;
    } catch (...) { // the first failure matters more, and the destructor drops the connection
    }
}
Task<> Transaction::undo_later() {
    if (!open_) co_return;
    try {
        co_await say_later("ROLLBACK");
        open_ = false;
    } catch (...) {
    }
}

void detail::check(RetryPolicy const& policy) {
    if (policy.attempts.value < 1) throw std::invalid_argument("a retry policy needs at least 1 attempt");
    if (policy.delay.value < Duration{} || policy.jitter.value < Duration{} || policy.max_delay < policy.delay.value || policy.multiplier < 1)
        throw std::invalid_argument("a retry policy cannot have a negative delay or jitter, a max_delay below its delay, or a multiplier below 1");
    for (auto& covered : policy.on.all)
        if (!covered.is && (covered.kind == Kind::cancelled || covered.kind == Kind::retry_in_transaction || covered.kind == Kind::second_transaction ||
                               covered.kind == Kind::other_database))
            throw std::invalid_argument(std::string("a retry cannot cover ") + name(covered.kind) + ": another attempt never helps");
}

std::string detail::words(RetryPolicy const& policy) {
    auto ms = [](Duration d) { return std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(d).count()) + " ms"; };
    std::string text = "retry: " + std::to_string(policy.attempts.value) + " attempts, " + ms(policy.delay.value) + " +/- " + ms(policy.jitter.value) + ", on";
    for (auto& covered : policy.on.all) text += " " + (covered.is ? covered.name : std::string(name(covered.kind)));
    return text;
}

std::optional<Duration> detail::Attempts::after(Failure const* failure) {
    if (!failure) return {};
    bool const covered = std::ranges::any_of(policy_.on.all, [&](Covered const& c) { return !c.is && c.kind == failure->kind(); });
    return covered ? next() : std::nullopt;
}
std::optional<Duration> detail::Attempts::after(std::exception_ptr const& error) {
    try {
        std::rethrow_exception(error);
    } catch (Failure const& failure) {
        return after(&failure);
    } catch (...) {
    }
    bool const covered = std::ranges::any_of(policy_.on.all, [&](Covered const& c) { return c.is && c.is(error); });
    return covered ? next() : std::nullopt;
}
std::optional<Duration> detail::Attempts::next() {
    if (++done_ >= policy_.attempts.value) return {};
    auto& clock = *here().clock;
    auto const least = std::max(policy_.delay.value, delay_ - policy_.jitter.value);
    auto const most = std::min(policy_.max_delay, delay_ + policy_.jitter.value);
    auto const pause = least + std::chrono::duration_cast<Duration>((most - least) * clock.random());
    using Exact = std::chrono::duration<double, Duration::period>; // so that a large multiplier cannot overflow
    delay_ = std::chrono::duration_cast<Duration>(std::min<Exact>(policy_.max_delay, Exact(delay_) * policy_.multiplier));
    if (here().deadline && clock.now() + pause >= *here().deadline) return {}; // RES-02
    return pause;
}

} // namespace jumper
