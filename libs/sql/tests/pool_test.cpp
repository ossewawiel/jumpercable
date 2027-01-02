// The pool and the clients, over a database that the test plays itself. It checks the promises of <jumper/sql/driver.hpp>
// on every call: one loop for one session, one call at a time, `give_up` only while a call is in flight.
#include "sql/src/pool.hpp"

#include "check.hpp"
#include "log/src/logs_state.hpp"

#include <jumper/app/app.hpp>
#include <jumper/async/async.hpp>
#include <jumper/sql/driver.hpp>
#include <jumper/sql/sql.hpp>

#include <algorithm>
#include <atomic>
#include <functional>
#include <mutex>
#include <thread>

using namespace jumper;
using namespace std::chrono_literals;
namespace inner = jumper::detail;

namespace {

using After = SqlAnswer::After;
using Kind = SqlFailure::Kind;
const std::string password = "s3cret-pass";

struct fake_driver final : SqlDriver {
    // What the test changes.
    std::atomic<bool> refuses{false};   // A new connection fails.
    std::atomic<bool> refuses_late{false}; // The same, after 1 ms.
    std::atomic<bool> hangs{false};     // A new connection gets no answer.
    std::atomic<bool> takes_no_request{false}; // `give_up` gives false.
    std::atomic<bool> gives_up_slowly{false};
    std::atomic<bool> reset_hangs{false};
    std::atomic<bool> all_are_dead{false};
    std::atomic<bool> throws_at_once{false}; // `run` and `reset` throw before they give a task.
    std::atomic<bool> throws_after_begin{false}; // The same, from the end of the next `begin` on.
    // What it saw.
    std::atomic<int> opened{0}, open_now{0}, most_open{0}, resets{0}, asked_to_give_up{0}, broken_promises{0};
    std::atomic<std::size_t> largest_answer{0};
    std::mutex mutex;
    std::vector<std::string> sent;

