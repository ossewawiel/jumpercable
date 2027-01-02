// jumper-postgres: the driver for PostgreSQL. It gives `jumper::starters::sql` its `jumper::SqlDriver`, and it has no
// call of its own: a program uses the database through <jumper/sql/sql.hpp>.
// Contracts: DATA-03, DATA-05. Records: D-32, D-72, D-86, D-87.
//
//     int main(int argc, char** argv) {
//         return jumper::run(argc, argv, jumper::starters::async, jumper::starters::sql, jumper::starters::postgres, orders);
//     }
//
// The address, `jumper.datasource.url`:
//   - `postgresql://host:port/database`, or `postgres://`, or either with `jdbc:` before it. The port is 5432 when it is
//     left out. A host is a name, an IPv4 address, or an IPv6 address in square brackets. A `%` and two hexadecimal
//     digits stand for one byte, as in every URL.
//   - After a `?` it may carry `sslmode`, `sslrootcert` and `application_name`.
//   - Anything else is a fault with JUMPER-SQL-0016, found without a connection: a user or a password before the
//     host, several hosts, no database, and a parameter that is not in this list. The user and the password are
//     `jumper.datasource.username` and `jumper.datasource.password`, and a user name that is empty is the same fault.
//
// What decides a connection: the settings under `jumper.datasource`, and nothing beside them. The driver is built on
// PostgreSQL's own client library, from version 17 on. That library also reads variables of the environment that
// begin with `PG`, a password file and a service file. None of them decides here where a connection goes, who logs
// in, what the session is set to, or whether the connection is encrypted:
//   - The driver gives the library every parameter that the library knows, each from the settings or with the
//     library's own default. So no variable that stands for a parameter counts: `PGHOST`, `PGHOSTADDR`, `PGPORT`,
//     `PGDATABASE`, `PGUSER`, `PGSSLMODE`, `PGSSLROOTCERT`, `PGAPPNAME`, `PGOPTIONS`, `PGCLIENTENCODING`,
//     `PGREQUIREAUTH`, and each other one of that kind.
//   - The password is `jumper.datasource.password`. When that setting is empty, no password is sent, from wherever:
//     not `PGPASSWORD`, and not the password file. A server that asks for one is then refused with JUMPER-SQL-0015.
//   - `PGSERVICE` cannot be overruled: the library reads the service that it names whenever the variable is set. So
//     a program that finds it set stops with JUMPER-SQL-0016, and the fault names the variable.
//   - `PGTZ` and `PGDATESTYLE` have no parameter. The library sends them to the server after the driver's own
//     settings, and the server takes the later ones. So the driver does not rely on what it sent: see "The session".
//     `PGGEQO` is the third of that kind. It changes how the server plans a large join, and no result.
//   - Without `sslrootcert`, the driver names a file that is not there. So a `root.crt` in the home folder of the user
//     is not read, and decides nothing.
//   - The driver sends no certificate of a client, and uses no encryption but TLS.
//
// Encryption, and the password:
//   - `sslmode` is `prefer` when it is left out, as in PostgreSQL's own client library and in its JDBC driver: the
//     connection is encrypted when the server offers it, and nobody checks who the server is. Whoever stands between
//     the program and the database can then read and change what passes. `require` is no better in that: it
//     encrypts, and checks no certificate. For a database on another network, set `sslmode=verify-full` and
//     `sslrootcert`: the name of a file with the certificate to trust, or the word `system` for the certificates of
//     the operating system.
//   - `sslrootcert` and the mode go together, and every other pair is a fault with JUMPER-SQL-0016: `verify-full` and
//     `verify-ca` without `sslrootcert`, `sslrootcert` with a mode that checks nothing, and `system` with any mode
//     but `verify-full`.
//   - The driver sends the password as plain text only where nobody can get it on the way: when `sslmode` is
//     `verify-full`, or when the host is this computer, with an address of 127.x.x.x or ::1. Everywhere else it
//     takes only a login that keeps the password to itself: `scram-sha-256`, or `md5`. A server that asks for the
//     plain password there is refused with JUMPER-SQL-0015, and the fix names the two ways out: `sslmode=verify-full`
//     with `sslrootcert`, or another way of login at the server. PostgreSQL's library alone would hand the password
//     over, to whoever answers.
//   - A server that asks for no password at all is accepted: no password is sent to it. Who that server is, only
//     `verify-full` tells.
//
// The session, from its login on, and again after every `reset`:
//   - `TimeZone` is `UTC`. A time point that goes into a `timestamp` or a `date` column is stored as the time and the
//     day in UTC, and `where day = :day` with a std::chrono::sys_days finds that day.
//   - `DateStyle` is `ISO, YMD`: a date comes out as `2010-09-07`, in a cast to text too.
//   - `client_encoding` is `UTF8`, and `standard_conforming_strings` is `on`: a backslash in `'...'` is a backslash.
//   - The driver asks for these four at the login. Then it reads what the server reports for each, after the login
//     and after each `reset`, and sets every one that differs. So a `PGTZ` of the environment, a default of the role
//     and a default of the database do not count either.
//
// What a value is in PostgreSQL. The driver sends the type with each value, so a value has its type also where
// nothing around it gives one: `select :now` with a time point is a `timestamptz`.
//   - A bool is `boolean`. A double and a float are `double precision`. A text is `text`. A time point is
//     `timestamptz`, with microseconds: what a time point holds below a microsecond is cut off on its way in. A
//     std::vector<std::byte> is `bytea`.
//   - A whole number of a C++ type of at most 32 bits is `integer`: `int`, `short`, `std::int32_t`, `std::uint16_t`.
//     A wider one is `bigint`: `long long`, `std::int64_t`, `std::size_t`, and `unsigned`, which does not fit in 32
//     bits with a sign. PostgreSQL's JDBC driver does the same with `setInt` and `setLong`. A `long` has 32 bits on
//     Windows and 64 on Linux: write `int` or `long long`, so that a statement is the same on both.
//       - Either goes into a column of either width, and compares with one: PostgreSQL widens and narrows there by
//         itself, and refuses a number that does not fit.
//       - A function or an operator that takes `integer` takes no `bigint`. With a `long long` or a `std::size_t`,
//         such calls need a cast, `:n::int`. They are many, such as `left`, `right`, `substring`, `lpad`, `rpad`,
//         `repeat`, `round(x, n)`, `ntile`, `lag`, `lead`, `make_interval`, a date plus or minus a number, and `->`
//         with a number on JSON. With an `int` they need none.
//       - Two values of 32 bits are added and multiplied in 32 bits: `:a * :b` fails where the result needs more.
//         Cast one of them: `:a::bigint * :b`.
//   - A text that goes into a column of another type needs a cast in the statement: `:payload::jsonb`,
//     `:birth_date::date`, `:id::uuid`, `:amount::numeric`. A null needs the cast that its value needs. A text that
//     does not fit its cast is jumper::codes::value_refused.
//   - Money, and every other number that must stay exact, is a text with `::numeric`. A double holds 15 digits, and
//     PostgreSQL rounds a double to those on its way into `numeric`. It also rounds a double that goes into a column
//     of whole numbers.
//   - One statement takes at most 65,535 values, and each element of a list is one of them. A list stands inside
//     `in (...)`. `= any(:ids)` wants an array, which is no value here.
//
// What a column is:
//   - `boolean` reads as a bool. `smallint`, `integer` and `bigint` read as a whole number, and as a double. `real`
//     reads as a float and as a double, and `double precision` as a double. `text`, `varchar`, `char`, `name`, `uuid`,
//     `json` and `jsonb` read as a std::string. `numeric` reads as a std::string too, with its digits. `timestamptz`
//     reads as a time point. `bytea` reads as a std::vector<std::byte>.
//   - Every other type has no kind: `date`, `time`, `timestamp`, `interval`, an array, a type of your own, and the
//     nothing that `pg_sleep` gives. `update()` drops such a column. To read one, cast it in the statement:
//     `birth_date::text`, and `placed at time zone 'UTC'` for a `timestamp`, which holds UTC when this driver wrote it.
//   - `sum` of a `bigint` column, `avg`, `round` and `extract` give `numeric`. Read a std::string, or cast:
//     `sum(amount)::bigint`, `avg(age)::float8`.
//
// Which failure is which kind:
//   - `23505`: jumper::codes::duplicate_key. `23503` and `23001`: broken_reference. Every other code that begins with
//     `23`: broken_constraint. `40P01`: deadlock. `40001`: serialization_failure. `57014` and `55P03`:
//     statement_timeout, and `55P03` also comes from `nowait`. Codes that begin with `22`: value_refused.
//     Codes that begin with `08`, the codes `25P03`, `25P04`, `57P01`, `57P02`, `57P03` and `57P05`, and a connection
//     that closes: lost_connection.
//     Codes that begin with `26`, `28`, `42` or `0A`, and a `copy` from or to the program: statement_refused. Every
//     other code: database_failed.
//   - `sqlstate` is this code. PostgreSQL has no number of its own beside it, so a fault has no `vendor_code`. A
//     connection that could not be opened has no `sqlstate` as a rule: the library gives its sentence, and no code.
//   - `answered` is `no` for a connection that closes, and for `08007` and `40003`, with which PostgreSQL says that it
//     does not know either.
//   - `constraint` is the name that PostgreSQL gives for the broken rule. `said` is its message line, which can hold a
//     value. Its detail line, which repeats the values of the row, is dropped.
//   - After a failure inside a transaction, PostgreSQL takes nothing but the end of that transaction. The driver
//     reports that state, and `jumper::SqlConnection` says what follows from it.
//
// What the driver does for the pool:
//   - A statement that must end early is given up with a cancel request, on a connection of its own, as PostgreSQL
//     asks. That connection is no connection of the pool, and it carries no statement. The request counts as taken
//     when the server has closed that connection: from then on it can hit no later statement.
//   - A session is put back with the parts of `discard all` but two, sent as one text: `close all`, `set session
//     authorization default`, `reset all`, `unlisten *`, `select pg_advisory_unlock_all()`, `discard temp` and `discard
//     sequences`. Then it is set as "The session" says. The two parts that are left out are `deallocate all` and
//     `discard plans`: the driver prepares a text on its first use, under a name that begins with `jumper_`, and keeps
//     it and its plan over a reset.
//   - It keeps at most 256 statements for one connection. For one text more it drops the one that was unused longest,
//     and prepares the new one. When PostgreSQL says that a kept statement is gone (26000), or that its answer has
//     other columns now (0A000, after a change to a table, or when `search_path` or a temporary table gives the name
//     another table), the driver forgets it, also inside a transaction. Outside a transaction it prepares the text
//     again and sends it once more, and the caller sees nothing. Only a refusal of the kept statement itself counts,
//     before it has begun. The same code from inside a function or a procedure goes to the caller. Inside a transaction
//     the caller gets the failure, which has ended the transaction, and the next use of the text prepares it again.
//   - PostgreSQL names the command of each answer. When that was `prepare`, `deallocate` or `discard`, in a text of a
//     caller, that caller has changed what is prepared. The `discard temp` of a reset itself does not count. After a
//     `deallocate` or a `discard` the driver forgets every statement at once. Those that PostgreSQL still holds then
//     stay there until the next reset of that connection, and do not count for the 256. After any of the three, the
//     next reset sends the whole `discard all`, and the driver forgets every statement. So a statement that a caller
//     prepared by hand on a kept connection does not reach the next caller. Two cases remain. A `prepare` that runs
//     inside a function, a procedure or a `do` block passes unseen, and its statement can stay for as long as the
//     connection lives. And a `prepare` through `jumper::SqlClient` is followed by no reset: its statement stays until
//     a caller keeps that connection and gives it back.
//   - An answer is counted against `jumper.datasource.max-answer-size` after every 16 rows, and at its end: the bytes
//     of each value as PostgreSQL sent it, 24 bytes for each row, and 64 bytes for each column of each row, a null too.
//     So a row of 10 columns with 200 bytes of values counts 864 bytes, and 10MB holds about 12,000 such rows. An
//     answer can pass the limit by 15 rows. So 16 rows of 8 MB take 128 MB before the first count. One row has no
//     limit: PostgreSQL's client library hands a row over whole, and one value can have 1 GB. Keep such a value out
//     with a rule of the table, or read it in parts with `substring`.
//   - A named lock is an advisory lock of the session. It keeps out the sessions of the same database, and no other.
//     Its number is 77431708279161 plus the hash of the name, as Java's `String.hashCode` counts it. Flyway numbers
//     its lock in this way, so jumper-migrate and a Flyway that runs at the same moment keep each other out.
#pragma once

#include <jumper/container/container.hpp>
#include <jumper/sql/driver.hpp>

// A name in this header may be the same as a global name in the user's file. That is no fault, so the compiler stays quiet about it here.
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(push)
#pragma warning(disable : 4456 4457 4458 4459)
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wshadow"
#endif

namespace jumper {

namespace detail {
void postgres_parts(StarterRegistry& starter);
} // namespace detail

namespace starters {
/// The driver for PostgreSQL, as the default `jumper::SqlDriver`. It needs `jumper::starters::sql`, which has the pool
/// and the clients, and `jumper::starters::async`.
inline constexpr Starter postgres{"postgres", detail::postgres_parts};
} // namespace starters

} // namespace jumper

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
