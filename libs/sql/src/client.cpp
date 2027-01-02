#include "pool.hpp"

#include "base/src/fields.hpp"
#include "base/src/text.hpp"

#include <jumper/ops/ops.hpp>

#include <utility>

namespace jumper {
namespace detail {
namespace {

using After = SqlAnswer::After;
using Kind = SqlFailure::Kind;

[[noreturn]] void misused(const char* why, const std::string& reason, std::string fix) {
    throw sql_fault(codes::connection_misused, reason, {{"why", why, {}}}, std::move(fix));
}

struct told {
    Code code;
    const char* reason;
};
told tell(Kind kind) {
    switch (kind) {
    case Kind::duplicate_key: return {codes::duplicate_key, "a value that must be the only one is there already"};
    case Kind::broken_reference: return {codes::broken_reference, "a row points to a row that is not there, or others point to a row that is removed"};
    case Kind::broken_constraint: return {codes::broken_constraint, "a rule of the table is broken"};
    case Kind::deadlock: return {codes::deadlock, "the database ended this work, because it and another waited for each other"};
    case Kind::serialization_failure: return {codes::serialization_failure, "the database could not run this work as if it ran alone"};
    case Kind::timeout: return {codes::statement_timeout, "the database gave a statement up"};
    case Kind::lost_connection:
    case Kind::cannot_connect: return {codes::lost_connection, "the connection to the database broke"};
    case Kind::statement_refused: return {codes::statement_refused, "the database does not take a statement"};
    case Kind::value_refused: return {codes::value_refused, "the database cannot take a value"};
    case Kind::answer_too_large: return {codes::answer_too_large, "the answer to a statement is larger than jumper.datasource.max-answer-size"};
    case Kind::other: break;
    }
    return {codes::database_failed, "the database reports a failure"};
}
[[noreturn]] void failed(const sql_pool& pool, const SqlFailure& failure, const std::optional<std::chrono::nanoseconds>& limit) {
    const told what = tell(failure.kind);
    std::vector<Fault::Detail> details;
    const auto add = [&details](const char* name, const std::string& value) {
        if (!value.empty()) details.push_back({name, value, {}});
    };
    add("sqlstate", failure.sqlstate);
    add("vendor_code", failure.vendor_code);
    add("constraint", failure.constraint);
    add("said", failure.said);
    add("answered", failure.answered ? "yes" : "no");
    if (limit && failure.kind == Kind::timeout) add("limit", duration_text(*limit));
    std::string fix = failure.fix;
    if (failure.kind == Kind::answer_too_large) {
        add("limit", std::to_string(pool.settings.max_answer_size));
        if (fix.empty()) fix = "write `limit` in the statement, or raise jumper.datasource.max-answer-size";
    }
    throw sql_fault(what.code, what.reason + (failure.said.empty() ? std::string(".") : ": " + failure.said), std::move(details), std::move(fix));
}

// What a kept connection does not take, before anything is sent.
void check_held(const sql_held& held, std::string_view word) {
    const sql_connection& on = held.connection;
    if (on.after == After::lost) misused("lost", "a statement on a kept connection that broke earlier.", "take a new connection");
    if (on.wants_rollback && word != "rollback")
        misused("failed_transaction", "a statement on a connection whose transaction has failed. It takes only `rollback`.", "send `rollback`, or give the connection back");
}

// The check `db`: one round trip. The time limit of a check gives the statement up.
class database_check final : public HealthCheck {
public:
    explicit database_check(SqlClient& db) : db_(db) {}
    std::string_view name() const noexcept override { return "db"; }
    Health check() override {
        db_.sql("select 1").update();
        return Health::up();
    }

private:
    SqlClient& db_;
};

// A connection that this call holds, until the pool has its statement. A cancellation can come in between: awaiting a task
// is a wait too.
struct not_begun {
    sql_pool& pool;
    sql_connection& on;
    sql_held* held; // Null: the connection is borrowed for one statement.
    bool begun = false;
    not_begun(sql_pool& of, sql_connection& mine, sql_held* kept) : pool(of), on(mine), held(kept) {}
    not_begun(const not_begun&) = delete;
    not_begun& operator=(const not_begun&) = delete;
    ~not_begun() {
        if (begun) return;
        if (held != nullptr) held->busy = false;
        else pool.release(on);
    }
};

} // namespace

Task<std::shared_ptr<const sql_result>> sql_run_later(sql_call call) {
    const std::shared_ptr<sql_held> held = call.held;
    if (call.pool == nullptr && !held) misused("given_back", "a statement on a jumper::SqlConnection that was moved from.", "use the connection that it was moved to");
    sql_pool& pool = held ? held->pool : *call.pool;
    pool.check_that_it_runs();
    if (held && held->given_back) misused("given_back", "a statement that outlived its connection.", "keep the connection for as long as its statements");

    const std::string word = sql_first_word(pool.dialect, call.text.text());
    if (!held && word == "set")
        misused("session_setting", "a statement of the client begins with `set`. It would change a connection that others use.", "keep a connection: jumper::SqlConnection one = db.connection();");
    sql_sent sent = sql_compose(pool.dialect, call);
    const sql_pool::clock::time_point began = sql_pool::clock::now();
    sql_pool::moment until;
    std::optional<std::chrono::nanoseconds> limit;
    if (call.has_limit) {
        limit = call.limit;
        if (call.limit < sql_pool::clock::time_point::max() - began) until = began + std::chrono::ceil<sql_pool::clock::duration>(call.limit);
    }

    std::shared_ptr<sql_job> job;
    if (held) {
        if (held->busy.exchange(true)) misused("busy", "a second statement on a kept connection, while the first has not ended.", "await the first, or keep two connections");
        not_begun mine(pool, held->connection, held.get());
        check_held(*held, word);
        Context::current().check();
        job = std::make_shared<sql_job>();
        job->held = held;
        job->text = std::move(sent.text);
        job->values = std::move(sent.values);
        co_await pool.run(job, held->connection, until, mine.begun);
        if (job->gone) failed(pool, sql_failure(Kind::lost_connection, false, "the other side had closed it"), {});
    } else {
        // A connection that was closed while nobody used it costs the caller nothing: nothing was sent, and there are others.
        do {
            sql_connection& on = *co_await pool.take(until);
            not_begun mine(pool, on, nullptr);
            job = std::make_shared<sql_job>();
            job->text = sent.text;
            job->values = sent.values;
            co_await pool.run(job, on, until, mine.begun);
        } while (job->gone);
    }
    if (job->not_sent) throw pool.found_none(began);
    if (job->thrown) std::rethrow_exception(std::move(job->thrown));
    if (job->result->answer.failure) failed(pool, *job->result->answer.failure, limit);
    if (job->left_open)
        misused("transaction_left_open", "a statement of the client opened a transaction, and the pool undid it.", "keep a connection: jumper::SqlConnection one = db.connection();");
    co_return std::shared_ptr<const sql_result>(std::move(job->result));
}

std::shared_ptr<const sql_result> sql_run(const sql_call& call) {
    if (call.pool == nullptr && !call.held) misused("given_back", "a statement on a jumper::SqlConnection that was moved from.", "use the connection that it was moved to");
    return (call.held ? call.held->pool : *call.pool).loops.wait(sql_run_later(call));
}

namespace {
Task<std::shared_ptr<sql_held>> keep_one(sql_pool& pool) {
    sql_connection* const one = co_await pool.take_to_keep();
    co_return std::make_shared<sql_held>(pool, *one);
}
} // namespace
std::shared_ptr<sql_held> sql_take(sql_pool& pool) { return pool.loops.wait(keep_one(pool)); }
void sql_give_back(sql_held& held) noexcept {
    if (!held.given_back.exchange(true)) held.pool.give_back(held.connection);
}

void sql_parts(StarterRegistry& starter) {
    starter.settings<datasource_settings>("jumper.datasource");
    starter.add<sql_pool>(deps<datasource_settings, EventLoops, SqlDriver, Logs>{}).phase(Phase::resources).on_start(&sql_pool::start).on_stop(&sql_pool::stop);
    starter.add<SqlClient>(deps<sql_pool>{});
    starter.add<AwaitingSqlClient>(deps<sql_pool>{});
    starter.add<database_check>(deps<SqlClient>{}).as<HealthCheck>().when(jumper::starter("ops"), property("management.health.db.enabled").or_unset());
}

} // namespace detail

Task<AwaitingSqlConnection> AwaitingSqlClient::connection() const {
    return [](detail::sql_pool& pool) -> Task<AwaitingSqlConnection> { co_return AwaitingSqlConnection{co_await detail::keep_one(pool)}; }(*state_);
}

} // namespace jumper
