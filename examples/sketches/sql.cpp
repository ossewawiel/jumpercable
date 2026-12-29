// Sketches for jumper-sql, jumper-postgres and jumper-migrate (AG-01). Each one is a use that the headers must carry.
// They are short on purpose: the files one level up are the examples to start from.
// Sketches 1 to 4 are the data access of timewarp, the first judge, class by class. Sketches 5 to 7 are the database
// probe of `tests/acceptance/database-probe/PROBE.md`, line by line.
#include <jumper/async/async.hpp>
#include <jumper/jumper.hpp>
#include <jumper/migrate/migrate.hpp>
#include <jumper/postgres/postgres.hpp>
#include <jumper/sql/driver.hpp>
#include <jumper/sql/sql.hpp>
#include <jumper/web/web.hpp>

#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace timewarp {
using Instant = std::chrono::system_clock::time_point;
struct ReadWindow {
    Instant earliest, latest;
};
struct PunchEvent {
    std::string event_id, employee_id;
    std::optional<std::string> site_id;
    Instant punched_at;
    bool clock_in = true;
    std::optional<std::string> source;
};
struct Employee {
    std::string employee_id, name;
    std::optional<std::string> default_site_id;
};
constexpr auto describe(jumper::type<Employee>) {
    using namespace jumper;
    return fields(field<&Employee::employee_id>(), field<&Employee::name>(), field<&Employee::default_site_id>());
}
} // namespace timewarp

// 1. PunchEventStore: an insert that may find the row there already, with a cast after a value, a time and a value
// that can be null. `update()` tells how many rows went in.
namespace sketch1 {
class PunchEventStore {
public:
    explicit PunchEventStore(jumper::SqlClient& db) : db_(db) {}
    bool insert(const timewarp::PunchEvent& event, const std::string& payload_json) {
        return db_.sql("insert into punch_event (event_id, employee_id, site_id, punched_at, punch_type, source, payload) "
                       "values (:event_id, :employee_id, :site_id, :punched_at, :punch_type, :source, :payload::jsonb) "
                       "on conflict on constraint byte_identical do nothing")
                   .param("event_id", event.event_id)
                   .param("employee_id", event.employee_id)
                   .param("site_id", event.site_id) // an empty optional is a null
                   .param("punched_at", event.punched_at)
                   .param("punch_type", event.clock_in ? "clock_in" : "clock_out")
                   .param("source", event.source)
                   .param("payload", payload_json)
                   .update() == 1;
    }
    bool employee_exists(const std::string& employee_id) {
        return db_.sql("select 1 from employee where employee_id = :employee_id").param("employee_id", employee_id).query<int>().optional().has_value();
    }

private:
    jumper::SqlClient& db_;
};
} // namespace sketch1

// 2. EmployeeStore: a row that is a struct with a field list. A column that can be null is a std::optional.
namespace sketch2 {
class EmployeeStore {
public:
    explicit EmployeeStore(jumper::SqlClient& db) : db_(db) {}
    bool insert(const timewarp::Employee& employee) {
        return db_.sql("insert into employee (employee_id, name, default_site_id) values (:employee_id, :name, :default_site_id) "
                       "on conflict (employee_id) do nothing")
                   .param_source(employee)
                   .update() == 1;
    }
    timewarp::Employee find(const std::string& employee_id) {
        return db_.sql("select employee_id, name, default_site_id from employee where employee_id = :employee_id")
            .param("employee_id", employee_id)
            .query<timewarp::Employee>()
            .single();
    }
    std::vector<timewarp::Employee> with_a_site() {
        return db_.sql("select employee_id, name, default_site_id from employee where default_site_id is not null order by employee_id")
            .query<timewarp::Employee>()
            .list();
    }

private:
    jumper::SqlClient& db_;
};
} // namespace sketch2

// 3. EventHistoryRepository: a row that holds a time and a word for an enum is read by name, in a function of the
// user. A named value may stand in the text more than once.
namespace sketch3 {
timewarp::PunchEvent event_of(const jumper::SqlRow& row) {
    return {row.get<std::string>("event_id"),
            row.get<std::string>("employee_id"),
            row.get<std::optional<std::string>>("site_id"),
            row.get<timewarp::Instant>("punched_at"),
            row.get<std::string>("punch_type") == "clock_in",
            row.get<std::optional<std::string>>("source")};
}
class EventHistoryRepository {
public:
    explicit EventHistoryRepository(jumper::SqlClient& db) : db_(db) {}
    std::vector<timewarp::PunchEvent> arrivals(const std::string& employee_id, timewarp::ReadWindow window) {
        return db_.sql("select event_id, employee_id, site_id, punched_at, punch_type, source, received_at from punch_event "
                       "where employee_id = :employee_id and punched_at between :earliest and :latest")
            .param("employee_id", employee_id)
            .param("earliest", window.earliest)
            .param("latest", window.latest)
            .query(event_of)
            .list();
    }

private:
    jumper::SqlClient& db_;
};
} // namespace sketch3