    std::string_view name() const noexcept override { return "fake"; }
    SqlDialect dialect() const noexcept override { return {.marker = SqlDialect::Marker::dollar_number}; }
    std::vector<Fault> check(const SqlAddress& address) const override {
        if (address.url == "fake://here") return {};
        return {{codes::datasource_refused, "this driver does not read the address.", {}, {}, {{"key", "jumper.datasource.url", {}}, {"driver", "fake", {}}, {"why", "form", {}}}}};
    }
    Task<SqlOpened> open(SqlAddress address) override;
    void promise(bool holds) { broken_promises += holds ? 0 : 1; }
    std::size_t times(std::string_view text) {
        const std::lock_guard lock(mutex);
        return static_cast<std::size_t>(std::count(sent.begin(), sent.end(), text));
    }
};

struct fake_session final : SqlSession {
    explicit fake_session(fake_driver& of) : driver(of), thread(std::this_thread::get_id()) {
        ++driver.opened;
        const int now = ++driver.open_now;
        if (now > driver.most_open) driver.most_open = now;
    }
    ~fake_session() override {
        here();
        --driver.open_now;
    }
    void here() const { driver.promise(std::this_thread::get_id() == thread); }
    static SqlAnswer failed(Kind kind, After after, bool answered = true) {
        SqlAnswer answer;
        answer.failure = inner::sql_failure(kind, answered, "the fake says no");
        if (answered) answer.failure->sqlstate = "XX001";
        answer.after = after;
        return answer;
    }
    Task<SqlAnswer> run(std::string text, std::vector<SqlValue> values) override {
        if (driver.throws_at_once) throw std::runtime_error("a driver that throws at once");
        return runs(std::move(text), std::move(values));
    }
    Task<SqlAnswer> runs(std::string text, std::vector<SqlValue> values) {
        here();
        driver.promise(!in_flight && !lost);
        in_flight = true;
        struct end {
            bool& flag;
            ~end() { flag = false; }
        } at_the_end{in_flight};
        given_up = Completion<>{};
        {
            const std::lock_guard lock(driver.mutex);
            driver.sent.push_back(text);
        }
        co_await sleep_for(0ns);
        if (failed_state && text != "rollback") driver.promise(false); // The pool lets nothing else through.
        if (text == "begin") {
            open = true;
            if (driver.throws_after_begin) driver.throws_at_once = true;
        }
        if (text == "commit" || text == "rollback") open = failed_state = false;
        if (text == "commit badly") {
            open = false;
            co_return failed(Kind::broken_constraint, After::idle);
        }
        if (text == "rollback to savepoint a" && !open) co_return failed(Kind::other, After::idle);
        if (text == "break") {
            lost = true;
            co_return failed(Kind::lost_connection, After::lost, false);
        }
        if (text == "too much") {
            lost = true;
            co_return failed(Kind::answer_too_large, After::lost, false);
        }
        if (text == "throw") throw std::runtime_error("a driver that throws");
        if (text == "fail") {
            failed_state = open;
            co_return failed(Kind::duplicate_key, open ? After::failed_transaction : After::idle);
        }
        if (text == "soon") co_await sleep_for(50ms);
        if (text == "wait" || text == "hang") { // `wait` ends when it is given up. `hang` ends for nobody.
            if (text == "wait") co_await given_up.wait();
            else co_await sleep_for(1h);
            failed_state = open;
            co_return failed(Kind::timeout, open ? After::failed_transaction : After::idle);
        }
        SqlAnswer answer;
        answer.columns = {{.name = "n", .type = "int8", .kind = SqlValue::Kind::integer, .width = 8}};
        answer.rows = {{values.empty() ? SqlValue{} : values.front()}};
        answer.affected = 1;
        answer.after = open ? After::in_transaction : After::idle;
        co_return answer;
    }
    Task<bool> give_up() override {
        here();
        driver.promise(in_flight);
        ++driver.asked_to_give_up;
        if (driver.takes_no_request) {
            if (driver.gives_up_slowly) co_await sleep_for(100ms);
            co_return false;
        }
        given_up.complete();
        if (driver.gives_up_slowly) co_await sleep_for(100ms); // The statement has ended long before.
        co_return true;
    }
    Task<SqlAnswer> reset() override {
        if (driver.throws_at_once) throw std::runtime_error("a driver that throws at once");
        return resets();
    }
    Task<SqlAnswer> resets() {
        here();
        driver.promise(!in_flight && !open);
        ++driver.resets;
        if (driver.reset_hangs) co_await sleep_for(1h);
        SqlAnswer answer;
        answer.after = After::idle;
        co_return answer;
    }
    bool usable() noexcept override {
        here();
        driver.promise(!in_flight);
        return !driver.all_are_dead && !lost;
    }
    fake_driver& driver;
    const std::thread::id thread;
    bool in_flight = false, open = false, failed_state = false, lost = false;
    Completion<> given_up;
};
Task<SqlOpened> fake_driver::open(SqlAddress address) {
    promise(address.password == password && address.url == "fake://here");
    largest_answer = address.max_answer_size;
    if (hangs) co_await sleep_for(1h);
    if (refuses_late) co_await sleep_for(1ms);
    if (refuses || refuses_late) co_return SqlOpened{nullptr, inner::sql_failure(Kind::cannot_connect, false, "no login with " + address.password, "login")};
    co_await sleep_for(1ms);
    all_are_dead = false;
    co_return SqlOpened{std::make_unique<fake_session>(*this), std::nullopt};
}

// The component: the test keeps the driver itself, and looks at it after the application is gone.
struct borrowed_driver final : SqlDriver {
    static inline fake_driver* from = nullptr;
    std::string_view name() const noexcept override { return from->name(); }
    SqlDialect dialect() const noexcept override { return from->dialect(); }
    std::vector<Fault> check(const SqlAddress& address) const override { return from->check(address); }
    Task<SqlOpened> open(SqlAddress address) override { return from->open(std::move(address)); }
};
constexpr Starter fake{"fake", [](StarterRegistry& starter) { starter.add<borrowed_driver>().as<SqlDriver>(); }};

// The real pool, which does not wait as long as the real one.
struct quick_pool final : inner::sql_pool {
    static inline std::chrono::milliseconds unused = 1min;
    static inline Logs* own = nullptr; // Of a test that reads the lines.
    quick_pool(const inner::datasource_settings& wanted, EventLoops& all, SqlDriver& behind, Logs& logs) : sql_pool(wanted, all, behind, own ? *own : logs, {200ms, unused, 400ms}) {}
};
constexpr Starter quick_sql{"sql", [](StarterRegistry& starter) {
                                starter.settings<inner::datasource_settings>("jumper.datasource");
                                starter.add<quick_pool>(deps<inner::datasource_settings, EventLoops, SqlDriver, Logs>{})
                                    .as<inner::sql_pool>()
                                    .phase(Phase::resources)
                                    .on_start(&inner::sql_pool::start)
                                    .on_stop(&inner::sql_pool::stop);
                                starter.add<SqlClient>(deps<inner::sql_pool>{});
                                starter.add<AwaitingSqlClient>(deps<inner::sql_pool>{});
                            }};

using settings = std::initializer_list<std::pair<std::string_view, std::string_view>>;
struct program {
    explicit program(settings more = {}, const Starter& sql = quick_sql, bool starts = true)
        : app(Config::of({{"logging.level.root", "off"},
                          {"jumper.async.loops", "2"},
                          {"jumper.stop.timeout", "2s"},
                          {"jumper.datasource.url", "jdbc:fake://here"},
                          {"jumper.datasource.password", password},
                          {"jumper.datasource.hikari.maximum-pool-size", "2"},
                          {"jumper.datasource.hikari.connection-timeout", "300ms"}})
                  .with(more),
              starters::async, sql, fake) {
        borrowed_driver::from = &driver;
        if (starts) app.start();
    }
    ~program() {
        app.stop();
        CHECK_EQ(driver.open_now.load(), 0);
        CHECK_EQ(driver.broken_promises.load(), 0);
    }
    SqlClient& db() { return app.component<SqlClient>(); }
    AwaitingSqlClient& waiting_db() { return app.component<AwaitingSqlClient>(); }
    EventLoops& loops() { return app.component<EventLoops>(); }
    inner::sql_pool::numbers numbers() { return app.component<inner::sql_pool>().look(); }
    fake_driver driver;
    Application app;
};
bool soon(const std::function<bool()>& holds) {
    for (int at = 0; at < 5000 && !holds(); ++at) std::this_thread::sleep_for(1ms);
    return holds();
}
std::string detail(const Error* error, const char* name) {
    if (error == nullptr || error->faults().empty()) return "(nothing)";
    const auto* found = error->faults().front().detail(name);
    return std::string(error->code().text()) + " " + (found ? found->value : "(absent)");
}
template <class F> std::string why(F&& call, const char* name = "why") {
    try {
        call();
    } catch (const Error& failed) { return detail(&failed, name); }
    return "(no failure)";
}

void a_statement() {
    program one;
    CHECK_EQ(one.db().sql("select :n").param("n", 42).query<long long>().single(), 42);
    CHECK_EQ(one.db().sql("update").update(), 1);
    CHECK_EQ(one.loops().wait(one.waiting_db().sql("select :n").param("n", 43).query<long long>().single()), 43);
    CHECK_EQ(one.driver.opened.load(), 1); // One connection serves all three.
    CHECK_EQ(why([&] { one.db().sql("fail").update(); }, "answered"), "JUMPER-SQL-0005 yes");
    CHECK_EQ(why([&] { one.db().sql("fail").update(); }, "sqlstate"), "JUMPER-SQL-0005 XX001");
}
void the_client_keeps_its_connection_clean() {
    program one;
    CHECK_EQ(why([&] { one.db().sql(" /* a */ SET role x").update(); }), "JUMPER-SQL-0004 session_setting");
    CHECK_EQ(one.driver.sent.size(), 0u);
    CHECK_EQ(why([&] { one.db().sql("begin").update(); }), "JUMPER-SQL-0004 transaction_left_open");
    CHECK_EQ(one.driver.times("rollback"), 1u);
    CHECK_EQ(one.db().sql("select 1").update(), 1);
    CHECK_EQ(one.driver.opened.load(), 1);
}
void a_connection_that_breaks() {
    program one;
    CHECK_EQ(why([&] { one.db().sql("break").update(); }, "answered"), "JUMPER-SQL-0011 no");
    CHECK_EQ(one.numbers().open, 0u); // Nobody else gets it.
    CHECK_EQ(one.db().sql("select 1").update(), 1);
    CHECK_EQ(one.driver.opened.load(), 2);
    CHECK_THROWS(std::runtime_error, one.db().sql("throw").update());
    CHECK_EQ(one.numbers().open, 0u);
    CHECK_EQ(one.db().sql("select 1").update(), 1);
    one.driver.all_are_dead = true; // The other side closed it while it was idle. The caller does not notice.
    CHECK_EQ(one.db().sql("select 1").update(), 1);
    CHECK_EQ(one.driver.opened.load(), 4);
}
void a_pool_that_is_empty() {
    program one;
    const SqlConnection first = one.db().connection(), second = one.db().connection();
    const auto began = std::chrono::steady_clock::now();
    const auto error = CHECK_THROWS(Error, one.db().sql("select 1").update());
    CHECK(std::chrono::steady_clock::now() - began >= 300ms);
    CHECK_EQ(detail(error.get(), "size"), "JUMPER-SQL-0012 2");
    CHECK_EQ(detail(error.get(), "in_use"), "JUMPER-SQL-0012 2");
    CHECK_EQ(detail(error.get(), "limit"), "JUMPER-SQL-0012 2");
    CHECK(error && error->reason().find("2 of 2") != std::string::npos);
    CHECK_EQ(one.numbers().waiting, 0u);
    // The limit of the statement counts for the wait too.
    CHECK_EQ(why([&] { one.db().sql("select 1").timeout(20ms).update(); }, "limit"), "JUMPER-SQL-0012 2");
    CHECK_EQ(one.driver.sent.size(), 0u);
}
void those_who_wait_get_what_comes_back() {
    program one({{"jumper.datasource.hikari.connection-timeout", "10s"}});
    std::atomic<int> done = 0;
    std::vector<std::jthread> callers;
    for (int at = 0; at < 8; ++at)
        callers.emplace_back([&] {
            for (int turn = 0; turn < 5; ++turn) done += static_cast<int>(one.db().sql("soon").update());
        });
    callers.clear();
    CHECK_EQ(done.load(), 40);
    CHECK_EQ(one.driver.most_open.load(), 2);
    CHECK_EQ(one.numbers().in_use, 0u);
}
void a_caller_that_leaves_the_queue() {
    program one({{"jumper.datasource.hikari.connection-timeout", "10s"}});
    {
        const SqlConnection first = one.db().connection(), second = one.db().connection();
        CHECK_THROWS(DeadlineExceeded, one.loops().wait(with_timeout(30ms, one.waiting_db().sql("select 1").update())));
        CHECK_EQ(one.numbers().waiting, 0u);
    }
    CHECK(soon([&] { return one.numbers().in_use == 0; }));
    CHECK_EQ(one.driver.times("select 1"), 0u);
}
void a_transaction() {
    program one;
    {
        SqlConnection kept = one.db().connection();
        kept.sql("begin").update();
        kept.sql("select 1").update();
        kept.sql("commit").update();
    }
    CHECK(soon([&] { return one.driver.resets == 1 && one.numbers().in_use == 0; }));
    CHECK_EQ(one.driver.times("rollback"), 0u);
    {
        SqlConnection kept = one.db().connection();
        kept.sql("begin").update();
    } // Left open: undone, and then put back.
    CHECK(soon([&] { return one.driver.resets == 2 && one.numbers().in_use == 0; }));
    CHECK_EQ(one.driver.times("rollback"), 1u);
    CHECK_EQ(one.driver.opened.load(), 1);
}
void a_transaction_that_failed() {
    program one;
    SqlConnection kept = one.db().connection();
    kept.sql("begin").update();
    CHECK_EQ(why([&] { kept.sql("fail").update(); }, "answered"), "JUMPER-SQL-0005 yes");
    for (const Sql& refused : {Sql{"commit"}, Sql{"select 1"}, Sql{"end"}, Sql{"abort"}}) CHECK_EQ(why([&] { kept.sql(refused).update(); }), "JUMPER-SQL-0004 failed_transaction");
    CHECK_EQ(one.driver.times("commit"), 0u);
    kept.sql("rollback").update();
    CHECK_EQ(kept.sql("select 1").update(), 1);
    kept.sql("begin").update();
    CHECK_EQ(why([&] { kept.sql("commit badly").update(); }, "answered"), "JUMPER-SQL-0007 yes");
    CHECK_EQ(why([&] { kept.sql("begin").update(); }), "JUMPER-SQL-0004 failed_transaction"); // The database has ended it, and the caller must have seen that.
    // A rollback to a savepoint fails too, because no transaction is open. It is not the rollback that the caller owes.
    CHECK_EQ(why([&] { kept.sql("rollback to savepoint a").update(); }, "answered"), "JUMPER-SQL-0014 yes");
    CHECK_EQ(why([&] { kept.sql("begin").update(); }), "JUMPER-SQL-0004 failed_transaction");
    kept.sql("rollback").update();
    kept.sql("begin").update();
}
void a_kept_connection_that_breaks() {
    program one;
    {
        SqlConnection kept = one.db().connection();
        CHECK_EQ(why([&] { kept.sql("break").update(); }, "answered"), "JUMPER-SQL-0011 no");
        CHECK_EQ(why([&] { kept.sql("select 1").update(); }), "JUMPER-SQL-0004 lost");
        one.driver.all_are_dead = false;
    }
    CHECK(soon([&] { return one.numbers().open == 0; }));
    CHECK_EQ(one.driver.resets.load(), 0);
}
void uses_of_a_kept_connection_that_are_wrong() {
    program one;
    const std::optional<SqlStatement> late = [&] {
        const SqlConnection kept = one.db().connection();
        return std::optional{kept.sql("select 1")};
    }();
    CHECK_EQ(why([&] { late->update(); }), "JUMPER-SQL-0004 given_back");
    SqlConnection from = one.db().connection();
    const SqlConnection to = std::move(from);
    CHECK_EQ(why([&] { from.sql("select 1").update(); }), "JUMPER-SQL-0004 given_back");
    CHECK_EQ(to.sql("select 1").update(), 1);
    std::jthread other([&] { to.sql("soon").update(); });
    CHECK(soon([&] { return one.driver.times("soon") == 1; }));
    CHECK_EQ(why([&] { to.sql("select 1").update(); }), "JUMPER-SQL-0004 busy");
}
void a_session_that_cannot_be_put_back() {
    program one;
    one.driver.reset_hangs = true;
    { const SqlConnection kept = one.db().connection(); }
    CHECK(soon([&] { return one.numbers().open == 0; }));
    CHECK_EQ(one.driver.resets.load(), 1);
}
// `run` and `reset` are plain functions that give a task. They may throw before they give one.
void a_driver_that_throws_at_once() {
    for (const bool open : {true, false}) { // The rollback throws, or the reset.
        program one;
        {
            const SqlConnection kept = one.db().connection();
            if (open) kept.sql("begin").update();
            one.driver.throws_at_once = true;
        }
        CHECK(soon([&] { return one.numbers().open == 0; })); // Closed, and not in use for ever.
        one.driver.throws_at_once = false;
        CHECK_EQ(one.db().sql("select 1").update(), 1);
    }
    program one; // The client's own rollback, after a statement that left a transaction open.
    one.driver.throws_after_begin = true;
    CHECK_EQ(why([&] { one.db().sql("begin").timeout(50ms).update(); }), "JUMPER-SQL-0004 transaction_left_open");
    CHECK_EQ(one.numbers().open, 0u);
}
void a_statement_that_takes_too_long() {
    program one;
    const auto error = CHECK_THROWS(Error, one.db().sql("wait").timeout(30ms).update());
    CHECK_EQ(detail(error.get(), "limit"), "JUMPER-SQL-0010 30ms");
    CHECK_EQ(detail(error.get(), "answered"), "JUMPER-SQL-0010 yes");
    CHECK_EQ(one.numbers().open, 1u); // The database answered, so the connection is clean.
    const auto began = std::chrono::steady_clock::now();
    CHECK_EQ(why([&] { one.db().sql("hang").timeout(30ms).update(); }, "answered"), "JUMPER-SQL-0010 no");
    CHECK(std::chrono::steady_clock::now() - began >= 230ms);
    CHECK_EQ(one.numbers().open, 0u);
    one.driver.takes_no_request = true;
    CHECK_EQ(why([&] { one.db().sql("wait").timeout(30ms).update(); }, "answered"), "JUMPER-SQL-0010 no");
    CHECK_EQ(one.numbers().open, 0u);
}
void a_request_to_give_up_that_may_still_be_on_its_way() {
    // The statement ends at once, and the request 100 ms later. Until then the connection serves nobody.
    program one({{"jumper.datasource.hikari.maximum-pool-size", "1"}});
    one.driver.gives_up_slowly = true;
    std::jthread caller([&] { CHECK_EQ(why([&] { one.db().sql("wait").timeout(20ms).update(); }, "answered"), "JUMPER-SQL-0010 yes"); });
    CHECK(soon([&] { return one.driver.asked_to_give_up == 1; }));
    const auto began = std::chrono::steady_clock::now();
    CHECK_EQ(one.db().sql("select 1").update(), 1);
    CHECK(std::chrono::steady_clock::now() - began >= 80ms);
}
void a_request_to_give_up_whose_end_nobody_knows() {
    // The statement ends well by itself after 50 ms. The request fails after that, so it may still hit the next statement.
    program one({{"jumper.datasource.hikari.maximum-pool-size", "1"}});
    one.driver.gives_up_slowly = one.driver.takes_no_request = true;
    try {
        one.db().sql("soon").timeout(20ms).update();
    } catch (const Error&) {}
    CHECK_EQ(one.driver.asked_to_give_up.load(), 1);
    CHECK(soon([&] { return one.numbers().in_use == 0; }));
    CHECK_EQ(one.numbers().open, 0u); // Closed, and not given to another caller.
    CHECK_EQ(one.db().sql("select 1").update(), 1);
}
void a_caller_that_goes_away() {
    program one;
    const auto began = std::chrono::steady_clock::now();
    CHECK_THROWS(DeadlineExceeded, one.loops().wait(with_timeout(30ms, one.waiting_db().sql("hang").update())));
    CHECK(std::chrono::steady_clock::now() - began < 200ms); // It does not wait for the database.
    CHECK_EQ(one.numbers().in_use, 1u);                      // The connection does, and serves nobody.
    CHECK_EQ(one.db().sql("select 1").update(), 1);
    CHECK(soon([&] { return one.numbers().open == 1; }));
    CHECK_EQ(one.driver.asked_to_give_up.load(), 1);
    // On a kept connection, inside a transaction: it is given back while the statement still runs.
    const auto work = [](AwaitingSqlClient& db) -> Task<> {
        const AwaitingSqlConnection kept = co_await db.connection();
        co_await kept.sql("begin").update();
        co_await kept.sql("wait").update();
    };
    CHECK_THROWS(DeadlineExceeded, one.loops().wait(with_timeout(50ms, work(one.waiting_db()))));
    CHECK(soon([&] { return one.numbers().in_use == 0; }));
    CHECK_EQ(one.driver.times("rollback"), 1u);
    CHECK_EQ(one.driver.resets.load(), 1);
}
void a_database_that_is_gone() {
    program one;
    one.driver.refuses = true;
    CHECK_EQ(why([&] { one.db().sql("break").update(); }, "answered"), "JUMPER-SQL-0011 no");
    const auto began = std::chrono::steady_clock::now();
    const auto error = CHECK_THROWS(Error, one.db().sql("select 1").update());
    CHECK(std::chrono::steady_clock::now() - began < 250ms); // At once, and not after the whole wait.
    CHECK_EQ(detail(error.get(), "stage"), "JUMPER-SQL-0015 login");
    CHECK_EQ(detail(error.get(), "said"), "JUMPER-SQL-0015 no login with ******");
    CHECK(error && error->report().find(password) == std::string::npos);
    CHECK_EQ(detail(error.get(), "url"), "JUMPER-SQL-0015 jdbc:fake://here");
    one.driver.refuses = false;
    one.driver.hangs = true;
    CHECK_EQ(why([&] { one.db().sql("select 1").timeout(50ms).update(); }, "stage"), "JUMPER-SQL-0015 login");
    one.driver.hangs = false;
    CHECK(soon([&] { return one.numbers().opening == 0; })); // The attempt that hangs is given up.
    CHECK_EQ(one.db().sql("select 1").update(), 1);
}
void a_start_that_fails() {
    {
        program refused({}, quick_sql, false);
        refused.driver.refuses = true;
        const auto error = CHECK_THROWS(Error, refused.app.start());
        CHECK(error && error->report().find("JUMPER-SQL-0015") != std::string::npos);
        CHECK(error && error->report().find(password) == std::string::npos);
    }
    {
        program wrong({{"jumper.datasource.url", "other://here"}}, quick_sql, false);
        const auto form = CHECK_THROWS(Error, wrong.app.start());
        CHECK(form && form->report().find("JUMPER-SQL-0016") != std::string::npos);
        CHECK_EQ(wrong.driver.opened.load(), 0);
    }
    program silent({}, quick_sql, false);
    silent.driver.hangs = true;
    const auto late = CHECK_THROWS(Error, silent.app.start());
    CHECK(late && late->report().find("no answer within 300ms") != std::string::npos);
}
void the_limit_of_an_answer() {
    {
        program one;
        CHECK_EQ(one.driver.largest_answer.load(), std::size_t{10} << 20);
    }
    program one({{"jumper.datasource.max-answer-size", "2KB"}});
    CHECK_EQ(one.driver.largest_answer.load(), 2048u);
    CHECK_EQ(why([&] { one.db().sql("too much").update(); }, "limit"), "JUMPER-SQL-0018 2048");
    CHECK_EQ(why([&] { one.db().sql("too much").update(); }, "answered"), "JUMPER-SQL-0018 no");
    CHECK_EQ(one.db().sql("select 1").update(), 1); // On another connection.
    CHECK_EQ(one.driver.opened.load(), 3);
    const Application small(Config::of({{"jumper.datasource.url", "fake://here"}, {"jumper.datasource.max-answer-size", "1023"}}), starters::async, quick_sql, fake);
    const std::vector<Fault> faults = small.check();
    CHECK(faults.size() == 1 && faults.front().detail("key")->value == "jumper.datasource.max-answer-size");
}
void unused_connections_are_closed() {
    quick_pool::unused = 100ms;
    program one;
    quick_pool::unused = 1min;
    one.db().sql("select 1").update();
    CHECK(soon([&] { return one.numbers().open == 0; }));
    CHECK_EQ(one.db().sql("select 1").update(), 1);
}
// The connection comes and the time is over, both at the same moment. Whoever wins, the connection is not lost.
void a_waiter_that_leaves_at_that_moment() {
    program one({{"jumper.datasource.hikari.maximum-pool-size", "1"}, {"jumper.datasource.hikari.connection-timeout", "2s"}});
    std::atomic<int> left = 0;
    {
        std::vector<std::jthread> callers;
        for (int caller = 0; caller < 4; ++caller)
            callers.emplace_back([&one, &left, caller] {
                for (int turn = 0; turn < 300; ++turn) {
                    try {
                        one.loops().wait(with_timeout(std::chrono::microseconds{20 * ((turn * 7 + caller) % 40)}, one.waiting_db().sql("select 1").update()));
                    } catch (const DeadlineExceeded&) { ++left; }
                }
            });
    }
    CHECK(left > 0);
    CHECK(soon([&] { return one.numbers().in_use == 0; }));
    CHECK_EQ(one.db().sql("select 1").update(), 1);
    // The same for a connection that is kept: it does not stay busy.
    for (int turn = 0; turn < 300; ++turn) {
        const bool stays = one.loops().wait([](AwaitingSqlClient& db, std::chrono::microseconds limit) -> Task<bool> {
            const AwaitingSqlConnection kept = co_await db.connection();
            try {
                co_await with_timeout(limit, kept.sql("select 1").update());
            } catch (const DeadlineExceeded&) {}
            for (int more = 0; more < 200; ++more) {
                try {
                    co_await kept.sql("select 1").update();
                    co_return false;
                } catch (const Error&) {} // Busy, while the database still works on the one before.
                co_await sleep_for(1ms);
            }
            co_return true;
        }(one.waiting_db(), std::chrono::microseconds{turn % 60}));
        CHECK(!stays);
        if (stays) break;
    }
}
// The attempt to open fails, and at the same moment the time of a caller is over. The thread sanitizer looks at it.
void a_wait_that_ends_when_the_attempt_fails() {
    program one({{"jumper.async.loops", "4"}, {"jumper.datasource.hikari.maximum-pool-size", "4"}});
    CHECK_EQ(why([&] { one.db().sql("break").update(); }, "answered"), "JUMPER-SQL-0011 no");
    one.driver.refuses_late = true;
    std::atomic<int> failed = 0;
    TaskScope scope(one.loops());
    for (int caller = 0; caller < 200; ++caller)
        scope.start([](AwaitingSqlClient& db, std::atomic<int>& count, int at) -> Task<> {
            for (int turn = 0; turn < 200; ++turn) {
                try {
                    co_await db.sql("select 1").timeout(std::chrono::microseconds{100 + (at * 37 + turn * 11) % 100 * 20}).update();
                } catch (const Error& error) { count += error.code() == codes::cannot_connect ? 1 : 0; }
            }
        }(one.waiting_db(), failed, caller));
    scope.stop(60s);
    CHECK_EQ(failed.load(), 200 * 200);
}
// One attempt fails for two who wait. Each gets an exception of its own, because they may change it on two threads.
void each_who_waits_has_its_own_failure() {
    program one({{"jumper.datasource.hikari.maximum-pool-size", "1"}});
    CHECK_EQ(why([&] { one.db().sql("break").update(); }, "answered"), "JUMPER-SQL-0011 no");
    one.driver.refuses_late = true;
    std::exception_ptr caught[2];
    TaskScope scope(one.loops());
    for (std::exception_ptr& mine : caught)
        scope.start([](AwaitingSqlClient& db, std::exception_ptr& into) -> Task<> {
            try {
                co_await db.sql("select 1").update();
            } catch (...) { into = std::current_exception(); }
        }(one.waiting_db(), mine));
    scope.stop(10s);
    CHECK(caught[0] && caught[1] && caught[0] != caught[1]);
}
// The stop is the same for all who wait. Each gets an exception of its own here too.
void the_stop_gives_each_who_waits_its_own_failure() {
    program one({{"jumper.datasource.hikari.maximum-pool-size", "1"}, {"jumper.datasource.hikari.connection-timeout", "10s"}});
    const SqlConnection kept = one.db().connection();
    std::exception_ptr caught[2];
    TaskScope scope(one.loops());
    for (std::exception_ptr& mine : caught)
        scope.start([](AwaitingSqlClient& db, std::exception_ptr& into) -> Task<> {
            try {
                co_await db.sql("select 1").update();
            } catch (...) { into = std::current_exception(); }
        }(one.waiting_db(), mine));
    CHECK(soon([&] { return one.numbers().waiting == 2; }));
    one.app.component<inner::sql_pool>().stop(800ms);
    scope.stop(10s);
    CHECK(caught[0] && caught[1] && caught[0] != caught[1]);
    for (const std::exception_ptr& mine : caught)
        if (mine) CHECK_EQ(why([&] { std::rethrow_exception(mine); }), "JUMPER-SQL-0004 not_running");
}
// The driver says the password, and the line of the log does not.
void the_password_is_in_no_line_of_the_log() {
    std::mutex mutex;
    std::string lines;
    inner::logs_state state{[&](std::string_view more) {
                                const std::lock_guard lock(mutex);
                                lines += more;
                            },
                            [](std::string_view) { return std::optional<Level>{Level::trace}; }};
    Logs logs(state);
    quick_pool::own = &logs;
    {
        program one;
        one.driver.refuses = true;
        CHECK_EQ(why([&] { one.db().sql("break").update(); }, "answered"), "JUMPER-SQL-0011 no");
        CHECK_EQ(why([&] { one.db().sql("select 1").update(); }, "stage"), "JUMPER-SQL-0015 login");
    }
    quick_pool::own = nullptr;
    CHECK(state.writer.flush(10s));
    const std::lock_guard lock(mutex);
    CHECK(lines.find("no connection to the database could be opened") != std::string::npos);
    CHECK(lines.find("no login with ******") != std::string::npos);
    CHECK(lines.find(password) == std::string::npos);
}
// A connection never opens on a loop of somebody else: that loop may end before.
void a_caller_on_the_loop_of_another_application() {
    program one({{"jumper.datasource.hikari.maximum-pool-size", "1"}, {"jumper.datasource.hikari.connection-timeout", "2s"}});
    CHECK_EQ(why([&] { one.db().sql("break").update(); }, "answered"), "JUMPER-SQL-0011 no");
    {
        Application other(Config::of({{"logging.level.root", "off"}, {"jumper.async.loops", "1"}}), starters::async);
        other.start();
        CHECK_EQ(other.component<EventLoops>().wait(one.waiting_db().sql("select 1").update()), 1);
        CHECK_EQ(one.numbers().open, 1u);
        other.stop();
    }
    CHECK_EQ(one.db().sql("select 1").timeout(1s).update(), 1);
}
// The stop of the pool alone: a caller that is no component does not hold up the stop of the application.
void the_stop_lets_statements_end() {
    program one;
    std::string ended;
    std::jthread caller([&] { ended = one.db().sql("soon").update() == 1 ? "done" : "?"; });
    CHECK(soon([&] { return one.driver.times("soon") == 1; }));
    one.app.component<inner::sql_pool>().stop(2s);
    caller.join();
    CHECK_EQ(ended, "done");
    CHECK_EQ(why([&] { one.db().sql("select 1").update(); }), "JUMPER-SQL-0004 not_running");
}
void the_stop_ends_what_does_not_end() {
    for (const bool hangs : {false, true}) {
        program one;
        std::string ended, waited;
        const SqlConnection kept = one.db().connection();
        std::jthread caller([&] { ended = why([&] { one.db().sql(hangs ? Sql{"hang"} : Sql{"wait"}).update(); }, "answered"); });
        CHECK(soon([&] { return one.driver.times(hangs ? "hang" : "wait") == 1; }));
        std::jthread other([&] { waited = why([&] { one.db().sql("select 1").update(); }); });
        CHECK(soon([&] { return one.numbers().waiting == 1; }));
        const auto began = std::chrono::steady_clock::now();
        one.app.component<inner::sql_pool>().stop(800ms);
        CHECK(std::chrono::steady_clock::now() - began < 800ms);
        caller.join();
        other.join();
        CHECK_EQ(ended, hangs ? "JUMPER-SQL-0010 no" : "JUMPER-SQL-0010 yes");
        CHECK_EQ(waited, "JUMPER-SQL-0004 not_running");
        CHECK_EQ(one.driver.asked_to_give_up.load(), 1);
        CHECK_EQ(one.driver.open_now.load(), 0); // Also the one that somebody still keeps.
        CHECK_EQ(why([&] { kept.sql("select 1").update(); }), "JUMPER-SQL-0004 not_running");
    }
}
// The stop waits for the statements that it knows. None begins after it has looked.
void nothing_begins_after_the_stop() {
    program one;
    auto& pool = one.app.component<inner::sql_pool>();
    inner::sql_connection* const taken = one.loops().wait(pool.take({}));
    std::jthread caller([&] { one.db().sql("soon").update(); });
    CHECK(soon([&] { return one.driver.times("soon") == 1; }));
    std::jthread stops([&] { pool.stop(2s); });
    CHECK(soon([&] { return why([&] { pool.check_that_it_runs(); }) != "(no failure)"; }));
    const auto job = std::make_shared<inner::sql_job>();
    job->text = "select 1";
    bool begun = false;
    CHECK_EQ(why([&] { one.loops().wait(pool.run(job, *taken, {}, begun)); }), "JUMPER-SQL-0004 not_running");
    CHECK_EQ(one.driver.times("select 1"), 0u);
}
void on_the_wrong_thread() {
    program one;
    const auto plain_on_a_loop = [](SqlClient& db) -> Task<> {
        db.sql("select 1").update();
        co_return;
    };
    CHECK_EQ(why([&] { one.loops().wait(plain_on_a_loop(one.db())); }, "nothing"), "JUMPER-ASYNC-0001 (absent)");
}

} // namespace

