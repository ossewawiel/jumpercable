// The driver, over a server that the test plays: what it reads as an address, what it tells the client library, and what
// it makes of a server that lies, hangs or goes away. database_test.cpp has a real PostgreSQL.
#include "postgres/src/address.hpp"
#include "postgres/src/driver.hpp"
#include "postgres/src/values.hpp"

#include "async/src/engine.hpp"
#include "check.hpp"
#include "fake_server.hpp"

#include <jumper/app/app.hpp>
#include <jumper/async/async.hpp>
#include <jumper/postgres/postgres.hpp>
#include <jumper/sql/driver.hpp>
#include <jumper/sql/sql.hpp>

#include <chrono>
#include <cstdlib>
#include <limits>
#include <stdexcept>
#include <thread>

using namespace jumper;
using namespace std::chrono_literals;
namespace inner = jumper::detail;

namespace {

using After = SqlAnswer::After;
using Kind = SqlFailure::Kind;
using fake::message;
const std::string password = "s3cret'\\ pass";

// ---- The address.

std::string why(std::string url, std::string user = "me") {
    std::string all;
    for (const Fault& one : inner::postgres_driver{}.check({url, std::move(user), password})) {
        CHECK_EQ(one.code.text(), "JUMPER-SQL-0016");
        all += (all.empty() ? "" : " ") + one.detail("why")->value;
        for (const std::string_view hidden : {std::string_view{"topsecret"}, std::string_view{password}}) {
            CHECK(one.reason.find(hidden) == std::string::npos && one.fix.find(hidden) == std::string::npos);
            for (const Fault::Detail& detail : one.details) CHECK(detail.value.find(hidden) == std::string::npos);
        }
    }
    return all;
}
void addresses() {
    const auto read = [](std::string_view url) {
        const auto made = inner::read_postgres_address({std::string(url), "me", {}});
        CHECK(made.faults.empty());
        return made.host + " " + made.port + " " + made.database + " " + made.application_name;
    };
    CHECK_EQ(read("postgresql://db:5433/shop?sslmode=disable"), "db 5433 shop ");
    CHECK_EQ(read("postgres://db/sh%6Fp%2Bx?application_name=a%20b&sslmode=disable"), "db 5432 shop+x a b");
    CHECK_EQ(read("postgresql://[::1]:1/a?sslmode=disable"), "::1 1 a ");
    CHECK_EQ(why("postgresql://db/a?sslmode=disable"), "");
    CHECK_EQ(why("postgresql://db/a?sslmode=disable", ""), "part");
    CHECK_EQ(why("mysql://db/a?sslmode=disable"), "form");
    CHECK_EQ(why("postgresql://me:topsecret@db/a?sslmode=disable"), "password");
    CHECK_EQ(why("postgresql://me:top?secret/topsecret@db/a"), "password");
    CHECK_EQ(why("postgresql://db/a?password=topsecret&sslmode=disable"), "parameter");
    CHECK_EQ(why("postgresql://db/a?topsecret&sslmode=disable"), "parameter");
    CHECK_EQ(why("postgresql://db/?sslmode=disable"), "part");
    CHECK_EQ(why("postgresql://db?sslmode=disable"), "part");
    CHECK_EQ(why("postgresql:///a?sslmode=disable"), "part");
    CHECK_EQ(why("postgresql://%2Ftmp/a?sslmode=disable"), "form"); // A folder: a socket of the machine.
    for (const std::string_view server : {"a,b", "db:0", "db:65536", "db:", "db:x", "[::1", "[::1]x", "d%0", "d%00b", "a%2Cb", "db:-1"}) CHECK_EQ(why("postgresql://" + std::string(server) + "/a?sslmode=disable"), "form");
    // No TLS in the slice: every address that asks for it stops, and so does one that says nothing.
    for (const std::string_view asks : {"", "?sslmode=prefer", "?sslmode=require", "?sslmode=verify-full", "?sslrootcert=x"}) CHECK_EQ(why("postgresql://db/a" + std::string(asks)), "parameter");
}
// `--jumper-check` and `Application::check()` ask the starter, and open nothing (D-88).
void a_check_of_the_address() {
    const auto check = [](std::string_view url) {
        std::string all;
        const Config with = Config::of({{"jumper.datasource.url", url}, {"jumper.datasource.username", "me"}, {"jumper.datasource.password", password}});
        for (const Fault& one : Application(with, starters::async, starters::sql, starters::postgres).check()) all += std::string(one.code.text()) + " " + one.detail("why")->value;
        return all;
    };
    CHECK_EQ(check("jdbc:postgresql://no-such-host.invalid/a?sslmode=disable"), "");
    CHECK_EQ(check("postgresql://me:topsecret@db/a"), "JUMPER-SQL-0016 password");
}
void this_computer() {
    for (const char* one : {"127.0.0.1", "127.9.8.7", "::1"}) CHECK(inner::is_this_computer(one));
    for (const char* one : {"128.0.0.1", "10.0.0.1", "::2", "127.0.0.1.evil.example", "localhost", ""}) CHECK(!inner::is_this_computer(one));
}
void put(const char* name, const char* value) {
#ifdef _WIN32
    _putenv_s(name, value);
#else
    if (*value == '\0') unsetenv(name);
    else setenv(name, value, 1);
#endif
}

// ---- Values.

void values() {
    using K = SqlValue::Kind;
    const auto sent = [](const auto& value) { return std::to_string(*inner::postgres_type_of(inner::sql_of(value))) + " " + inner::postgres_text_of(inner::sql_of(value)); };
    CHECK_EQ(sent(true), "16 t");
    CHECK_EQ(sent(-5), "23 -5");
    CHECK_EQ(sent(5LL), "20 5");
    CHECK_EQ(sent(0.1), "701 0.1");
    CHECK_EQ(sent(-std::numeric_limits<double>::infinity()), "701 -Infinity");
    CHECK_EQ(sent("a'b"), "25 a'b");
    SqlValue moment;
    moment.kind = K::timestamp;
    CHECK(!inner::postgres_type_of(moment)); // Not in the slice: refused, never guessed.
    const auto read = [](inner::postgres_type type, std::string_view text) {
        SqlValue value;
        if (!inner::read_postgres_value(inner::postgres_column("a", type), text, value)) return std::string("nonsense");
        return value.kind == K::integer || value.kind == K::boolean ? std::to_string(value.integer) : value.kind == K::real ? std::to_string(value.real) : value.text;
    };
    CHECK_EQ(read(16, "t"), "1");
    CHECK_EQ(read(20, "-9223372036854775808"), "-9223372036854775808");
    CHECK_EQ(read(1700, "10.50"), "10.50");
    CHECK_EQ(read(701, "-Infinity"), std::to_string(-std::numeric_limits<double>::infinity()));
    CHECK_EQ(read(999999, "x"), "x");
    for (const std::string_view bad : {"", "abc", "5x", " 5", "+5", "2147483648", "5.0"}) CHECK_EQ(read(23, bad), "nonsense");
    for (const std::string_view bad : {"", "x", "1e999", "nan"}) CHECK_EQ(read(701, bad), "nonsense");
    for (const std::string_view bad : {"", "true", "1"}) CHECK_EQ(read(16, bad), "nonsense");
    CHECK_EQ(read(25, "\xff\xfe"), "nonsense");
    CHECK_EQ(inner::postgres_column("a", 999999).type, "oid 999999");
}
void kinds_of_failure() {
    const std::pair<const char*, Kind> all[] = {{"23505", Kind::duplicate_key},     {"23503", Kind::broken_reference}, {"23001", Kind::broken_reference}, {"23514", Kind::broken_constraint},
                                                {"40P01", Kind::deadlock},          {"40001", Kind::serialization_failure}, {"57014", Kind::timeout},     {"55P03", Kind::timeout},
                                                {"22P02", Kind::value_refused},     {"08006", Kind::lost_connection},  {"25P03", Kind::lost_connection},  {"57P01", Kind::lost_connection},
                                                {"42601", Kind::statement_refused}, {"26000", Kind::statement_refused}, {"0A000", Kind::statement_refused}, {"28000", Kind::statement_refused},
                                                {"53200", Kind::other},             {"25P02", Kind::other},            {"", Kind::other}};
    for (const auto& [code, kind] : all) CHECK(inner::postgres_failure_kind(code) == kind);
}

// ---- A server that the test plays.

struct loops_only {
    loops_only() : app(Config::of({{"logging.level.root", "off"}, {"jumper.async.loops", "1"}}), starters::async) { app.start(); }
    template <class T> T wait(Task<T> task) { return app.component<EventLoops>().wait(std::move(task)); }
    Application app;
};
SqlAddress at(const fake::server& server) {
    return {"postgresql://127.0.0.1:" + std::to_string(server.port()) + "/shop?sslmode=disable&application_name=a%20test", "o'neil", password, std::size_t{64} << 20};
}

// Opens one, and hands it to the function, all on one loop.
template <class F> auto with_session(const fake::server& server, F function, std::size_t largest_answer = std::size_t{64} << 20) {
    loops_only on;
    return on.wait([](SqlAddress address, F call) -> std::invoke_result_t<F, SqlSession&> {
        inner::postgres_driver driver;
        const SqlOpened opened = co_await driver.open(std::move(address));
        if (!opened.session) throw std::runtime_error(opened.failure->said);
        co_return co_await call(*opened.session);
    }(
        [&] {
            SqlAddress to = at(server);
            to.max_answer_size = largest_answer;
            return to;
        }(),
        std::move(function)));
}
SqlAnswer one_statement(const fake::server& server, std::string text, std::vector<SqlValue> with = {}) {
    return with_session(server, [text = std::move(text), with = std::move(with)](SqlSession& on) { return on.run(text, with); });
}
void an_answer(fake::peer& one, const std::string&, const std::vector<std::string>& given) {
    one.send(message('2', "") + fake::columns({{"n", 23}, {"t", 25}}) + fake::row({"7", given.empty() ? "none" : given[0]}) + fake::message('C', fake::text("SELECT 1")) + fake::ready());
}

void a_statement() {
    fake::server server(an_answer);
    const std::string evil = "x'; drop table a; --";
    const SqlAnswer answer = one_statement(server, "select $1", {inner::sql_of(evil)});
    CHECK(!answer.failure);
    CHECK(answer.after == After::idle);
    CHECK_EQ(answer.rows.size(), 1u);
    CHECK_EQ(answer.rows[0][0].integer, 7);
    CHECK_EQ(answer.rows[0][1].text, evil); // It travelled beside the text.
    CHECK_EQ(answer.affected, 0);
}
void the_environment_decides_nothing() {
    const std::pair<const char*, const char*> all[] = {{"PGHOST", "elsewhere"},   {"PGHOSTADDR", "10.1.1.1"}, {"PGPORT", "1"},           {"PGDATABASE", "other"},     {"PGUSER", "other"},
                                                       {"PGPASSWORD", "other"},   {"PGSSLMODE", "require"},   {"PGOPTIONS", "-c a=b"},   {"PGAPPNAME", "other"},      {"PGCLIENTENCODING", "LATIN1"},
                                                       {"PGREQUIREAUTH", "gss"},  {"PGCONNECT_TIMEOUT", "x"}, {"PGSSLCERTMODE", "require"}, {"PGCHANNELBINDING", "require"}, {"PGTARGETSESSIONATTRS", "read-only"},
                                                       {"PGLOADBALANCEHOSTS", "x"}, {"PGSSLROOTCERT", "x"},   {"PGGSSENCMODE", "require"}, {"PGREQUIREPEER", "x"},     {"PGSSLNEGOTIATION", "direct"}};
    for (const auto& [name, value] : all) put(name, value);
    fake::server server(an_answer);
    const SqlAnswer answer = one_statement(server, "select");
    for (const auto& [name, value] : all) put(name, "");
    CHECK(!answer.failure);
    const std::string startup = server.startup();
    for (const std::string_view pair : {std::string_view("user\0o'neil\0", 12), std::string_view("database\0shop\0", 14), std::string_view("application_name\0a test\0", 24), std::string_view("client_encoding\0UTF8\0", 21)})
        CHECK(startup.find(pair) != std::string::npos);
    CHECK(startup.find("other") == std::string::npos && startup.find("a=b") == std::string::npos);
    CHECK_EQ(server.passwords.load(), 0);

    put("PGSERVICE", "x");
    CHECK_EQ(why("postgresql://db/a?sslmode=disable"), "environment");
    put("PGSERVICE", "");
}
void the_session_is_set_whatever_the_server_says() {
    fake::server server(an_answer, [](fake::peer& one) {
        one.send(message('R', fake::number(0)) + fake::setting("server_version", "17.0") + fake::setting("TimeZone", "America/New_York") + fake::setting("DateStyle", "ISO, YMD") +
                 fake::setting("client_encoding", "UTF8") + fake::setting("standard_conforming_strings", "on") + fake::ready());
    });
    // This server does not even do as it is told. So the login fails, and no moment goes out in the wrong zone.
    CHECK_THROWS(std::runtime_error, one_statement(server, "select"));
    CHECK_EQ(server.plain_statements().size(), 1u);
    CHECK_EQ(server.plain_statements().front(), "set TimeZone = 'UTC'");
}
void each_text_is_prepared_once() {
    fake::server server(an_answer);
    with_session(server, [](SqlSession& on) -> Task<int> {
        for (int turn = 0; turn < 5; ++turn) {
            co_await on.run("select $1", {inner::sql_of(turn)});
            co_await on.run("select $1 again", {inner::sql_of(turn)});
        }
        co_await on.run("select $1", {inner::sql_of("a text")}); // Another type is another statement.
        co_return 0;
    });
    CHECK_EQ(server.prepares.load(), 3);
    CHECK_EQ(server.runs.load(), 11);
}
void a_plan_that_the_server_lost() {
    static std::atomic<int> asked = 0; // An awaiting lambda captures nothing.
    std::atomic<char> state = 'I';
    std::atomic<const char*> lost = "\"jumper_1\"";
    fake::server server([&](fake::peer& one, const std::string& text, const std::vector<std::string>& given) {
        if (++asked == 1) one.send(fake::failure("26000", std::string("prepared statement ") + lost.load() + " does not exist") + fake::ready(state == 'T' ? 'E' : 'I'));
        else one.send(message('2', "") + fake::message('C', fake::text("BEGIN")) + fake::ready(state));
        static_cast<void>(text);
        static_cast<void>(given);
    });
    CHECK(!one_statement(server, "select").failure);
    CHECK_EQ(server.prepares.load(), 2);
    // Another name is a statement that the caller himself wanted to run.
    asked = 0, lost = "\"jumper_12\"";
    CHECK(one_statement(server, "select").failure);
    CHECK_EQ(server.prepares.load(), 3);
    // Inside a transaction the failure has ended the work before it too. So nothing is tried again, and the next use prepares.
    lost = "\"jumper_2\"", state = 'T';
    asked = 1;
    const SqlAnswer second = with_session(server, [](SqlSession& on) -> Task<SqlAnswer> {
        co_await on.run("begin", {});
        asked = 0;
        SqlAnswer refused = co_await on.run("select", {});
        CHECK(!(co_await on.run("select", {})).failure);
        co_return refused;
    });
    CHECK(second.failure && second.failure->sqlstate == "26000");
    CHECK(second.after == After::failed_transaction);
    CHECK_EQ(server.prepares.load(), 6);
}
// The server says where a failure came from in words of its own, and in its language. Only what is surely not from inside is sent again.
void where_a_refusal_came_from() {
    struct one_place {
        const char* context;
        int runs; // Of the two calls.
    };
    for (const one_place& place : {one_place{"", 3}, {"unnamed portal with parameters: $1 = '7'", 3}, {"unbenanntes Portal mit Parametern: $1 = '7'", 2},
                                   {"SQL statement \"execute x\"\nunnamed portal with parameters: $1 = '7'", 2}}) {
        fake::server* itself = nullptr;
        fake::server server([&](fake::peer& to, const std::string& text, const std::vector<std::string>& given) {
            if (itself->runs > 1) return an_answer(to, text, given);
            const std::string context = *place.context == 0 ? std::string{} : "W" + fake::text(place.context);
            to.send(fake::failure("0A000", "cached plan must not change result type", "ERROR", context + "R" + fake::text("RevalidateCachedQuery")) + fake::ready());
        });
        itself = &server;
        with_session(server, [](SqlSession& on) -> Task<int> {
            co_await on.run("select $1", {inner::sql_of(7)});
            CHECK(!(co_await on.run("select $1", {inner::sql_of(7)})).failure);
            co_return 0;
        });
        CHECK_EQ(server.runs.load(), place.runs);
        CHECK_EQ(server.prepares.load(), 2); // It is forgotten each time.
    }
}
// The server may have made the statement in the moment before the request to give up came.
void a_statement_that_timed_out_while_it_was_prepared() {
    fake::server server(an_answer);
    server.next_prepare_times_out = true;
    const SqlAnswer first = with_session(server, [](SqlSession& on) -> Task<SqlAnswer> {
        SqlAnswer refused = co_await on.run("select", {});
        CHECK(!(co_await on.run("select", {})).failure);
        co_return refused;
    });
    CHECK(first.failure && first.failure->kind == Kind::timeout);
    CHECK((server.closed() == std::vector<std::string>{"jumper_1"}));
}
void more_texts_than_a_connection_keeps() {
    fake::server server(an_answer);
    with_session(server, [](SqlSession& on) -> Task<int> {
        for (int turn = 0; turn < 256; ++turn) co_await on.run("select " + std::to_string(turn), {});
        co_await on.run("select 0", {});
        co_await on.run("select 256", {}); // `select 1` was unused longest.
        co_await on.run("select 0", {});
        co_await on.run("select 1", {});
        co_return 0;
    });
    CHECK_EQ(server.runs.load(), 260);
    CHECK_EQ(server.prepares.load(), 258);
    CHECK((server.closed() == std::vector<std::string>{"jumper_2", "jumper_3"}));
}

void a_server_that_lies() {
    const std::string head = message('2', "") + fake::columns({{"n", 23}});
    const std::string half = fake::row({"12345"}).substr(0, 9);
    struct lie {
        const char* name;
        std::string says;
        bool closes;
    };
    std::string wrong_length = fake::row({"7"});
    wrong_length[10] = 100; // The value is longer than its message.
    std::string wrong_count = fake::row({"7"});
    wrong_count[6] = 3;
    std::string no_utf8 = message('2', "") + fake::columns({{"t", 25}}) + fake::row({"\xff"}) + fake::message('C', fake::text("SELECT 1")) + fake::ready();
    const lie all[] = {{"a value that is none", head + fake::row({"abc"}) + fake::message('C', fake::text("SELECT 1")) + fake::ready(), false},
                       {"a number that is too large", head + fake::row({"99999999999"}) + fake::message('C', fake::text("SELECT 1")) + fake::ready(), false},
                       {"no UTF-8", no_utf8, false},
                       {"bytes of no protocol", "HTTP/1.1 400 Bad Request\r\n\r\n", false},
                       {"a value beyond its message", head + wrong_length + fake::message('C', fake::text("SELECT 1")) + fake::ready(), false},
                       {"another number of values", head + wrong_count + fake::message('C', fake::text("SELECT 1")) + fake::ready(), false},
                       {"a row before its columns", message('2', "") + fake::row({"7"}) + fake::ready(), false},
                       {"a length below zero", head + "D" + fake::number(0xffffffff) + "xx", false},
                       {"a message of a kind that is none", head + message('?', "x") + fake::ready(), false},
                       {"an end in the middle of a row", head + half, true},
                       {"an end before the answer", "", true},
                       {"an end after the rows", head + fake::row({"7"}), true},
                       {"a farewell", fake::failure("57P01", "terminating connection due to administrator command", "FATAL"), true}};
    for (const lie& one : all) {
        fake::server server([&one](fake::peer& to, const std::string&, const std::vector<std::string>&) {
            to.send(one.says);
            if (one.closes) throw std::runtime_error("closes");
        });
        const auto began = std::chrono::steady_clock::now();
        const SqlAnswer answer = one_statement(server, "select");
        const bool holds = answer.failure && answer.failure->kind == Kind::lost_connection && answer.after == After::lost && answer.rows.empty();
        const std::string got = answer.failure ? std::to_string(static_cast<int>(answer.failure->kind)) + " " + answer.failure->said : std::string("no failure");
        check::that(holds, (std::string(one.name) + ": " + got).c_str(), __FILE__, __LINE__);
        const bool reported = std::string_view(one.name) == "a farewell";
        check::that(answer.failure && answer.failure->answered == reported, one.name, __FILE__, __LINE__);
        CHECK(std::chrono::steady_clock::now() - began < 2s);
    }
}
void an_answer_without_end() {
    fake::server server([](fake::peer& to, const std::string&, const std::vector<std::string>&) {
        to.send(message('2', "") + fake::columns({{"t", 25}}));
        const std::string many = [] {
            std::string made;
            for (int at = 0; at < 100; ++at) made += fake::row({std::string(10000, 'x')});
            return made;
        }();
        for (;;) to.send(many);
    });
    const SqlAnswer answer = one_statement(server, "select");
    CHECK(answer.failure && answer.failure->kind == Kind::answer_too_large && !answer.failure->answered);
    CHECK(answer.after == After::lost);
    CHECK(answer.rows.empty());
}
// The limit counts while the rows arrive, and not only after many of them.
void large_rows_stop_at_the_limit() {
    std::atomic<int> sent = 0;
    fake::server server([&](fake::peer& to, const std::string&, const std::vector<std::string>&) {
        to.send(message('2', "") + fake::columns({{"t", 25}}));
        const std::string row = fake::row({std::string(2'000'000, 'x')});
        for (int at = 0; at < 250; ++at, ++sent) to.send(row);
        to.send(message('C', fake::text("SELECT 250")) + fake::ready());
    });
    const SqlAnswer answer = one_statement(server, "select");
    CHECK(answer.failure && answer.failure->kind == Kind::answer_too_large && answer.after == After::lost);
    CHECK(sent < 75); // 32 rows are 64 MB. The rest is in one piece of the client library, and in the system.
}
// The driver looks after each 16 rows (postgres.hpp). This server sends no row more, and waits.
void sixteen_rows_are_counted_at_once() {
    fake::server server([](fake::peer& to, const std::string&, const std::vector<std::string>&) {
        std::string rows;
        for (int at = 0; at < 16; ++at) rows += fake::row({std::string(1000, 'x')});
        to.send(message('2', "") + fake::columns({{"t", 25}}) + rows);
        to.wait_until_gone();
    });
    const SqlAnswer answer = with_session(server, [](SqlSession& on) { return with_timeout(5s, on.run("select", {})); }, 10'000);
    CHECK(answer.failure && answer.failure->kind == Kind::answer_too_large);
}
// A row costs memory of its own, also when it has no column.
void rows_without_a_column_stop_at_the_limit() {
    std::atomic<int> sent = 0;
    fake::server server([&](fake::peer& to, const std::string&, const std::vector<std::string>&) {
        to.send(message('2', "") + fake::columns({}));
        std::string many;
        for (int at = 0; at < 100'000; ++at) many += fake::row({});
        for (int at = 0; at < 60; ++at, ++sent) to.send(many);
        to.send(message('C', fake::text("SELECT 6000000")) + fake::ready());
    });
    const SqlAnswer answer = one_statement(server, "select");
    CHECK(answer.failure && answer.failure->kind == Kind::answer_too_large && answer.after == After::lost);
    CHECK(answer.rows.empty());
    CHECK(sent < 60); // 2.8 million rows are 64 MB.
}
void a_refusal_leaves_the_transaction_as_it_is() {
    fake::server server([](fake::peer& one, const std::string&, const std::vector<std::string>&) { one.send(message('2', "") + message('C', fake::text("BEGIN")) + fake::ready('T')); });
    const SqlAnswer answer = with_session(server, [](SqlSession& on) -> Task<SqlAnswer> {
        co_await on.run("begin", {});
        co_return co_await on.run("select", std::vector<SqlValue>(65536, inner::sql_of(1)));
    });
    CHECK(answer.failure && answer.failure->kind == Kind::statement_refused);
    CHECK(answer.after == After::in_transaction);
}
void a_stream_is_refused() {
    fake::server server([](fake::peer& to, const std::string&, const std::vector<std::string>&) { to.send(message('2', "") + message('G', std::string(1, '\0') + fake::number(0, 2))); });
    const SqlAnswer answer = one_statement(server, "copy a from stdin");
    CHECK(answer.failure && answer.failure->kind == Kind::statement_refused && answer.failure->answered);
    CHECK(answer.after == After::lost);
}
void a_server_that_hangs_in_a_row() {
    fake::server server([](fake::peer& to, const std::string&, const std::vector<std::string>&) {
        to.send(message('2', "") + fake::columns({{"t", 25}}) + fake::row({"12345"}).substr(0, 9));
        to.wait_until_gone();
    });
    // The wait ends when the pool gives the session up, and the loop runs on meanwhile.
    CHECK_THROWS(DeadlineExceeded, with_session(server, [](SqlSession& on) { return with_timeout(50ms, on.run("select", {})); }));
}
void a_request_to_give_up() {
    std::atomic<fake::server*> itself = nullptr;
    fake::server server([&](fake::peer& to, const std::string&, const std::vector<std::string>&) {
        while (itself.load()->cancels == 0) std::this_thread::sleep_for(1ms);
        to.send(fake::failure("57014", "canceling statement due to user request") + fake::ready());
    });
    itself = &server;
    with_session(server, [](SqlSession& on) -> Task<int> {
        SqlAnswer answer;
        bool taken = false;
        const auto runs = [](SqlSession& of, SqlAnswer& into) -> Task<> { into = co_await of.run("select", {}); };
        const auto asks = [](SqlSession& of, bool& into) -> Task<> {
            co_await sleep_for(20ms);
            into = co_await of.give_up();
        };
        co_await all(runs(on, answer), asks(on, taken));
        CHECK(taken);
        CHECK(answer.failure && answer.failure->kind == Kind::timeout && answer.failure->answered);
        CHECK(answer.after == After::idle);
        co_return 0;
    });
    // A server that takes the request and does not close: nobody knows whether it is still on its way.
    server.cancel_hangs = true;
    CHECK_THROWS(DeadlineExceeded, with_session(server, [](SqlSession& on) { return with_timeout(50ms, on.give_up()); }));
}
// The pool may ask from another thread than the one that runs the statement. The sanitizer for threads looks at both tests.
struct two_loops {
    Application app;
    EventLoops* loops;
    std::optional<TaskScope> work;
    SqlOpened opened;
    SqlAnswer answer;
    bool taken = false;

    explicit two_loops(fake::server& server) : app(Config::of({{"logging.level.root", "off"}, {"jumper.async.loops", "2"}}), starters::async), to_(at(server)) {
        app.start();
        loops = &app.component<EventLoops>();
        work.emplace(*loops);
    }
    ~two_loops() {
        opened.session.reset(); // Nothing runs on it any more.
        work->stop(1s);
    }
    void open() {
        Completion<> done;
        on_loop(0, [](SqlAddress address, SqlOpened& into, Completion<> is_open) -> Task<> {
            inner::postgres_driver driver;
            into = co_await driver.open(std::move(address));
            is_open.complete();
        }(to_, opened, done));
        loops->wait([](Completion<> one) -> Task<> { co_await one.wait(); }(done));
    }
    void run_and_give_up() {
        Completion<> ended, asked;
        on_loop(0, [](SqlSession& on, SqlAnswer& into, Completion<> done) -> Task<> {
            into = co_await on.run("select", {});
            done.complete();
        }(*opened.session, answer, ended));
        on_loop(1, [](SqlSession& on, bool& into, Completion<> done) -> Task<> {
            co_await sleep_for(2ms);
            into = co_await on.give_up();
            done.complete();
        }(*opened.session, taken, asked));
        loops->wait([](Completion<> one, Completion<> other) -> Task<> {
            co_await one.wait();
            co_await other.wait();
        }(ended, asked));
    }

private:
    SqlAddress to_;
    void on_loop(std::size_t loop, Task<> task) { CHECK(inner::start_in(*work, std::move(task), *loops->state().loops[loop])); }
};
void a_request_to_give_up_from_another_thread() {
    std::atomic<fake::server*> itself = nullptr;
    fake::server server([&](fake::peer& to, const std::string&, const std::vector<std::string>&) {
        // One request for each run. It may come before this thread gets its turn. The pause keeps the answer far from the limit.
        to.send(message('2', "") + fake::columns({{"t", 25}}));
        for (const fake::server& all = *itself.load(); all.cancels < all.runs; std::this_thread::sleep_for(50us)) to.send(fake::row({"some text"}));
        to.send(fake::failure("57014", "canceling statement due to user request") + fake::ready());
    });
    itself = &server;
    two_loops on(server);
    on.open();
    for (int turn = 0; turn < 20; ++turn) {
        on.run_and_give_up();
        CHECK(on.taken);
        CHECK(on.answer.failure && on.answer.failure->kind == Kind::timeout && on.answer.after == After::idle);
    }
}
// The client library then closes its socket and clears what it knows of it. Making the request reads the same place.
void a_request_to_give_up_while_the_connection_ends() {
    fake::server server([](fake::peer& to, const std::string&, const std::vector<std::string>&) {
        to.send(message('2', ""));
        std::this_thread::sleep_for(2ms);
        throw std::runtime_error("the server goes away");
    });
    two_loops on(server);
    for (int turn = 0; turn < 20; ++turn) {
        on.open();
        on.run_and_give_up();
        CHECK(on.answer.failure && on.answer.after == After::lost);
    }
}
void a_connection_that_closed_while_idle() {
    std::atomic<int> says = 0;
    fake::server server([&](fake::peer& to, const std::string& text, const std::vector<std::string>& given) {
        an_answer(to, text, given);
        if (says == 1) to.send(fake::setting("TimeZone", "UTC") + message('N', "SNOTICE" + std::string(1, '\0') + "Mhello" + std::string(2, '\0')));
        if (says == 2) to.send(fake::failure("57P01", "shutting down", "FATAL"));
        if (says == 2) throw std::runtime_error("closes");
        if (says == 3) to.send(fake::row({"nobody asked"}));
    });
    const auto stands = [&](int what) {
        says = what;
        return with_session(server, [](SqlSession& on) -> Task<bool> {
            const bool before = on.usable();
            CHECK(before);
            co_await on.run("select", {});
            co_await sleep_for(50ms);
            co_return on.usable();
        });
    };
    CHECK(stands(0));
    CHECK(stands(1)); // A notice and a setting are no reason.
    CHECK(!stands(2));
    CHECK(!stands(3)); // A server that answers out of turn would answer the next statement with the rest.
}

// ---- The login.

SqlFailure login_failure(const fake::server& server, std::string url = {}) {
    loops_only on;
    SqlAddress address = at(server);
    if (!url.empty()) address.url = std::move(url);
    return on.wait([](SqlAddress where) -> Task<SqlFailure> {
        inner::postgres_driver driver;
        const SqlOpened opened = co_await driver.open(std::move(where));
        CHECK(!opened.session && opened.failure && opened.failure->kind == Kind::cannot_connect);
        co_return opened.failure.value_or(SqlFailure{});
    }(std::move(address)));
}
void logins_that_fail() {
    const auto nothing = [](fake::peer&, const std::string&, const std::vector<std::string>&) {};
    {
        fake::server server(nothing, [](fake::peer& one) { one.send(fake::failure("28P01", "password authentication failed for user \"o'neil\"", "FATAL")); });
        const SqlFailure failed = login_failure(server);
        CHECK_EQ(failed.stage, "login");
        CHECK(failed.said.find("password authentication failed") != std::string::npos);
        CHECK(failed.said.find(password) == std::string::npos);
    }
    {
        fake::server server(nothing, [](fake::peer& one) { one.send("HTTP/1.1 400 Bad Request\r\n\r\n"); });
        CHECK(!login_failure(server).said.empty());
    }
    {
        fake::server server(nothing, [](fake::peer&) { throw std::runtime_error("closes"); });
        CHECK(!login_failure(server).said.empty());
    }
    {
        std::string free;
        { free = std::to_string(fake::server(nothing).port()); }
        fake::server server(nothing);
        const SqlFailure failed = login_failure(server, "postgresql://127.0.0.1:" + free + "/a?sslmode=disable");
        CHECK_EQ(failed.stage, "connect");
        CHECK_EQ(login_failure(server, "postgresql://no-such-host.invalid/a?sslmode=disable").stage, "address");
    }
    {
        fake::server server(nothing, [](fake::peer& one) { one.wait_until_gone(); });
        loops_only on;
        CHECK_THROWS(DeadlineExceeded, on.wait([](SqlAddress address) -> Task<bool> {
            inner::postgres_driver driver;
            const SqlOpened opened = co_await with_timeout(50ms, driver.open(std::move(address)));
            co_return opened.session != nullptr;
        }(at(server))));
    }
}
// Only the address decides: the server of the test is on this computer, so the rule for the others is read from the string.
void the_plain_password() {
    inner::postgres_address where;
    where.host = "db";
    where.database = "a";
    const auto told = [&](const std::vector<std::string>& ips) { return inner::postgres_connection_string(where, ips, "me", "it's\\"); };
    CHECK(told({"127.0.0.1"}).find("require_auth='password,") != std::string::npos);
    CHECK(told({"10.0.0.1"}).find("require_auth='md5,scram-sha-256,none'") != std::string::npos);
    CHECK(told({"127.0.0.1", "10.0.0.1"}).find("require_auth='md5,") != std::string::npos); // One of them is somebody else.
    CHECK(told({"10.0.0.1"}).find("password='it\\'s\\\\'") != std::string::npos);
    CHECK(told({"10.0.0.1", "10.0.0.2"}).find("hostaddr='10.0.0.1,10.0.0.2'") != std::string::npos);
    CHECK(told({"10.0.0.1"}).find("service=") == std::string::npos);

    fake::server server(an_answer, [](fake::peer& one) {
        one.send(message('R', fake::number(3)));
        const auto [type, body] = one.next();
        if (type != 'p' || body != fake::text(password)) one.send(fake::failure("28P01", "wrong", "FATAL"));
        else one.send(fake::welcome());
    });
    CHECK(!one_statement(server, "select").failure);
}
void the_pool_and_the_driver_together() {
    fake::server server(an_answer);
    Application app(Config::of({{"logging.level.root", "off"},
                                {"jumper.datasource.url", "jdbc:postgresql://127.0.0.1:" + std::to_string(server.port()) + "/shop?sslmode=disable"},
                                {"jumper.datasource.username", "me"},
                                {"jumper.datasource.password", password}}),
                    starters::async, starters::sql, starters::postgres);
    app.start();
    const auto read = [](const SqlRow& row) { return row.get<std::string>("t"); };
    CHECK_EQ(app.component<SqlClient>().sql("select :x").param("x", "hello").query(read).single(), "hello");
    app.stop();
}

} // namespace

int main(int argc, char** argv) {
    return check::run(argc, argv,
                      {{"addresses", addresses},
                       {"a check of the address", a_check_of_the_address},
                       {"this computer", this_computer},
                       {"values", values},
                       {"kinds of failure", kinds_of_failure},
                       {"a statement", a_statement},
                       {"the environment decides nothing", the_environment_decides_nothing},
                       {"the session is set whatever the server says", the_session_is_set_whatever_the_server_says},
                       {"each text is prepared once", each_text_is_prepared_once},
                       {"a plan that the server lost", a_plan_that_the_server_lost},
                       {"where a refusal came from", where_a_refusal_came_from},
                       {"a statement that timed out while it was prepared", a_statement_that_timed_out_while_it_was_prepared},
                       {"sixteen rows are counted at once", sixteen_rows_are_counted_at_once},
                       {"more texts than a connection keeps", more_texts_than_a_connection_keeps},
                       {"a server that lies", a_server_that_lies},
                       {"an answer without end", an_answer_without_end},
                       {"large rows stop at the limit", large_rows_stop_at_the_limit},
                       {"rows without a column stop at the limit", rows_without_a_column_stop_at_the_limit},
                       {"a refusal leaves the transaction as it is", a_refusal_leaves_the_transaction_as_it_is},
                       {"a stream is refused", a_stream_is_refused},
                       {"a server that hangs in a row", a_server_that_hangs_in_a_row},
                       {"a request to give up", a_request_to_give_up},
                       {"a request to give up from another thread", a_request_to_give_up_from_another_thread},
                       {"a request to give up while the connection ends", a_request_to_give_up_while_the_connection_ends},
                       {"a connection that closed while idle", a_connection_that_closed_while_idle},
                       {"logins that fail", logins_that_fail},
                       {"the plain password", the_plain_password},
                       {"the pool and the driver together", the_pool_and_the_driver_together}});
}