// 4. SummaryEventRepository: a filter that is not always there, at the end of one statement and in the middle of
// another. The statement is built from parts in quotes. The value is always given: where the part with `:employee_id` is
// off, it is not sent.
namespace sketch4 {
struct Earliest {
    std::string employee_id, event_id;
    timewarp::Instant earliest_punched_at;
};
jumper::Sql history(bool one_employee) {
    return jumper::Sql{"select p.employee_id, p.event_id, min(p.punched_at) as earliest_punched_at from punch_event p "
                       "join (select distinct employee_id, event_id from punch_event where punched_at between :earliest and :latest"} +
           jumper::Sql::when(one_employee, " and employee_id = :employee_id") +
           ") k on k.employee_id = p.employee_id and k.event_id = p.event_id "
           "group by p.employee_id, p.event_id having min(p.punched_at) < :earliest";
}
class SummaryEventRepository {
public:
    explicit SummaryEventRepository(jumper::SqlClient& db) : db_(db) {}
    std::vector<timewarp::PunchEvent> arrivals(timewarp::ReadWindow window, const std::optional<std::string>& employee_id) {
        return db_.sql(jumper::Sql{"select event_id, employee_id, site_id, punched_at, punch_type, source from punch_event "
                                   "where punched_at between :earliest and :latest"} +
                       jumper::Sql::when(employee_id.has_value(), " and employee_id = :employee_id"))
            .param("earliest", window.earliest)
            .param("latest", window.latest)
            .param("employee_id", employee_id)
            .query(sketch3::event_of)
            .list();
    }
    std::vector<Earliest> arrival_history(timewarp::ReadWindow window, const std::optional<std::string>& employee_id) {
        return db_.sql(history(employee_id.has_value()))
            .param("earliest", window.earliest)
            .param("latest", window.latest)
            .param("employee_id", employee_id)
            .query([](const jumper::SqlRow& row) {
                return Earliest{row.get<std::string>("employee_id"), row.get<std::string>("event_id"), row.get<timewarp::Instant>("earliest_punched_at")};
            })
            .list();
    }

private:
    jumper::SqlClient& db_;
};
// The application of timewarp: the database, its driver and its one migration are three starters in main.
//     jumper.datasource.url: jdbc:postgresql://localhost:5432/timewarp      # the address of the original, unchanged
//     jumper.flyway.locations: db/migration                                 # V1__init.sql, as a folder beside the program
void timewarp_parts(jumper::Registry& app) {
    app.add<sketch1::PunchEventStore>(jumper::deps<jumper::SqlClient>{});
    app.add<sketch2::EmployeeStore>(jumper::deps<jumper::SqlClient>{});
    app.add<sketch3::EventHistoryRepository>(jumper::deps<jumper::SqlClient>{});
    app.add<SummaryEventRepository>(jumper::deps<jumper::SqlClient>{});
}
int run(int argc, char** argv) {
    return jumper::run(argc, argv, jumper::starters::async, jumper::starters::web, jumper::starters::sql, jumper::starters::postgres,
                       jumper::starters::migrate, timewarp_parts);
}
} // namespace sketch4

