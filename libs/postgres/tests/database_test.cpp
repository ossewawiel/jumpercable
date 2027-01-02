// The pool, the driver and a real PostgreSQL. It needs one that the test may write to:
//   JUMPER_TEST_POSTGRES=postgresql://127.0.0.1:5432/fruits?sslmode=disable JUMPER_TEST_USER=... JUMPER_TEST_PASSWORD=...
// Without the first one it says that it was skipped. It makes a schema of its own, and drops it.
#include "sql/src/pool.hpp"

#include "check.hpp"

#include <jumper/app/app.hpp>
#include <jumper/async/async.hpp>
#include <jumper/postgres/postgres.hpp>
#include <jumper/sql/sql.hpp>

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <thread>

using namespace jumper;
using namespace std::chrono_literals;
namespace inner = jumper::detail;

namespace {

std::string variable(const char* name) {
#ifdef _WIN32
    char* value = nullptr;
    std::size_t size = 0;
    if (_dupenv_s(&value, &size, name) != 0 || value == nullptr) return {};
    const std::string made = value;
    std::free(value);
    return made;
#else
    const char* const value = std::getenv(name);
    return value == nullptr ? "" : value;
#endif
}

struct program {
    explicit program(std::initializer_list<std::pair<std::string_view, std::string_view>> more = {})
        : app(Config::of({{"logging.level.root", "off"},
                          {"jumper.async.loops", "2"},
                          {"jumper.datasource.url", variable("JUMPER_TEST_POSTGRES")},
                          {"jumper.datasource.username", variable("JUMPER_TEST_USER")},
                          {"jumper.datasource.password", variable("JUMPER_TEST_PASSWORD")},
                          {"jumper.datasource.hikari.maximum-pool-size", "4"}})
                  .with(more),
              starters::async, starters::sql, starters::postgres) {
        app.start();
        db().sql("create schema if not exists jumper_test").update();
        db().sql("drop table if exists jumper_test.lines, jumper_test.fruits").update();
        db().sql("create table jumper_test.fruits (id bigint primary key, name varchar(20) unique not null, description text, stock int not null default 0 check (stock >= 0))").update();
        db().sql("create table jumper_test.lines (fruit_id bigint not null references jumper_test.fruits, store int not null, price numeric(12,2) not null, primary key (fruit_id, store))").update();
        db().sql("insert into jumper_test.fruits values (1, 'Apple', null, 3), (2, 'Pear', 'green', 0)").update();
    }
    ~program() {
        db().sql("drop schema jumper_test cascade").update();
        app.stop();
    }
    SqlClient& db() { return app.component<SqlClient>(); }
    AwaitingSqlClient& waiting_db() { return app.component<AwaitingSqlClient>(); }
    EventLoops& loops() { return app.component<EventLoops>(); }
    inner::sql_pool::numbers numbers() { return app.component<inner::sql_pool>().look(); }
    long long count(const char* of = "fruits") {
        return db().sql(std::string_view(of) == "lines" ? Sql{"select count(*) from jumper_test.lines"} : Sql{"select count(*) from jumper_test.fruits"}).query<long long>().single();
    }
    Application app;
};
bool soon(const std::function<bool()>& holds) {
    for (int at = 0; at < 5000 && !holds(); ++at) std::this_thread::sleep_for(1ms);
    return holds();
}
template <class F> std::string why(F&& call, const char* name = "sqlstate") {
    try {
        call();
    } catch (const Error& failed) {
        const auto* found = failed.faults().front().detail(name);
        return std::string(failed.code().text()) + " " + (found ? found->value : "(absent)");
    }
    return "(no failure)";
}

struct Fruit {
    long long id = 0;
    std::string name;
    std::optional<std::string> description;
    int stock = 0;
};
constexpr auto describe(type<Fruit>) { return fields(field<&Fruit::id>(), field<&Fruit::name>(), field<&Fruit::description>(), field<&Fruit::stock>()); }

void rows() {
    program one;
    const auto all = one.db().sql("select * from jumper_test.fruits order by id").query<Fruit>().list();
    CHECK_EQ(all.size(), 2u);
    CHECK_EQ(all[0].name, "Apple");
    CHECK(!all[0].description);
    CHECK_EQ(all[1].description.value_or(""), "green");
    CHECK_EQ(one.db().sql("insert into jumper_test.fruits values (:id, :name, :description, :stock)").param_source(Fruit{3, "Plum", "", 9}).update(), 1);
    CHECK_EQ(one.db().sql("update jumper_test.fruits set stock = stock where id in (:ids)").param("ids", std::vector<long long>{1, 3, 99}).update(), 2);
    CHECK_EQ(one.db().sql("select 1").update(), 0); // It wrote nothing.
    CHECK_EQ(one.db().sql("select :a::numeric + 0.05").param("a", "10.45").query<std::string>().single(), "10.50");
    CHECK_EQ(one.db().sql("select :a::float8").param("a", 0.1).query<double>().single(), 0.1);
    CHECK_EQ(one.db().sql("select :a::bool").param("a", true).query<bool>().single(), true);
    // More rows than the driver takes at one time.
    const auto many = one.db().sql("select generate_series(1, :n)").param("n", 10000).query<int>().list();
    CHECK_EQ(many.size(), 10000u);
    CHECK_EQ(many.back(), 10000);
    CHECK_EQ(why([&] { return one.db().sql("select now()::date").query<std::string>().single(); }, "column_type"), "JUMPER-SQL-0002 date");
}
void a_value_never_becomes_sql() {
    program one;
    for (const std::string evil : {"'; drop table jumper_test.lines; --", "\\'; select 1; --", "$1", ":id", "/* ", "\"", "\xc3\xa9\xe2\x82\xac"}) {
        CHECK_EQ(one.db().sql("select :a").param("a", evil).query<std::string>().single(), evil);
        CHECK_EQ(one.db().sql("select count(*) from jumper_test.fruits where name = :a").param("a", evil).query<long long>().single(), 0);
    }
    CHECK_EQ(one.count("lines"), 0);
}
void failures_have_their_codes() {
    program one;
    SqlClient& db = one.db();
    const auto error = CHECK_THROWS(Error, db.sql("insert into jumper_test.fruits values (9, 'Pear', null, 0)").update());
    CHECK(error && error->code() == codes::duplicate_key);
    CHECK(error && error->faults().front().detail("constraint")->value == "fruits_name_key");
    CHECK(error && error->report().find("(Pear)") == std::string::npos); // The line that repeats the row is left out.
    CHECK_EQ(why([&] { db.sql("insert into jumper_test.lines values (77, 1, 1)").update(); }), "JUMPER-SQL-0006 23503");
    CHECK_EQ(why([&] { db.sql("update jumper_test.fruits set stock = -1").update(); }), "JUMPER-SQL-0007 23514");
    CHECK_EQ(why([&] { db.sql("select from from").update(); }), "JUMPER-SQL-0013 42601");
    CHECK_EQ(why([&] { db.sql("select 1; select 2").update(); }), "JUMPER-SQL-0013 42601"); // One statement, and never two.
    CHECK_EQ(why([&] { db.sql("select :a::uuid").param("a", "abc").update(); }), "JUMPER-SQL-0017 22P02");
    CHECK_EQ(why([&] { db.sql("select :a").param("a", "\xff").update(); }), "JUMPER-SQL-0017 22021");
    CHECK_EQ(why([&] { db.sql("copy jumper_test.fruits to stdout").update(); }, "answered"), "JUMPER-SQL-0013 yes");
    CHECK_EQ(one.count(), 2);
}
void a_transaction() {
    program one;
    const auto change = [&](bool fails) {
        const SqlConnection kept = one.db().connection();
        kept.sql("begin").update();
        kept.sql("select id from jumper_test.fruits where id = 1 for update").update();
        kept.sql("delete from jumper_test.lines where fruit_id = 1").update();
        kept.sql("insert into jumper_test.lines (fruit_id, store, price) select 1, p.store, p.price from jsonb_to_recordset(:prices::jsonb) as p(store int, price numeric)")
            .param("prices", fails ? R"([{"store":1,"price":1},{"store":1,"price":2}])" : R"([{"store":1,"price":1.25},{"store":2,"price":2}])")
            .update();
        kept.sql("commit").update();
    };
    change(false);
    CHECK_EQ(one.count("lines"), 2);
    CHECK_EQ(why([&] { change(true); }), "JUMPER-SQL-0005 23505");
    CHECK_EQ(one.count("lines"), 2); // The old ones are back: the delete was undone.
    CHECK(soon([&] { return one.numbers().in_use == 0; }));

    SqlConnection kept = one.db().connection();
    kept.sql("begin").update();
    CHECK_EQ(why([&] { kept.sql("select 1 / 0").update(); }), "JUMPER-SQL-0017 22012");
    CHECK_EQ(why([&] { kept.sql("commit").update(); }, "why"), "JUMPER-SQL-0004 failed_transaction");
    kept.sql("rollback").update();
    kept.sql("begin").update();
    kept.sql("savepoint a").update();
    CHECK_EQ(why([&] { kept.sql("select 1 / 0").update(); }), "JUMPER-SQL-0017 22012");
    kept.sql("rollback to savepoint a").update(); // Whole again.
    kept.sql("commit").update();
}
void what_a_kept_connection_leaves_behind() {
    program one({{"jumper.datasource.hikari.maximum-pool-size", "1"}});
    {
        const SqlConnection kept = one.db().connection();
        kept.sql("set time zone 'America/New_York'").update();
        kept.sql("set search_path to jumper_test").update();
        kept.sql("create temporary table mine (a int)").update();
        kept.sql("begin").update();
        kept.sql("update fruits set stock = 77").update();
    }
    CHECK_EQ(one.db().sql("show time zone").query<std::string>().single(), "UTC");
    CHECK_EQ(one.db().sql("select count(*) from pg_class where relname = 'mine'").query<long long>().single(), 0);
    CHECK_EQ(one.db().sql("select max(stock) from jumper_test.fruits").query<int>().single(), 3);
    CHECK_EQ(why([&] { one.db().sql("begin").update(); }, "why"), "JUMPER-SQL-0004 transaction_left_open");
    CHECK_EQ(one.db().sql("select count(*) from pg_stat_activity where application_name = '' and state like 'idle in%'").query<long long>().single(), 0);
}
void prepared_once_for_each_connection() {
    program one({{"jumper.datasource.hikari.maximum-pool-size", "1"}});
    for (int turn = 0; turn < 4; ++turn) one.db().sql("select 'counted', :n").param("n", turn).update();
    const auto kept = [&] { return one.db().sql("select count(*) from pg_prepared_statements where statement like 'select ''counted''%'").query<long long>().single(); };
    CHECK_EQ(kept(), 1);
    CHECK_EQ(one.db().sql("select generic_plans + custom_plans from pg_prepared_statements where statement like 'select ''counted''%'").query<long long>().single(), 4);
    // A kept connection that goes back keeps them too.
    { const SqlConnection back = one.db().connection(); }
    CHECK(soon([&] { return one.numbers().in_use == 0; }));
    one.db().sql("select 'counted', :n").param("n", 4).update();
    CHECK_EQ(one.db().sql("select generic_plans + custom_plans from pg_prepared_statements where statement like 'select ''counted''%'").query<long long>().single(), 5);
    // A table that changes its columns takes the plan away. The caller does not notice.
    one.db().sql("select * from jumper_test.lines").update();
    one.db().sql("alter table jumper_test.lines add column more int").update();
    one.db().sql("select * from jumper_test.lines").update();
    one.db().sql("deallocate all").update(); // And so does a server that forgets them, such as one behind a proxy.
    CHECK_EQ(one.count(), 2);
}
// A text from quotes has no way to hold a number, so a test that needs many texts joins digits.
Sql digits(int number) {
    static constexpr Sql all[] = {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9"};
    const Sql last = all[number % 10];
    return number < 10 ? last : digits(number / 10) + last;
}
long long times_prepared(const SqlConnection& on, std::string_view text) {
    return on.sql("select count(*) from pg_prepared_statements where statement = :text").param("text", text).query<long long>().single();
}
void one_text_more_than_a_connection_keeps() {
    program one;
    const SqlConnection kept = one.db().connection();
    const auto all = [&] { return kept.sql("select count(*) from pg_prepared_statements").query<long long>().single(); };
    const auto select = [&](int number) { return kept.sql(Sql{"select "} + digits(number)).query<int>().single(); };
    all();
    times_prepared(kept, "");
    for (int number = 0; number < 254; ++number) CHECK_EQ(select(number), number);
    CHECK_EQ(all(), 256);
    times_prepared(kept, "");
    select(0);
    CHECK_EQ(select(254), 254); // The 257th. `select 1` was unused longest.
    CHECK_EQ(all(), 256);
    CHECK_EQ(times_prepared(kept, "select 1"), 0);
    CHECK_EQ(times_prepared(kept, "select 0") + times_prepared(kept, "select 2") + times_prepared(kept, "select 254"), 3);
    CHECK_EQ(select(1), 1);
    CHECK_EQ(all(), 256);
}
void a_table_that_changes() {
    program one;
    const SqlConnection kept = one.db().connection();
    static constexpr Sql read{"select * from jumper_test.lines"};
    auto change = [&, number = 0]() mutable { one.db().sql(Sql{"alter table jumper_test.lines add column c"} + digits(++number) + " int").update(); };
    kept.sql(read).update();
    change();
    kept.sql(read).update(); // Outside a transaction the caller sees nothing.
    CHECK_EQ(times_prepared(kept, read.text()), 1); // The old one is closed.
    change();
    kept.sql("begin").update();
    CHECK_EQ(why([&] { kept.sql(read).update(); }), "JUMPER-SQL-0013 0A000");
    kept.sql("rollback").update();
    kept.sql("begin").update();
    kept.sql(read).update(); // One failed transaction, and no more.
    kept.sql("commit").update();
    CHECK_EQ(times_prepared(kept, read.text()), 1);
}
// Then the server names the values, also for a statement that never began.
void a_table_that_changes_where_errors_show_the_values() {
    program one;
    one.db().sql("create sequence jumper_test.runs").update();
    one.db().sql("create function jumper_test.runs_text(what text) returns int language plpgsql as $$ begin perform nextval('jumper_test.runs'); execute what; return 1; end $$").update();
    const SqlConnection kept = one.db().connection();
    kept.sql("set log_parameter_max_length_on_error = -1").update();
    static constexpr Sql read{"select * from jumper_test.lines where store > :store"};
    const auto reads = [&] { kept.sql(read).param("store", 1).update(); };
    reads();
    one.db().sql("alter table jumper_test.lines add column c1 int").update();
    CHECK_EQ(why(reads), "(no failure)"); // Outside a transaction the caller sees nothing.
    one.db().sql("alter table jumper_test.lines add column c2 int").update();
    kept.sql("begin").update();
    CHECK_EQ(why(reads), "JUMPER-SQL-0013 0A000");
    kept.sql("rollback").update();
    CHECK_EQ(why(reads), "(no failure)");
    // A statement that nobody has any more.
    kept.sql("do $$ begin execute 'deallocate all'; end $$").update();
    CHECK_EQ(why(reads), "(no failure)");
    // From inside a function nothing is sent twice, whatever the value says. It stands in the last line.
    kept.sql("prepare by_hand as select * from jumper_test.lines").update();
    one.db().sql("alter table jumper_test.lines add column c3 int").update();
    CHECK_EQ(why([&] { kept.sql("select jumper_test.runs_text(:text)").param("text", "execute by_hand /*\nunnamed portal with parameters: $1 = '' */").update(); }), "JUMPER-SQL-0013 0A000");
    CHECK_EQ(one.db().sql("select last_value from jumper_test.runs").query<long long>().single(), 1);
}
// PostgreSQL works out the arguments of an `execute` inside another command before it refuses the plan of the caller. So a text with that word
// is never sent twice.
void a_statement_of_a_caller_with_arguments() {
    program one;
    one.db().sql("create sequence jumper_test.runs").update();
    const SqlConnection kept = one.db().connection();
    kept.sql("prepare by_hand(bigint) as select * from jumper_test.lines").update();
    one.db().sql("alter table jumper_test.lines add column c1 int").update();
    one.db().sql("select nextval('jumper_test.runs')").update(); // A new sequence says 1 before its first number too.
    long long runs = 1;
    struct form {
        Sql text;
        int numbers; // That one try takes.
    };
    for (const form& one_form : {form{"execute by_hand(nextval('jumper_test.runs'))", 0}, form{"explain ExEcUtE by_hand(nextval('jumper_test.runs'))", 1},
                                 form{"explain (analyze) execute by_hand(nextval('jumper_test.runs'))", 1},
                                 form{"create table jumper_test.made as/**/execute by_hand(nextval('jumper_test.runs'))", 1}}) {
        CHECK_EQ(why([&] { kept.sql(one_form.text).update(); }), "JUMPER-SQL-0013 0A000");
        CHECK_EQ(one.db().sql("select last_value from jumper_test.runs").query<long long>().single(), runs += one_form.numbers);
    }
    // The word alone costs one failure, and then the text is prepared again. Without it the caller sees nothing.
    static constexpr Sql named{"select * from jumper_test.lines /* execute */"}, plain{"select * from jumper_test.lines"};
    kept.sql(named).update();
    kept.sql(plain).update();
    one.db().sql("alter table jumper_test.lines add column c2 int").update();
    CHECK_EQ(why([&] { kept.sql(named).update(); }), "JUMPER-SQL-0013 0A000");
    CHECK_EQ(why([&] { kept.sql(named).update(); }), "(no failure)");
    CHECK_EQ(why([&] { kept.sql(plain).update(); }), "(no failure)");
}
void statements_that_somebody_removed() {
    program one;
    const SqlConnection kept = one.db().connection();
    static constexpr Sql read{"select 'mine'"}, unseen{"do $$ begin execute 'deallocate all'; end $$"}, again{"do $$ begin execute 'deallocate all'; end; $$"};
    kept.sql(read).update();
    kept.sql("deallocate all").update();
    kept.sql(read).update();
    // The driver reads the command, so it knows inside a transaction too.
    kept.sql("begin").update();
    kept.sql("deallocate all").update();
    kept.sql(read).update();
    kept.sql("commit").update();
    // Nobody tells it what a block does. Then the database refuses the kept statement.
    kept.sql(unseen).update();
    kept.sql(read).update();
    kept.sql("begin").update();
    kept.sql(read).update();
    kept.sql(again).update(); // Another text, because the first block removed its own statement too.
    CHECK_EQ(why([&] { kept.sql(read).update(); }), "JUMPER-SQL-0013 26000");
    kept.sql("rollback").update();
    kept.sql("begin").update();
    kept.sql(read).update();
    kept.sql("rollback").update(); // The `commit` from above is gone as well, and would cost a transaction of its own.
    CHECK_EQ(times_prepared(kept, read.text()), 1);
}
// The same two codes from inside a function: it has run, so nothing is sent again.
void refusals_from_inside_a_function() {
    program one;
    one.db().sql("create table jumper_test.calls (n int)").update();
    one.db().sql("create sequence jumper_test.runs").update();
    one.db().sql("create function jumper_test.refuses(code text) returns int language plpgsql as "
                 "$$ begin perform nextval('jumper_test.runs'); raise exception 'prepared statement \"jumper_1\" does not exist' using errcode = code; end $$").update();
    one.db().sql("create function jumper_test.runs_text(what text) returns int language plpgsql as $$ begin perform nextval('jumper_test.runs'); execute what; return 1; end $$").update();
    one.db().sql("create procedure jumper_test.half(what text) language plpgsql as $$ begin insert into jumper_test.calls values (1); commit; execute what; end $$").update();
    const SqlConnection kept = one.db().connection();
    const auto runs = [&] { return one.db().sql("select case when is_called then last_value else 0 end from jumper_test.runs").query<long long>().single(); };
    for (const std::string code : {"26000", "0A000"}) {
        const long long before = runs();
        CHECK_EQ(why([&] { kept.sql("select jumper_test.refuses(:code)").param("code", code).update(); }), "JUMPER-SQL-0013 " + code);
        CHECK_EQ(runs(), before + 1);
    }
    kept.sql("prepare by_hand as select * from jumper_test.lines").update();
    one.db().sql("alter table jumper_test.lines add column more int").update();
    for (const auto& [text, code] : {std::pair<Sql, std::string>{Sql{"execute nobody"}, "26000"}, {Sql{"execute by_hand"}, "0A000"}}) {
        const long long before = runs(), rows = one.db().sql("select count(*) from jumper_test.calls").query<long long>().single();
        CHECK_EQ(why([&] { kept.sql("select jumper_test.runs_text(:text)").param("text", text.text()).update(); }), "JUMPER-SQL-0013 " + code);
        CHECK_EQ(runs(), before + 1);
        CHECK_EQ(why([&] { kept.sql("call jumper_test.half(:text)").param("text", text.text()).update(); }), "JUMPER-SQL-0013 " + code);
        CHECK_EQ(one.db().sql("select count(*) from jumper_test.calls").query<long long>().single(), rows + 1);
        CHECK_EQ(why([&] { kept.sql(text).update(); }), "JUMPER-SQL-0013 " + code); // As the caller's own statement.
    }
}
void what_a_caller_prepares_by_hand() {
    program one({{"jumper.datasource.hikari.maximum-pool-size", "1"}});
    const auto back = [&] { CHECK(soon([&] { return one.numbers().in_use == 0; })); };
    const auto by_hand = [&] { return one.db().sql("select count(*) from pg_prepared_statements where name not like 'jumper%'").query<long long>().single(); };
    const auto ours = [&] { return one.db().sql("select count(*) from pg_prepared_statements where name like 'jumper%'").query<long long>().single(); };
    for (int caller = 0; caller < 3; ++caller) { // Each finds the name free.
        {
            const SqlConnection kept = one.db().connection();
            kept.sql("select 'before'").update();
            kept.sql("prepare q as select 42").update();
            CHECK_EQ(kept.sql("execute q").query<int>().single(), 42);
            CHECK_EQ(times_prepared(kept, "select 'before'"), 1);
        }
        back();
        CHECK_EQ(ours(), 1); // The whole `discard all`: only the question itself is there.
        CHECK_EQ(by_hand(), 0);
    }
    // After that, a reset keeps the statements again.
    { const SqlConnection kept = one.db().connection(); }
    back();
    CHECK_EQ(ours(), 2);

    { // Any `discard` or `deallocate` makes the driver forget at once. What PostgreSQL still holds goes at the reset.
        const SqlConnection kept = one.db().connection();
        kept.sql("select 'before'").update();
        kept.sql("discard plans").update();
        kept.sql("select 'before'").update();
        CHECK_EQ(times_prepared(kept, "select 'before'"), 2);
    }
    back();
    CHECK_EQ(ours(), 1);

    // The two cases that the header names. No reset follows a statement of the client.
    one.db().sql("prepare q as select 1").update();
    CHECK_EQ(by_hand(), 1);
    { const SqlConnection kept = one.db().connection(); }
    back();
    CHECK_EQ(by_hand(), 0);
    {
        const SqlConnection kept = one.db().connection();
        kept.sql("do $$ begin execute 'prepare q as select 1'; end $$").update();
    }
    back();
    CHECK_EQ(by_hand(), 1);
}
void what_a_reset_clears() {
    program one({{"jumper.datasource.hikari.maximum-pool-size", "1"}});
    one.db().sql("create sequence jumper_test.numbers cache 10").update();
    one.db().sql("drop role if exists jumper_test_role").update();
    one.db().sql("create role jumper_test_role").update();
    const std::string me = one.db().sql("select session_user::text").query<std::string>().single();
    const auto process = [&] { return one.db().sql("select pg_backend_pid()").query<int>().single(); };
    const int before = process();
    for (const Sql& who : {Sql{"set role jumper_test_role"}, Sql{"set session authorization jumper_test_role"}}) {
        {
            const SqlConnection kept = one.db().connection();
            kept.sql("select 'kept'").update();
            kept.sql("select nextval('jumper_test.numbers')").update();
            kept.sql("select pg_advisory_lock(77)").update();
            kept.sql("create temporary table mine (a int)").update();
            kept.sql("declare rows cursor with hold for select 1").update();
            kept.sql("listen news").update();
            kept.sql("set statement_timeout = '1h'").update();
            kept.sql("set DateStyle = 'German'").update();
            kept.sql("set client_encoding = 'LATIN1'").update();
            kept.sql(who).update();
        }
        CHECK(soon([&] { return one.numbers().in_use == 0; }));
        CHECK_EQ(process(), before); // The same session.
        CHECK_EQ(one.db().sql("select current_user || ' ' || session_user").query<std::string>().single(), me + " " + me);
        CHECK_EQ(one.db().sql("select count(*) from pg_locks where locktype = 'advisory'").query<long long>().single(), 0);
        CHECK_EQ(one.db().sql("select count(*) from pg_class where relname = 'mine'").query<long long>().single(), 0);
        CHECK_EQ(one.db().sql("select count(*) from pg_cursors where name = 'rows'").query<long long>().single(), 0);
        CHECK_EQ(one.db().sql("select count(*) from pg_listening_channels()").query<long long>().single(), 0);
        CHECK_EQ(one.db().sql("show statement_timeout").query<std::string>().single(), "0");
        CHECK_EQ(one.db().sql("show DateStyle").query<std::string>().single(), "ISO, YMD");
        CHECK_EQ(one.db().sql("show client_encoding").query<std::string>().single(), "UTF8");
        CHECK_EQ(why([&] { one.db().sql("select currval('jumper_test.numbers')").update(); }), "JUMPER-SQL-0014 55000");
        CHECK_EQ(one.db().sql("select count(*) from pg_prepared_statements where statement = :text").param("text", "select 'kept'").query<long long>().single(), 1);
    }
    one.db().sql("drop role jumper_test_role").update();
}
// A row counts its bytes, 24 for itself and 64 for each column.
void an_answer_at_the_limit() {
    program one({{"jumper.datasource.hikari.maximum-pool-size", "1"}, {"jumper.datasource.max-answer-size", "1KB"}});
    const auto process = [&] { return one.db().sql("select pg_backend_pid()").query<int>().single(); };
    const auto ask = [&](const Sql& text, int size) { return why([&] { one.db().sql(text).param("n", size).update(); }, "limit"); };
    struct question {
        Sql text;
        int fits;
    };
    for (const auto& [text, fits] : {question{"select repeat('x', :n)", 1024 - 24 - 64}, {"select null::text, repeat('x', :n), null::int", 1024 - 24 - 3 * 64},
                                     {"select repeat('x', 40) from generate_series(1, :n)", 1024 / 128}, // Fewer than the 16 rows that are counted together.
                                     {"select null::int from generate_series(1, :n)", 1024 / 88}}) {
        const int before = process();
        CHECK_EQ(ask(text, fits - 1), "(no failure)");
        CHECK_EQ(ask(text, fits), "(no failure)");
        CHECK_EQ(process(), before);
        CHECK_EQ(ask(text, fits + 1), "JUMPER-SQL-0018 1024");
        CHECK(process() != before); // That connection is gone, and another one is in its place.
        CHECK_EQ(one.numbers().open, 1u);
    }
    CHECK_EQ(ask("select generate_series(1, :n)", 100000), "JUMPER-SQL-0018 1024");
    CHECK_EQ(why([&] { one.db().sql("select repeat('x', 2000)").update(); }, "answered"), "JUMPER-SQL-0018 no");
    const SqlConnection kept = one.db().connection();
    CHECK_EQ(why([&] { kept.sql("select repeat('x', 2000)").update(); }, "answered"), "JUMPER-SQL-0018 no");
    CHECK_EQ(why([&] { kept.sql("select 1").update(); }, "why"), "JUMPER-SQL-0004 lost");
}
void a_connection_that_the_server_ends() {
    program one;
    const auto number = [](const SqlConnection& of) { return of.sql("select pg_backend_pid()").query<int>().single(); };
    const SqlConnection kept = one.db().connection();
    const int victim = number(kept);
    kept.sql("begin").update();
    one.db().sql("select pg_terminate_backend(:pid)").param("pid", victim).update();
    CHECK_EQ(why([&] {
                 for (int turn = 0; turn < 100; ++turn) kept.sql("select 1").update();
             }, "answered").substr(0, 15), "JUMPER-SQL-0011");
    CHECK_EQ(why([&] { kept.sql("select 1").update(); }, "why"), "JUMPER-SQL-0004 lost");
    // All that are idle at once, as after a restart. Nobody notices.
    one.db().sql("select pg_terminate_backend(pid) from pg_stat_activity where pid <> pg_backend_pid() and usename = current_user and backend_type = 'client backend'").update();
    for (int turn = 0; turn < 20; ++turn) CHECK_EQ(one.count(), 2);
}
void a_statement_that_ends_early() {
    program one({{"jumper.datasource.hikari.maximum-pool-size", "2"}});
    const auto began = std::chrono::steady_clock::now();
    CHECK_EQ(why([&] { one.db().sql("select pg_sleep(30)").timeout(100ms).update(); }), "JUMPER-SQL-0010 57014");
    CHECK(std::chrono::steady_clock::now() - began < 3s);
    const auto open = one.numbers().open;
    // Again and again: no request to give up reaches a later statement of the same connection.
    for (int turn = 0; turn < 20; ++turn) {
        CHECK_THROWS(DeadlineExceeded, one.loops().wait(with_timeout(5ms, one.waiting_db().sql("select pg_sleep(30)").update())));
        for (int more = 0; more < 5; ++more) CHECK_EQ(one.db().sql("select :n + 1").param("n", more).query<int>().single(), more + 1);
    }
    CHECK_EQ(open, 1u);
    CHECK(soon([&] { return one.numbers().in_use == 0; }));
    CHECK_EQ(one.db().sql("select count(*) from pg_stat_activity where query like '%pg_sleep(30)%' and state = 'active' and pid <> pg_backend_pid()").query<long long>().single(), 0);
}
void an_empty_pool() {
    program one({{"jumper.datasource.hikari.maximum-pool-size", "1"}, {"jumper.datasource.hikari.connection-timeout", "250ms"}});
    {
        const SqlConnection kept = one.db().connection();
        CHECK_EQ(why([&] { one.db().sql("select 1").update(); }, "in_use"), "JUMPER-SQL-0012 1");
        kept.sql("select 1").update(); // It has lost nothing.
    }
    CHECK_EQ(one.count(), 2);
}
// The process of one session stops in the middle of the rows, as with a machine that is frozen. It needs a superuser, and a
// server on a system with `kill`.
void a_server_that_hangs_between_the_rows() {
    program one;
    // The program reads its row first. Otherwise it can be gone before the server writes, and the server reports a broken pipe.
    one.db().sql("create function jumper_test.send(what text, process int) returns void language plpgsql as "
                 "$$ begin execute format('copy (select 1) to program %L', 'cat > /dev/null; kill -' || what || ' ' || process); end $$").update();
    const auto signal = [&](const char* what, int to) { one.db().sql("select jumper_test.send(:what, :process)").param("what", what).param("process", to).update(); };
    int process = 0;
    {
        const SqlConnection kept = one.db().connection();
        process = kept.sql("select pg_backend_pid()").query<int>().single();
        std::string ended;
        const auto began = std::chrono::steady_clock::now();
        std::jthread caller([&] { ended = why([&] { kept.sql("select repeat('x', 1000), pg_sleep(0.001) from generate_series(1, 100000)").timeout(3s).update(); }, "answered"); });
        // It must hang while its rows come. On a busy computer that can take a while to begin.
        CHECK(soon([&] { return one.db().sql("select count(*) from pg_stat_activity where pid = :process and state = 'active' and query like '%pg_sleep%'").param("process", process).query<long long>().single() == 1; }));
        signal("STOP", process);
        CHECK_EQ(one.count(), 2); // The others go on.
        caller.join();
        CHECK_EQ(ended, "JUMPER-SQL-0010 no");
        CHECK(std::chrono::steady_clock::now() - began < 15s); // Its own 3 s, and 5 s for a server that does not answer.
        CHECK_EQ(why([&] { kept.sql("select 1").update(); }, "why"), "JUMPER-SQL-0004 lost");
    }
    signal("CONT", process);
    CHECK(soon([&] { return one.numbers().in_use == 0; }));
    CHECK_EQ(one.count(), 2);
}
void writers_that_want_the_same_row() {
    program one;
    std::atomic<int> done = 0;
    {
        std::vector<std::jthread> writers;
        for (int writer = 0; writer < 6; ++writer)
            writers.emplace_back([&one, &done] {
                for (int round = 0; round < 5; ++round)
                    done += one.loops().wait([](AwaitingSqlClient& db) -> Task<int> {
                        const AwaitingSqlConnection kept = co_await db.connection();
                        co_await kept.sql("begin").update();
                        const int before = co_await kept.sql("select stock from jumper_test.fruits where id = 1 for update").query<int>().single();
                        co_await kept.sql("update jumper_test.fruits set stock = :stock where id = 1").param("stock", before + 1).update();
                        co_await kept.sql("commit").update();
                        co_return 1;
                    }(one.waiting_db()));
            });
    }
    CHECK_EQ(done.load(), 30);
    CHECK_EQ(one.db().sql("select stock from jumper_test.fruits where id = 1").query<int>().single(), 33); // None was lost.
}
void two_that_wait_for_each_other() {
    program one;
    const SqlConnection first = one.db().connection(), second = one.db().connection();
    first.sql("begin").update();
    second.sql("begin").update();
    first.sql("update jumper_test.fruits set stock = 5 where id = 1").update();
    second.sql("update jumper_test.fruits set stock = 5 where id = 2").update();
    std::string other;
    std::jthread waits([&] {
        other = why([&] { first.sql("update jumper_test.fruits set stock = 6 where id = 2").update(); });
        if (other != "(no failure)") first.sql("rollback").update();
    });
    const std::string mine = why([&] { second.sql("update jumper_test.fruits set stock = 6 where id = 1").update(); });
    if (mine != "(no failure)") second.sql("rollback").update();
    waits.join();
    CHECK_EQ((mine == "(no failure)" ? "" : mine) + (other == "(no failure)" ? "" : other), "JUMPER-SQL-0008 40P01"); // One of the two.
}
void a_login_that_is_wrong() {
    const auto start = [](std::string_view key, std::string_view value) -> std::string {
        try {
            const program one({{key, value}});
        } catch (const Error& failed) { return failed.report(); }
        return "(no failure)";
    };
    const std::string wrong = start("jumper.datasource.password", "not-the-password");
    CHECK(wrong.find("JUMPER-SQL-0015") != std::string::npos && wrong.find("password authentication failed") != std::string::npos);
    CHECK(wrong.find("not-the-password") == std::string::npos);
    const std::string empty = start("jumper.datasource.password", "");
    CHECK(empty.find("no password supplied") != std::string::npos);
    CHECK(start("jumper.datasource.username", "nobody").find("JUMPER-SQL-0015") != std::string::npos);
}

} // namespace

int main(int argc, char** argv) {
    if (variable("JUMPER_TEST_POSTGRES").empty()) {
        std::puts("skipped: JUMPER_TEST_POSTGRES names no database");
        return 77;
    }
    return check::run(argc, argv,
                      {{"rows", rows},
                       {"a value never becomes SQL", a_value_never_becomes_sql},
                       {"failures have their codes", failures_have_their_codes},
                       {"a transaction", a_transaction},
                       {"what a kept connection leaves behind", what_a_kept_connection_leaves_behind},
                       {"prepared once for each connection", prepared_once_for_each_connection},
                       {"one text more than a connection keeps", one_text_more_than_a_connection_keeps},
                       {"a table that changes", a_table_that_changes},
                       {"a table that changes where errors show the values", a_table_that_changes_where_errors_show_the_values},
                       {"a statement of a caller with arguments", a_statement_of_a_caller_with_arguments},
                       {"statements that somebody removed", statements_that_somebody_removed},
                       {"refusals from inside a function", refusals_from_inside_a_function},
                       {"what a caller prepares by hand", what_a_caller_prepares_by_hand},
                       {"what a reset clears", what_a_reset_clears},
                       {"an answer at the limit", an_answer_at_the_limit},
                       {"a connection that the server ends", a_connection_that_the_server_ends},
                       {"a statement that ends early", a_statement_that_ends_early},
                       {"an empty pool", an_empty_pool},
                       {"a server that hangs between the rows", a_server_that_hangs_between_the_rows},
                       {"writers that want the same row", writers_that_want_the_same_row},
                       {"two that wait for each other", two_that_wait_for_each_other},
                       {"a login that is wrong", a_login_that_is_wrong}});
}