int main(int argc, char** argv) {
    return check::run(argc, argv,
                      {{"a statement", a_statement},
                       {"the client keeps its connection clean", the_client_keeps_its_connection_clean},
                       {"a connection that breaks", a_connection_that_breaks},
                       {"a pool that is empty", a_pool_that_is_empty},
                       {"those who wait get what comes back", those_who_wait_get_what_comes_back},
                       {"a caller that leaves the queue", a_caller_that_leaves_the_queue},
                       {"a transaction", a_transaction},
                       {"a transaction that failed", a_transaction_that_failed},
                       {"a kept connection that breaks", a_kept_connection_that_breaks},
                       {"uses of a kept connection that are wrong", uses_of_a_kept_connection_that_are_wrong},
                       {"a session that cannot be put back", a_session_that_cannot_be_put_back},
                       {"a driver that throws at once", a_driver_that_throws_at_once},
                       {"a statement that takes too long", a_statement_that_takes_too_long},
                       {"a request to give up that may still be on its way", a_request_to_give_up_that_may_still_be_on_its_way},
                       {"a request to give up whose end nobody knows", a_request_to_give_up_whose_end_nobody_knows},
                       {"a caller that goes away", a_caller_that_goes_away},
                       {"a database that is gone", a_database_that_is_gone},
                       {"a start that fails", a_start_that_fails},
                       {"the limit of an answer", the_limit_of_an_answer},
                       {"unused connections are closed", unused_connections_are_closed},
                       {"a waiter that leaves at that moment", a_waiter_that_leaves_at_that_moment},
                       {"a wait that ends when the attempt fails", a_wait_that_ends_when_the_attempt_fails},
                       {"each who waits has its own failure", each_who_waits_has_its_own_failure},
                       {"the stop gives each who waits its own failure", the_stop_gives_each_who_waits_its_own_failure},
                       {"the password is in no line of the log", the_password_is_in_no_line_of_the_log},
                       {"a caller on the loop of another application", a_caller_on_the_loop_of_another_application},
                       {"nothing begins after the stop", nothing_begins_after_the_stop},
                       {"the stop lets statements end", the_stop_lets_statements_end},
                       {"the stop ends what does not end", the_stop_ends_what_does_not_end},
                       {"on the wrong thread", on_the_wrong_thread}});
}