// 5. The probe, `GET /rows/<select>`: a number with decimals arrives as the text that the database wrote, a time as a
// moment in UTC, and a null as an empty optional. A missing column and a column of the wrong kind throw
// jumper::codes::row_does_not_fit, and the fault names the column. With a field list it names the field too: this row
// waits for a field list that can hold a time.
namespace sketch5 {
struct Account {
    long long id = 0;
    std::string name;
    std::string balance; // "10.50"
    std::optional<std::chrono::system_clock::time_point> opened_at;
    bool active = false;
};
class Rows {
public:
    explicit Rows(jumper::SqlClient& db) : db_(db) {}
    std::vector<Account> whole() { return read(db_.sql("select id, name, balance, opened_at, active from account order by id")); }
    std::vector<Account> other_order() { return read(db_.sql("select active, opened_at, name as extra, balance, name, id from account order by id")); }
    std::vector<Account> missing_column() { return read(db_.sql("select id, name, balance, active from account order by id")); }
    std::vector<Account> mistyped_column() { return read(db_.sql("select id, name, balance, 'soon' as opened_at, active from account order by id")); }

private:
    static std::vector<Account> read(jumper::SqlStatement statement) {
        return statement
            .query([](const jumper::SqlRow& row) {
                return Account{row.get<long long>("id"), row.get<std::string>("name"), row.get<std::string>("balance"),
                               row.get<std::optional<std::chrono::system_clock::time_point>>("opened_at"), row.get<bool>("active")};
            })
            .list();
    }
    jumper::SqlClient& db_;
};
} // namespace sketch5

// 6. The probe, `POST /run/<work>`: each kind of failure. Two statements that must meet in the database go over one
// connection, between `begin` and `commit`. A time limit belongs to one statement.
namespace sketch6 {
class Work {
public:
    explicit Work(jumper::SqlClient& db) : db_(db) {}
    void nothing() { (void)db_.sql("select 1").query<int>().single(); }
    void duplicate_key() { db_.sql("insert into account (id, name, balance, active) values (1, 'Again', 0, true)").update(); }
    void broken_reference() { db_.sql("insert into entry (id, account_id) values (1, 99)").update(); }
    void one_then_two() { both(1, 2); }
    void two_then_one() { both(2, 1); }
    void read_then_write() {
        jumper::SqlConnection one = db_.connection();
        one.sql("begin isolation level serializable").update();
        (void)one.sql("select sum(balance) from account").query<std::string>().single();
        one.sql("select pg_sleep(0.7)").update();
        add(one, 1);
        one.sql("commit").update();
    }
    void too_slow() {
        using namespace std::chrono_literals;
        db_.sql("select pg_sleep(5)").timeout(1s).update();
    }
    void hold() { db_.sql("select pg_sleep(6)").update(); }

private:
    void both(long long first, long long second) {
        jumper::SqlConnection one = db_.connection();
        one.sql("begin").update();
        add(one, first);
        one.sql("select pg_sleep(0.7)").update();
        add(one, second);
        one.sql("commit").update();
    }
    static void add(jumper::SqlConnection& one, long long account) {
        one.sql("update account set balance = balance + 1 where id = :id").param("id", account).update();
    }
    jumper::SqlClient& db_;
};
} // namespace sketch6

// 7. The probe, its answer for a failure: the framework's own name for the kind, the code of the database or null, and
// every text. The kind is the code of the error. When no connection is free, the text states the size of the pool
// and how many are in use.
namespace sketch7 {
struct Failed {
    std::string kind;
    std::optional<std::string> code;
    std::string text;
};
constexpr auto describe(jumper::type<Failed>) {
    using namespace jumper;
    return fields(field<&Failed::kind>(), field<&Failed::code>(), field<&Failed::text>());
}
class TellTheFailure final : public jumper::Middleware {
public:
    jumper::Task<jumper::Response> handle(jumper::Request request, jumper::Next next) override {
        const jumper::Response answer = co_await next(std::move(request));
        if (!answer.failure()) co_return answer;
        try {
            std::rethrow_exception(answer.failure());
        } catch (const jumper::Error& error) {
            const jumper::Fault::Detail* vendor = error.faults().front().detail("sqlstate");
            const Failed failed{std::string{error.code().text()}, vendor ? std::optional<std::string>{vendor->value} : std::nullopt, error.report()};
            co_return jumper::Response{500}.with_json(failed);
        }
    }
};
// The settings of the probe, as `--key=value`: `server.port`, `jumper.datasource.url=postgresql://127.0.0.1:5432/judge_1`,
// `jumper.datasource.username`, `jumper.datasource.password`, `jumper.flyway.locations=<folder>`,
// `jumper.datasource.hikari.maximum-pool-size` and `jumper.datasource.hikari.connection-timeout=500ms`.
// A start that a migration stops returns 1 from jumper::run, and its report names the version.
} // namespace sketch7

