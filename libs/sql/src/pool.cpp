#include "pool.hpp"

#include "base/src/fields.hpp"
#include "base/src/text.hpp"

#include <algorithm>
#include <latch>
#include <utility>

namespace jumper::detail {
namespace {

using After = SqlAnswer::After;
using std::chrono::milliseconds;

SqlFailure failure_from(const std::exception_ptr& thrown, std::string otherwise) {
    SqlFailure made = sql_failure(SqlFailure::Kind::cannot_connect, false, {}, "connect");
    try {
        std::rethrow_exception(thrown);
    } catch (const DeadlineExceeded&) {
        made.said = std::move(otherwise);
    } catch (const std::exception& failed) {
        made.said = failed.what();
    } catch (...) { made.said = "the attempt was given up"; }
    return made;
}
// Masks the password in what a driver or a server said about a connection that could not be opened (DATA-03). It finds the
// exact letters alone: no part of them, no other spelling, and nothing in the failure of a statement.
void take_out(std::string& text, const std::string& hidden) {
    if (hidden.empty()) return;
    for (std::size_t at = 0; (at = text.find(hidden, at)) != std::string::npos; at += 6) text.replace(at, hidden.size(), "******");
}

} // namespace

sql_pool::sql_pool(const datasource_settings& wanted, EventLoops& all, SqlDriver& behind, Logs& logs, sql_pool_times fixed)
    : settings(wanted), times(fixed), loops(all), engine(all.state()), driver(behind), dialect(behind.dialect()), log(logs.logger("jumper.sql")), work_(all) {
    if (dialect.marker != SqlDialect::Marker::dollar_number || dialect.backslash_escapes || dialect.backtick_names || dialect.hash_comments ||
        dialect.dash_comment_needs_space || dialect.code_in_comments)
        not_in_the_slice("a database whose statements are not written as PostgreSQL writes them");
}
sql_pool::~sql_pool() {
    work_.stop(milliseconds::zero());
    close_all();
}

// ---- The start and the stop.

void sql_pool::start() {
    SqlAddress address{settings.url, settings.username, settings.password};
    if (address.url.starts_with("jdbc:")) address.url.erase(0, 5);
    if (std::vector<Fault> faults = driver.check(address); !faults.empty())
        throw Error(codes::datasource_refused, "no connection can be made from the settings under jumper.datasource.", std::move(faults));
    running_ = true;
    {
        const std::lock_guard lock(mutex_);
        ++opening_;
    }
    loops.wait(open_one());
    {
        const std::lock_guard lock(mutex_);
        if (!all_.empty()) {
            static_cast<void>(start_in(work_, close_unused(), engine.pick()));
            return;
        }
        running_ = false;
    }
    throw found_none(clock::now());
}

void sql_pool::stop(milliseconds limit) {
    const auto over = clock::now() + limit;
    std::deque<std::shared_ptr<sql_waiter>> waiting;
    {
        const std::lock_guard lock(mutex_);
        running_ = false;
        waiting.swap(waiting_);
        for (const auto& one : waiting) {
            try {
                check_that_it_runs();
            } catch (...) { one->failed = std::current_exception(); } // One for each, because a caller may change what it catches.
        }
    }
    for (const auto& one : waiting) one->served.complete();
    const auto wait_until = [&](clock::time_point until) {
        std::unique_lock lock(mutex_);
        return fewer_run_.wait_until(lock, until, [this] { return statements_ == 0; });
    };
    const auto each_that_runs = [&](const auto& what) {
        const std::lock_guard lock(mutex_);
        for (const auto& one : all_)
            if (one->job) what(one->job, *one);
    };
    if (!wait_until(over - times.reserve)) {
        log.warn("the stop ended statements that still ran {statements}", look().in_use);
        each_that_runs([this](const std::shared_ptr<sql_job>& job, sql_connection& on) {
            job->unwanted = true;
            static_cast<void>(start_in(work_, end_early(job, on), on.home));
        });
        if (!wait_until(over - times.reserve / 2)) {
            each_that_runs([](const std::shared_ptr<sql_job>& job, sql_connection&) { ask_to_stop(job->cut_off); });
            static_cast<void>(wait_until(over - times.reserve / 4));
        }
    }
    work_.stop(milliseconds::zero());
    close_all();
}

void sql_pool::close_all() {
    std::vector<std::unique_ptr<sql_connection>> all;
    {
        const std::lock_guard lock(mutex_);
        idle_.clear();
        for (auto& one : all_)
            if (one->session) all.push_back(std::make_unique<sql_connection>(one->home)), all.back()->session = std::move(one->session);
        // The objects stay: somebody may still hold a kept connection, and give it back later.
    }
    std::latch closed(static_cast<std::ptrdiff_t>(all.size()));
    for (auto& one : all)
        asio::post(one->home.io, [&one, &closed] {
            one->session.reset();
            closed.count_down();
        });
    closed.wait();
}

void sql_pool::check_that_it_runs() const {
    if (running_) return;
    throw sql_fault(codes::connection_misused, "a statement before the pool of connections has started, or after it has stopped.", {{"why", "not_running", {}}},
                    "send it from a start function of a component, or later");
}

// ---- The connections.

Task<> sql_pool::open_one() {
    SqlOpened opened;
    try {
        SqlAddress address{settings.url, settings.username, settings.password};
        if (address.url.starts_with("jdbc:")) address.url.erase(0, 5);
        opened = co_await with_timeout(settings.hikari.connection_timeout, driver.open(std::move(address)));
    } catch (...) { opened.failure = failure_from(std::current_exception(), "no answer within " + duration_text(settings.hikari.connection_timeout)); }
    if (opened.session) {
        auto made = std::make_unique<sql_connection>(*this_loop());
        made->session = std::move(opened.session);
        sql_connection& one = *made;
        {
            const std::lock_guard lock(mutex_);
            --opening_;
            last_failure_.reset();
            all_.push_back(std::move(made));
        }
        release(one);
        co_return;
    }
    if (!opened.failure) opened.failure = sql_failure(SqlFailure::Kind::cannot_connect, false, "the driver gave neither a connection nor a failure", "connect");
    take_out(opened.failure->said, settings.password);
    take_out(opened.failure->fix, settings.password);
    log.warn("no connection to the database could be opened {stage} {said}", opened.failure->stage, opened.failure->said);
    std::deque<std::shared_ptr<sql_waiter>> ended;
    {
        const std::lock_guard lock(mutex_);
        --opening_;
        last_failure_ = std::move(opened.failure);
        if (all_.empty()) ended.swap(waiting_); // Nobody has a connection that could come back to them.
    }
    if (ended.empty()) co_return;
    const Error failed = found_none(clock::now());
    for (const auto& one : ended) {
        std::exception_ptr own = std::make_exception_ptr(failed); // One for each, because a caller may change what it catches.
        {
            const std::lock_guard lock(mutex_);
            one->failed = std::move(own);
        }
        one->served.complete();
    }
}

void sql_pool::open_more(loop& home) {
    if (!running_ || opening_ >= waiting_.size() || all_.size() + opening_ >= static_cast<std::size_t>(settings.hikari.maximum_pool_size)) return;
    if (start_in(work_, open_one(), home)) ++opening_;
}

void sql_pool::release(sql_connection& one) {
    std::shared_ptr<sql_waiter> next;
    {
        const std::lock_guard lock(mutex_);
        one.since = clock::now();
        if (waiting_.empty()) {
            idle_.push_back(&one);
            return;
        }
        next = std::move(waiting_.front());
        waiting_.pop_front();
        next->got = &one;
    }
    next->served.complete();
}

void sql_pool::drop(sql_connection& one) {
    one.session.reset();
    const std::lock_guard lock(mutex_);
    loop& home = one.home;
    std::erase_if(all_, [&one](const auto& other) { return other.get() == &one; });
    open_more(home); // For somebody who waits, in its place.
}
Task<> sql_pool::close(sql_connection& one) {
    drop(one);
    co_return;
}

Task<> sql_pool::close_unused() {
    for (;;) {
        co_await sleep_for(std::max<milliseconds>(times.unused / 10, milliseconds{1}));
        const std::lock_guard lock(mutex_);
        const auto old = clock::now() - times.unused;
        std::erase_if(idle_, [&](sql_connection* one) { return one->since < old && start_in(work_, close(*one), one->home); });
    }
}

sql_connection* sql_pool::take_now(std::shared_ptr<sql_waiter>& waiter) {
    const std::lock_guard lock(mutex_);
    check_that_it_runs();
    loop* here = this_loop();
    if (here && here->engine != &engine) here = nullptr; // Of another application, which may end before this one.
    if (!idle_.empty()) {
        // One of this loop, because the answer then needs no second thread. The last one used comes first.
        auto found = std::find_if(idle_.rbegin(), idle_.rend(), [here](const sql_connection* one) { return &one->home == here; });
        if (found == idle_.rend()) found = idle_.rbegin();
        sql_connection* const one = *found;
        idle_.erase(std::next(found).base());
        return one;
    }
    waiter = std::make_shared<sql_waiter>();
    waiting_.push_back(waiter);
    open_more(here ? *here : engine.pick());
    return nullptr;
}

Task<sql_connection*> sql_pool::take(moment until) {
    Context::current().check(); // Work that has no time left sends nothing.
    std::shared_ptr<sql_waiter> waiter;
    if (sql_connection* const now = take_now(waiter)) co_return now;
    const auto began = clock::now(), own = began + settings.hikari.connection_timeout;
    std::exception_ptr failed;
    const auto leave = [&]() -> sql_connection* { // What comes after this, nobody reads.
        const std::lock_guard lock(mutex_);
        std::erase(waiting_, waiter);
        failed = std::move(waiter->failed);
        return waiter->got;
    };
    try {
        static_cast<void>(co_await first(waiter->served.wait(), sleep_for((until ? std::min(*until, own) : own) - began)));
    } catch (...) {
        if (sql_connection* const got = leave()) release(*got); // It came at the same moment.
        throw;
    }
    if (sql_connection* const got = leave()) co_return got;
    if (failed) std::rethrow_exception(std::move(failed));
    throw found_none(began);
}

Task<sql_connection*> sql_pool::take_to_keep() {
    for (;;) {
        sql_connection& one = *co_await take({});
        const auto job = std::make_shared<sql_job>();
        if (!start_in(work_, look_at(job, one), one.home)) check_that_it_runs();
        try {
            co_await job->ended.wait();
        } catch (...) {
            if (job->unwanted.exchange(true) && !job->gone) release(one); // `look_at` had ended before: nobody else gives it back.
            throw;
        }
        if (!job->gone) co_return &one;
    }
}
Task<> sql_pool::look_at(std::shared_ptr<sql_job> job, sql_connection& on) {
    job->gone = !on.session->usable();
    if (job->gone) drop(on);
    if (job->unwanted.exchange(true) && !job->gone) release(on); // The caller went away before.
    job->ended.complete();
    co_return;
}

void sql_pool::give_back(sql_connection& one) noexcept {
    try {
        std::shared_ptr<sql_job> last;
        {
            const std::lock_guard lock(mutex_);
            last = one.job;
        }
        // False after the stop, which has closed the connection.
        static_cast<void>(start_in(work_, put_back(std::move(last), one), one.home));
    } catch (...) { log.error("a kept connection could not be given back {why}", "no memory"); }
}
Task<> sql_pool::put_back(std::shared_ptr<sql_job> last, sql_connection& one) {
    if (last) co_await last->ended.wait(); // Its caller was cancelled, and the database still works on it.
    if (one.after != After::lost && one.session->usable()) {
        SqlAnswer answer;
        answer.after = one.after;
        if (answer.after != After::idle) answer = co_await within([&one] { return one.session->run("rollback", {}); });
        if (!answer.failure && answer.after == After::idle) answer = co_await within([&one] { return one.session->reset(); });
        if (!answer.failure && answer.after == After::idle) {
            one.after = After::idle;
            one.wants_rollback = false;
            release(one);
            co_return;
        }
    }
    drop(one);
}

Task<SqlAnswer> sql_pool::within(std::function<Task<SqlAnswer>()> call) {
    try {
        co_return co_await with_timeout(times.answer, call());
    } catch (...) {} // Too late, cancelled, or a driver that throws: the connection is of no more use.
    co_return SqlAnswer{};
}

// ---- One statement.

Task<> sql_pool::run(std::shared_ptr<sql_job> job, sql_connection& on, moment until, bool& begun) {
    begun = true;
    loop& home = on.home; // `on` may be gone as soon as the job has ended.
    const auto end_now = [&] {
        job->unwanted = true;
        static_cast<void>(start_in(work_, end_early(job, on), home));
    };
    {
        const std::lock_guard lock(mutex_);
        check_that_it_runs(); // Under the lock: the stop waits for every statement that is counted here, and none comes after it.
        on.job = job;
        ++statements_;
    }
    if (!start_in(work_, serve(job, on), home)) {
        const std::lock_guard lock(mutex_);
        on.job.reset();
        --statements_;
        check_that_it_runs();
    }
    try {
        if (until && co_await first(job->ended.wait(), sleep_for(*until - clock::now())) == 1) end_now();
        co_await job->ended.wait();
    } catch (...) {
        end_now();
        throw;
    }
}

Task<> sql_pool::serve(std::shared_ptr<sql_job> job, sql_connection& on) {
    SqlAnswer& answer = job->result->answer;
    const After before = on.after;
    After after = before;
    if (!on.session->usable()) {
        job->gone = true;
        after = After::lost;
    } else if (job->unwanted) job->not_sent = true;
    else {
        job->in_flight = true;
        try {
            Task<SqlAnswer> call = on.session->run(std::move(job->text), std::move(job->values));
            auto own = std::make_shared<context_state>();
            own->stop = job->cut_off.get_token();
            run_under(call.promise(), Context(std::move(own)));
            answer = co_await std::move(call);
        } catch (...) {
            answer = {};
            if (job->cut_off.stop_requested() && is_cancelled(std::current_exception()))
                answer.failure = sql_failure(SqlFailure::Kind::timeout, false, "the database did not answer when it was asked to give the statement up");
            else job->thrown = std::current_exception();
        }
        job->in_flight = false;
        after = answer.after;
        if (job->given_up) {
            // Until the database has taken the request, it may hit the next statement.
            bool taken = false;
            try {
                taken = co_await job->given_up->wait();
            } catch (...) {} // The pool stops.
            if (!taken || job->cut_off.stop_requested()) after = After::lost;
        }
        if (!job->held && after != After::idle && after != After::lost) {
            job->left_open = !answer.failure;
            const SqlAnswer undone = co_await within([&on] { return on.session->run("rollback", {}); });
            after = undone.failure ? After::lost : undone.after;
        }
    }
    {
        const std::lock_guard lock(mutex_);
        on.job.reset();
        --statements_;
        fewer_run_.notify_all();
    }
    if (job->held) {
        on.after = after;
        // A failure that ended the transaction holds until a plain `rollback`: one to a savepoint fails then, and changes nothing.
        if (answer.failure) on.wants_rollback = after == After::failed_transaction || (after == After::idle && (before != After::idle || on.wants_rollback));
        else if (!job->not_sent) on.wants_rollback = after == After::failed_transaction;
        job->held->busy = false;
    } else if (after == After::idle) release(on);
    else drop(on);
    job->ended.complete();
}

Task<> sql_pool::end_early(std::shared_ptr<sql_job> job, sql_connection& on) {
    if (!job->in_flight || job->given_up) co_return; // It has ended, or somebody asked before. `on` may be gone.
    job->given_up.emplace();
    const auto over = clock::now() + times.answer;
    bool taken = false;
    try {
        taken = co_await with_timeout(times.answer, on.session->give_up());
    } catch (...) {} // Not taken.
    job->given_up->complete(taken);
    if (taken && job->in_flight) taken = co_await first(job->ended.wait(), sleep_for(over - clock::now())) == 0;
    if (!taken) ask_to_stop(job->cut_off);
}

// ---- What a caller is told.

sql_pool::numbers sql_pool::count() const { return {all_.size(), all_.size() - idle_.size(), opening_, waiting_.size()}; }
sql_pool::numbers sql_pool::look() {
    const std::lock_guard lock(mutex_);
    return count();
}

Error sql_pool::found_none(clock::time_point began) {
    const std::lock_guard lock(mutex_);
    const numbers now = count();
    if (now.open == 0) {
        std::vector<Fault::Detail> details{{"url", settings.url, {}}};
        std::string reason = "no connection to the database could be opened", fix;
        if (last_failure_) {
            details.push_back({"stage", last_failure_->stage, {}});
            details.push_back({"said", last_failure_->said, {}});
            if (!last_failure_->sqlstate.empty()) details.push_back({"sqlstate", last_failure_->sqlstate, {}});
            reason += ": " + last_failure_->said;
            fix = last_failure_->fix;
        } else reason += " in time.";
        return sql_fault(codes::cannot_connect, reason, std::move(details), std::move(fix));
    }
    const std::string limit = std::to_string(settings.hikari.maximum_pool_size), waited = duration_text(std::chrono::floor<milliseconds>(clock::now() - began));
    const std::string reason = "no connection of the pool came free within " + waited + ": " + std::to_string(now.in_use) + " of " + std::to_string(now.open) +
                               " open connections are in use, and the pool may open " + limit + ".";
    return sql_fault(codes::no_free_connection, reason,
                     {{"size", std::to_string(now.open), {}},
                      {"in_use", std::to_string(now.in_use), {}},
                      {"opening", std::to_string(now.opening), {}},
                      {"waiting", std::to_string(now.waiting), {}},
                      {"waited", waited, {}},
                      {"limit", limit, {}}},
                     "raise jumper.datasource.hikari.maximum-pool-size, or keep a connection for a shorter time");
}

} // namespace jumper::detail
