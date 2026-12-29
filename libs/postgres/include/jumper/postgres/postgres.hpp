// jumper-postgres: the driver for PostgreSQL. It gives `jumper::starters::sql` its `jumper::SqlDriver`, and it has no
// call of its own: a program uses the database through <jumper/sql/sql.hpp>.
// Contracts: DATA-03, DATA-05. Records: D-32, D-72.
//
//     int main(int argc, char** argv) {
//         return jumper::run(argc, argv, jumper::starters::async, jumper::starters::sql, jumper::starters::postgres, orders);
//     }
//
// The address, `jumper.datasource.url`:
//   - `postgresql://host:port/database`, or `postgres://`, or either with `jdbc:` before it. The port is 5432 when it is
//     left out. A host is a name, an IPv4 address, or an IPv6 address in square brackets.
//   - After a `?` it may carry `sslmode`, `sslrootcert` and `application_name`, each as PostgreSQL's own client library
//     reads it. `sslmode` is `prefer` when it is left out, as in that library and in PostgreSQL's JDBC driver: the
//     connection is encrypted when the server offers it, and nobody checks who the server is. For a database on
//     another network, set `sslmode=verify-full`.
//   - Anything else in the address is a fault with JUMPER-SQL-0016, found without a connection: a user or a password
//     before the host, several hosts, and a parameter that is not in this list. The user and the password are
//     `jumper.datasource.username` and `jumper.datasource.password`.
//
// What a value is in PostgreSQL:
//   - A bool is `boolean`. A whole number is `bigint`, and reads `smallint`, `integer` and `bigint`. A double is
//     `double precision`, and reads `real` too. A text is `text`, and reads `text`, `varchar`, `char`, `name`, `uuid`,
//     `json` and `jsonb`. A std::string also reads `numeric`, as its digits. A time point is `timestamptz`, with
//     microseconds: what a time point holds below a microsecond is cut off on its way in. A std::vector<std::byte> is
//     `bytea`.
//   - A text that goes into a column of another type needs a cast in the statement: `:payload::jsonb`,
//     `:birth_date::date`, `:id::uuid`. A column of another type comes out with a cast: `birth_date::text`.
//   - `timestamp` without a time zone is refused as a time point, because it names no moment. Cast it:
//     `placed at time zone 'UTC'`. The same holds for `date`, `time`, `interval`, arrays and types of your own: as text.
//
// Which failure is which kind:
//   - `23505`: jumper::codes::duplicate_key. `23503`: broken_reference. Every other code that begins with `23`:
//     broken_constraint. `40P01`: deadlock. `40001`: serialization_failure. `57014` and `55P03`: statement_timeout.
//     Codes that begin with `08`, the codes `25P03`, `57P01`, `57P02` and `57P03`, and a connection that closes:
//     lost_connection.
//     Codes that begin with `22`, `26`, `28`, `42` or `0A`: statement_refused. Every other code: database_failed.
//   - `sqlstate` is this code. PostgreSQL has no number of its own beside it, so a fault has no `vendor_code`.
//   - `constraint` is the name that PostgreSQL gives for the broken rule. `said` is its message line. Its detail line,
//     which repeats the values of the row, is dropped.
//
// A statement that must end early is given up with a cancel request, on a connection of its own, as PostgreSQL asks.
// That connection is no connection of the pool, and it carries no statement.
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