// 8. PetClinic: a search with `like`, an insert that gives the new id, and a date, which is text in 0.1: the statement
// casts it both ways.
namespace sketch8 {
struct Owner {
    long long id = 0;
    std::string first_name, last_name, city;
};
constexpr auto describe(jumper::type<Owner>) {
    using namespace jumper;
    return fields(field<&Owner::id>(), field<&Owner::first_name>(), field<&Owner::last_name>(), field<&Owner::city>());
}
struct Pet {
    long long id = 0;
    std::string name;
    std::string birth_date; // "2010-09-07"
    long long owner_id = 0;
};
constexpr auto describe(jumper::type<Pet>) {
    using namespace jumper;
    return fields(field<&Pet::id>(), field<&Pet::name>(), field<&Pet::birth_date>(), field<&Pet::owner_id>());
}
class Owners {
public:
    explicit Owners(jumper::AwaitingSqlClient& db) : db_(db) {}
    jumper::Task<std::vector<Owner>> by_last_name(std::string start) {
        co_return co_await db_.sql("select id, first_name, last_name, city from owners where last_name like :start order by last_name")
            .param("start", start + "%")
            .query<Owner>()
            .list();
    }
    jumper::Task<long long> add(Owner owner) {
        co_return co_await db_.sql("insert into owners (first_name, last_name, city) values (:first_name, :last_name, :city) returning id")
            .param_source(owner)
            .query<long long>()
            .single();
    }
    jumper::Task<long long> add_pet(Pet pet) {
        co_return co_await db_.sql("insert into pets (name, birth_date, owner_id) values (:name, :birth_date::date, :owner_id) returning id")
            .param_source(pet)
            .query<long long>()
            .single();
    }
    // Two statements at the same time, on two connections of the pool.
    jumper::Task<std::pair<Owner, std::vector<Pet>>> with_pets(long long id) {
        auto [owner, pets] = co_await jumper::all(
            db_.sql("select id, first_name, last_name, city from owners where id = :id").param("id", id).query<Owner>().single(),
            db_.sql("select id, name, birth_date::text, owner_id from pets where owner_id = :id order by name").param("id", id).query<Pet>().list());
        co_return std::pair{std::move(owner), std::move(pets)};
    }

private:
    jumper::AwaitingSqlClient& db_;
};
} // namespace sketch8

// 9. A startup task reads a table. The migrations ran in the phase `resources`, and a start function without a phase
// runs in `application`, so the table is there. A component that reads a table in the phase `resources` itself names
// `jumper::Migrations`: the need alone puts it after them.
namespace sketch9 {
class Sites {
public:
    explicit Sites(jumper::SqlClient& db) : db_(db) {}
    void load() { names_ = db_.sql("select name from site order by name").query<std::string>().list(); }

private:
    jumper::SqlClient& db_;
    std::vector<std::string> names_;
};
class Rates {
public:
    Rates(jumper::SqlClient& db, jumper::Migrations&) : db_(db) {}
    void load() { rates_ = db_.sql("select rate from rate order by id").query<double>().list(); }

private:
    jumper::SqlClient& db_;
    std::vector<double> rates_;
};
void parts(jumper::Registry& app) {
    app.add<Sites>(jumper::deps<jumper::SqlClient>{}).on_start(&Sites::load);
    app.add<Rates>(jumper::deps<jumper::SqlClient, jumper::Migrations>{}).phase(jumper::Phase::resources).on_start(&Rates::load);
}
} // namespace sketch9

