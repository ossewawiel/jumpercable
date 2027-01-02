// The pool of connections, and one statement on its way through it. For the library's own sources only.
//
// How it works:
//   - Each connection lives on one event loop. Every function of its session runs there, and what `sql_connection` holds is
//     touched there alone, except the few fields that the lock of the pool guards.
//   - A statement runs in work of the pool, on the loop of its connection. The caller waits beside it for `ended`. So a
//     caller that goes away leaves the statement to the pool, which asks the database to give it up.
//   - A connection goes back into the list only from that work, when the statement has ended there, and the request to give
//     it up too.
#pragma once

#include "result.hpp"
#include "statement.hpp"

#include "async/src/engine.hpp"
#include "base/src/context_state.hpp"

#include <jumper/base/describe.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace jumper::detail {

struct hikari_settings {
    int maximum_pool_size = 10;
    std::chrono::milliseconds connection_timeout{30000};
};
struct datasource_settings {
    std::string url, username, password;
    hikari_settings hikari;
    std::size_t max_answer_size = std::size_t{10} << 20;
    SqlAddress address() const; // What a driver gets.
};
constexpr auto describe(type<hikari_settings>) {
    return fields(field<&hikari_settings::maximum_pool_size>("The most connections that are open at one time.", at_least(1), at_most(10000)),
                  field<&hikari_settings::connection_timeout>("How long a call waits for a connection.", at_least(std::chrono::milliseconds{250})));
}
constexpr auto describe(type<datasource_settings>) {
    return fields(field<&datasource_settings::url>("Where the database is: postgresql://localhost:5432/shop", required, not_blank),
                  field<&datasource_settings::username>("Who logs in."), field<&datasource_settings::password>("The password. Set it from the environment.", secret),
                  field<&datasource_settings::hikari>("The pool of connections."),
                  field<&datasource_settings::max_answer_size>("The most that the answer to one statement may hold, as the driver counts it.", bytes, at_least(1024)));
}
// What the library fixes. A test of the pool has shorter ones.
struct sql_pool_times {
    std::chrono::milliseconds answer{5000};    // For a database that was asked to give a statement up, or to put a session back.
    std::chrono::milliseconds unused{600000};  // A connection that nobody used for so long is closed.
    std::chrono::milliseconds reserve{1000};   // Of the time for the stop: for what must be cut off.
};

struct sql_connection;
struct sql_held;

// One statement in flight. The caller and the work of the pool share it.
struct sql_job {
    std::string text;
    std::vector<SqlValue> values;
    std::shared_ptr<sql_held> held;    // Set: on a kept connection. Null: of a client, which gives the connection back.
    std::atomic<bool> unwanted{false}; // The caller is gone, or its limit is over.

    // Only the loop of the connection touches these.
    bool in_flight = false;
    std::optional<Completion<bool>> given_up; // Set: `give_up` was called. It carries what that gave.

    std::stop_source cut_off; // Ends the call of the driver without the database.

    // What the caller gets, once `ended` is complete.
    std::shared_ptr<sql_result> result = std::make_shared<sql_result>();
    std::exception_ptr thrown;
    bool gone = false;      // The connection was found dead, and nothing was sent.
    bool not_sent = false;  // The statement was unwanted before it was sent.
    bool left_open = false; // It left a transaction open, which the pool undid.
    Completion<> ended;
};

struct sql_connection {
    explicit sql_connection(loop& mine) : home(mine) {}
    loop& home;
    std::unique_ptr<SqlSession> session;
    // Of a kept connection. The work of the pool writes them only while the caller waits.
    SqlAnswer::After after = SqlAnswer::After::idle;
    bool wants_rollback = false;
    // The lock of the pool guards these.
    std::shared_ptr<sql_job> job; // The one that runs.
    std::chrono::steady_clock::time_point since;
};

// Somebody who waits for a connection. The lock of the pool guards the first two.
struct sql_waiter {
    sql_connection* got = nullptr;
    std::exception_ptr failed;
    Completion<> served;
};

struct sql_held {
    sql_held(sql_pool& of, sql_connection& mine) : pool(of), connection(mine) {}
    sql_pool& pool;
    sql_connection& connection;
    std::atomic<bool> busy{false}, given_back{false};
};

struct sql_pool {
    using clock = std::chrono::steady_clock;
    using moment = std::optional<clock::time_point>; // Nothing: no limit.
    sql_pool(const datasource_settings& wanted, EventLoops& loops, SqlDriver& driver, Logs& logs, sql_pool_times fixed = {});
    ~sql_pool();
    void start();
    void stop(std::chrono::milliseconds limit);

    const datasource_settings settings;
    const sql_pool_times times;
    EventLoops& loops;
    loops_state& engine;
    SqlDriver& driver;
    const SqlDialect dialect;
    Logger& log;

    // A connection for the caller. Whether it still stands is asked when something runs on it. It throws the codes of a
    // call that found none.
    Task<sql_connection*> take(moment until);
    // The same, for a caller that keeps it: the connection was looked at.
    Task<sql_connection*> take_to_keep();
    // Runs the job on the connection, in work of the pool, and waits until it has ended. From `begun` on, that work gives
    // the connection back. A call that was cancelled before it began never sets it.
    Task<> run(std::shared_ptr<sql_job> job, sql_connection& on, moment until, bool& begun);
    void release(sql_connection& one);            // Clean: for the next caller.
    void give_back(sql_connection& one) noexcept; // Of a kept connection. It does not wait.
    void check_that_it_runs() const;
    Error found_none(clock::time_point began);

    struct numbers {
        std::size_t open = 0, in_use = 0, opening = 0, waiting = 0;
    };
    numbers look();

private:
    sql_connection* take_now(std::shared_ptr<sql_waiter>& waiter);
    void open_more(loop& home); // Under the lock.
    Task<> open_one();
    Task<> serve(std::shared_ptr<sql_job> job, sql_connection& on);
    Task<> look_at(std::shared_ptr<sql_job> job, sql_connection& on);
    Task<> end_early(std::shared_ptr<sql_job> job, sql_connection& on);
    Task<> put_back(std::shared_ptr<sql_job> last, sql_connection& one);
    Task<> close(sql_connection& one);
    Task<> close_unused();
    Task<SqlAnswer> within(std::function<Task<SqlAnswer>()> call); // Of `times.answer`. `lost` when it took longer, or threw.
    void drop(sql_connection& one);               // On its own loop. The object is gone after it.
    void close_all();
    numbers count() const; // Under the lock.

    std::mutex mutex_;
    std::condition_variable fewer_run_;
    std::vector<std::unique_ptr<sql_connection>> all_;
    std::vector<sql_connection*> idle_; // The last one used is at the end.
    std::deque<std::shared_ptr<sql_waiter>> waiting_;
    std::size_t opening_ = 0, statements_ = 0;
    std::optional<SqlFailure> last_failure_; // Of the last attempt to open one.
    std::atomic<bool> running_{false};
    TaskScope work_; // The last member: its tasks use the others.
};

} // namespace jumper::detail
