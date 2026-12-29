// Task: test code that uses the database (TST-03, DATA-02, DATA-03, DATA-07, CLI-02). A test.
//
// A test starts the application from the modules of main, with settings of its own, against a database that is only
// for tests. The start applies the migrations, so the tables are those of production. Each test leaves no row behind:
// it works over one connection, between `begin` and a `rollback`.
// The first test needs no database at all: `check()` reads the settings and the migration files, and opens nothing.
#include <jumper/jumper.hpp>
#include <jumper/migrate/migrate.hpp>
#include <jumper/postgres/postgres.hpp>
#include <jumper/sql/sql.hpp>

#include <cstdio>
#include <string>

struct Account {
    long long id = 0;
    std::string email;
    bool active = true;
};
constexpr auto describe(jumper::type<Account>) {
    using namespace jumper;
    return fields(field<&Account::id>(), field<&Account::email>(), field<&Account::active>());
}

void none(jumper::Registry&) {} // The application under test is the three starters alone.

// The settings of every test here: nothing of the machine leaks in, so the address of the test database stands here.
jumper::Config settings() {
    return jumper::Config::of({{"jumper.datasource.url", "postgresql://localhost:5432/shop_test"},
                               {"jumper.datasource.username", "shop_test"},
                               {"jumper.datasource.password", "shop_test"},
                               {"jumper.datasource.hikari.maximum-pool-size", "2"},
                               {"jumper.flyway.locations", "db/migration"}});
}

// CLI-02: a wrong address, a migration with a wrong name and two files of one version are found with no database.
bool the_settings_and_the_migrations_have_no_fault() {
    const jumper::Application app{settings(), jumper::starters::async, jumper::starters::sql, jumper::starters::postgres, jumper::starters::migrate, none};
    return app.check().empty();
}

// DATA-02: a row becomes a struct by the names of its columns, in any order.
bool a_row_becomes_a_struct() {
    jumper::Application app{settings(), jumper::starters::async, jumper::starters::sql, jumper::starters::postgres, jumper::starters::migrate, none};
    app.start(); // applies the migrations that this database does not have yet
    jumper::SqlConnection one = app.component<jumper::SqlClient>().connection();
    one.sql("begin").update();
    one.sql("insert into account (id, email, active) values (:id, :email, :active)").param_source(Account{7, "ann@example.org", false}).update();
    const Account found = one.sql("select active, email, id from account where id = :id").param("id", 7).query<Account>().single();
    one.sql("rollback").update();
    return found.email == "ann@example.org" && !found.active;
}

// DATA-03: the kind of a failure is its code, and the code of the vendor is a detail of its fault.
bool a_second_account_with_one_id_is_a_duplicate_key() {
    jumper::Application app{settings(), jumper::starters::async, jumper::starters::sql, jumper::starters::postgres, jumper::starters::migrate, none};
    app.start();
    jumper::SqlConnection one = app.component<jumper::SqlClient>().connection();
    one.sql("begin").update();
    one.sql("insert into account (id, email, active) values (7, 'ann@example.org', true)").update();
    try {
        one.sql("insert into account (id, email, active) values (7, 'ben@example.org', true)").update();
        return false;
    } catch (const jumper::Error& error) {
        const jumper::Fault::Detail* vendor = error.faults().front().detail("sqlstate"); // a fault is data: no text is taken apart
        return error.code() == jumper::codes::duplicate_key && vendor && vendor->value == "23505";
    } // `one` goes back with its transaction open, and the pool undoes it.
}

// DATA-07: a migration that was changed after it ran stops the start, and the fault names its version.
bool an_edited_migration_stops_the_start() {
    jumper::Application app{settings().with({{"jumper.flyway.locations", "tests/edited-migration"}}), jumper::starters::async, jumper::starters::sql,
                            jumper::starters::postgres, jumper::starters::migrate, none};
    try {
        app.start();
        return false;
    } catch (const jumper::StartupFailed& failed) {
        for (const jumper::Fault& fault : failed.faults()) {
            const jumper::Fault::Detail* version = fault.detail("version");
            if (fault.code == jumper::codes::migration_changed && version && version->value == "1") return true;
        }
        return false;
    }
}

int main() {
    int failed = 0;
    if (!the_settings_and_the_migrations_have_no_fault()) ++failed, std::puts("the settings or the migrations have a fault");
    if (!a_row_becomes_a_struct()) ++failed, std::puts("a row does not become a struct");
    if (!a_second_account_with_one_id_is_a_duplicate_key()) ++failed, std::puts("a second account is no duplicate key");
    if (!an_edited_migration_stops_the_start()) ++failed, std::puts("an edited migration does not stop the start");
    return failed;
}