// 10. A driver, as its author writes it: for MariaDB, on a client library that calls back from a thread of its own.
// A jumper::Completion ends each wait (D-55). The driver reports a failure as a value, and says which kind it is. Only
// `run` must be written. This driver also gives a statement up and takes a lock. It leaves `reset` and `usable` as
// they are, so the pool closes a connection that somebody kept.
namespace sketch10 {
namespace vendor { // What such a library offers.
struct Connection;
struct Result {
    bool arrived = true; // false: the connection broke, and no answer came
    int error = 0;       // 1062: a duplicate entry
    std::string sqlstate, message;
    long long affected = 0;
    bool in_transaction = false;
    std::optional<long long> number; // the one number of a result with one row and one column
};
void connect(const std::string& host, int port, std::function<void(Connection*, Result)> done);
void query(Connection* connection, const std::string& text, std::function<void(Result)> done);
void kill_query(Connection* connection, std::function<void(bool)> done); // true: the server answered the request
void close(Connection* connection) noexcept;
} // namespace vendor

jumper::SqlAnswer answer_of(const vendor::Result& result) {
    jumper::SqlAnswer answer;
    if (!result.arrived) { // nobody knows whether the statement was done
        answer.after = jumper::SqlAnswer::After::lost;
        answer.failure = jumper::SqlFailure{};
        answer.failure->kind = jumper::SqlFailure::Kind::lost_connection;
        answer.failure->said = result.message;
        return answer;
    }
    answer.affected = result.affected;
    answer.after = result.in_transaction ? jumper::SqlAnswer::After::in_transaction : jumper::SqlAnswer::After::idle;
    if (result.error != 0) {
        jumper::SqlFailure failure;
        failure.kind = result.error == 1062 ? jumper::SqlFailure::Kind::duplicate_key : jumper::SqlFailure::Kind::other;
        failure.answered = true; // the server itself reported the failure
        failure.sqlstate = result.sqlstate;
        failure.vendor_code = std::to_string(result.error);
        failure.said = result.message;
        answer.failure = std::move(failure);
    }
    return answer;
}

class MariaSession final : public jumper::SqlSession {
public:
    explicit MariaSession(vendor::Connection* connection) : connection_(connection) {}
    ~MariaSession() override { vendor::close(connection_); } // closes, and does not wait
    jumper::Task<jumper::SqlAnswer> run(std::string text, std::vector<jumper::SqlValue> values) override {
        co_return answer_of(co_await ask(std::move(text), std::move(values)));
    }
    jumper::Task<jumper::SqlAnswer> run_script(std::string text) override { co_return answer_of(co_await ask(std::move(text), {})); }
    // True only when the server has answered the request: from then on it can hit no later statement.
    jumper::Task<bool> give_up() override {
        jumper::Completion<bool> asked;
        vendor::kill_query(connection_, [asked](bool taken) { asked.complete(taken); });
        co_return co_await asked.wait();
    }
    // One try, with a wait of 0: `get_lock` gives 1 when the lock is taken, 0 when another session holds it, and null
    // for a failure. A lock of MariaDB keeps out every session of the server, so the name carries the database.
    jumper::Task<jumper::SqlLock> try_lock(std::string name) override { return locked("select get_lock(?, 0)", std::move(name)); }
    jumper::Task<jumper::SqlLock> unlock(std::string name) override {
        jumper::SqlLock lock = co_await locked("select release_lock(?)", std::move(name));
        lock.held = false;
        co_return lock;
    }

private:
    jumper::Task<vendor::Result> ask(std::string text, std::vector<jumper::SqlValue> values) {
        (void)values; // a real driver sends them beside the text
        jumper::Completion<vendor::Result> done;
        vendor::query(connection_, text, [done](vendor::Result result) { done.complete(std::move(result)); });
        co_return co_await done.wait();
    }
    jumper::Task<jumper::SqlLock> locked(std::string text, std::string name) {
        jumper::SqlValue value;
        value.kind = jumper::SqlValue::Kind::text;
        value.null = false;
        value.text = std::move(name);
        const vendor::Result result = co_await ask(std::move(text), {std::move(value)});
        jumper::SqlLock lock;
        if (!result.arrived || result.error != 0 || !result.number) lock.failure = answer_of(result).failure.value_or(jumper::SqlFailure{});
        else lock.held = *result.number == 1;
        co_return lock;
    }
    vendor::Connection* connection_;
};

class MariaDriver final : public jumper::SqlDriver {
public:
    std::string_view name() const noexcept override { return "mariadb"; }
    jumper::SqlDialect dialect() const noexcept override {
        jumper::SqlDialect dialect;
        dialect.marker = jumper::SqlDialect::Marker::question_mark;
        dialect.backslash_escapes = true;
        dialect.backtick_names = true;
        dialect.hash_comments = true;
        dialect.dash_comment_needs_space = true;
        dialect.code_in_comments = true;
        return dialect;
    }
    std::vector<jumper::Fault> check(const jumper::SqlAddress& address) const override {
        std::vector<jumper::Fault> faults;
        if (!address.url.starts_with("mariadb://"))
            faults.push_back({jumper::codes::datasource_refused, "the address is not one of MariaDB", "write jumper.datasource.url as mariadb://host:3306/database",
                              "", {{"key", "jumper.datasource.url", ""}, {"driver", "mariadb", ""}, {"why", "form", ""}}});
        return faults;
    }
    jumper::Task<jumper::SqlOpened> open(jumper::SqlAddress address) override {
        struct Got {
            vendor::Connection* connection;
            vendor::Result result;
        };
        jumper::Completion<Got> done;
        vendor::connect(address.url, 3306, [done](vendor::Connection* connection, vendor::Result result) { done.complete(Got{connection, result}); });
        const Got got = co_await done.wait();
        jumper::SqlOpened opened;
        if (!got.result.arrived || got.result.error != 0) {
            opened.failure = answer_of(got.result).failure;
            opened.failure->kind = jumper::SqlFailure::Kind::cannot_connect;
            opened.failure->stage = got.result.arrived ? "login" : "connect";
        } else opened.session = std::make_unique<MariaSession>(got.connection);
        co_return opened;
    }
};
// The starter of the driver: one line. The pool and the clients come from jumper::starters::sql.
void mariadb_parts(jumper::StarterRegistry& starter) { starter.add_default<jumper::SqlDriver, MariaDriver>(); }
inline constexpr jumper::Starter mariadb{"mariadb", mariadb_parts};
} // namespace sketch10

// 11. The transaction that jumper-tx brings in 0.3, written on the names of today (D-71). It shows that the handle can
// be built on this header: a `Transaction` and a `Database` on the public names alone, and the class `InTransaction` of
// `examples/run-code-around-every-request.cpp` on top of them, line for line.
// It does not show a handler inside that transaction. A store that takes a client sends its statements on another
// connection, outside the transaction. To take part it takes the `Transaction` and sends through it, and that is a
// change of its lines (D-71, D-22).
namespace sketch11 {
class Transaction {
public:
    explicit Transaction(jumper::AwaitingSqlConnection connection) : connection_(std::move(connection)) {}
    Transaction(Transaction&&) noexcept = default;
    // No destructor of its own: the connection goes back with its transaction open. The pool undoes it before anybody
    // else gets the connection, and the destructor does not wait for that.
    jumper::AwaitingSqlStatement sql(jumper::Sql text) { return connection_.sql(std::move(text)); }
    jumper::Task<> commit() { co_await connection_.sql("commit").update(); }

private:
    jumper::AwaitingSqlConnection connection_;
};
class Database {
public:
    explicit Database(jumper::AwaitingSqlClient& db) : db_(db) {}
    jumper::Task<Transaction> begin() {
        jumper::AwaitingSqlConnection connection = co_await db_.connection();
        co_await connection.sql("begin").update();
        co_return Transaction{std::move(connection)};
    }

private:
    jumper::AwaitingSqlClient& db_;
};
class InTransaction final : public jumper::Middleware {
public:
    explicit InTransaction(Database& database) : database_(database) {}
    int order() const noexcept override { return 10; }
    jumper::Task<jumper::Response> handle(jumper::Request request, jumper::Next next) override {
        if (request.method() == "GET") co_return co_await next(std::move(request));
        Transaction transaction = co_await database_.begin();
        const jumper::Response answer = co_await next(std::move(request));
        if (!answer.failure()) co_await transaction.commit();
        co_return answer;
    }

private:
    Database& database_;
};
} // namespace sketch11

// 12. A test that needs no database, and no client library of one: a driver of the test's own. Only `run` of the
// session must be written. The application lists no driver, so the test gives its own with `provide`.
namespace sketch12 {
class BrokenSession final : public jumper::SqlSession {
public:
    jumper::Task<jumper::SqlAnswer> run(std::string, std::vector<jumper::SqlValue>) override {
        jumper::SqlAnswer answer; // `after` is `lost` unless the driver says otherwise
        answer.failure = jumper::SqlFailure{};
        answer.failure->kind = jumper::SqlFailure::Kind::lost_connection;
        co_return answer;
    }
};
class BrokenDatabase final : public jumper::SqlDriver {
public:
    std::string_view name() const noexcept override { return "broken"; }
    jumper::SqlDialect dialect() const noexcept override { return {}; }
    std::vector<jumper::Fault> check(const jumper::SqlAddress&) const override { return {}; }
    jumper::Task<jumper::SqlOpened> open(jumper::SqlAddress) override {
        jumper::SqlOpened opened;
        opened.session = std::make_unique<BrokenSession>();
        co_return opened;
    }
};
bool a_lost_connection_is_reported() {
    BrokenDatabase fake;
    jumper::Application app{jumper::Config::of({{"jumper.datasource.url", "broken://nowhere/test"}}), jumper::starters::async, jumper::starters::sql};
    app.provide<jumper::SqlDriver>(fake);
    app.start();
    try {
        app.component<jumper::SqlClient>().sql("select 1").update();
        return false;
    } catch (const jumper::Error& error) { return error.code() == jumper::codes::lost_connection; }
}
} // namespace sketch12
