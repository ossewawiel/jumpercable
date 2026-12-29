// jumper-migrate: brings the tables of the database to the version that the program expects, at the start, from SQL
// files with a version in their names. It has no call of its own: the starter does the work.
// Contracts: DATA-06, DATA-07, and the migration half of CLI-02. Records: D-73.
//
//     db/migration/V1__tables.sql          the first version
//     db/migration/V1_1__more_names.sql    version 1.1
//     db/migration/V2__orders.sql
//
//     int main(int argc, char** argv) {
//         return jumper::run(argc, argv, jumper::starters::async, jumper::starters::sql, jumper::starters::postgres, jumper::starters::migrate, orders);
//     }
//
// The files are the versioned migrations of Flyway, and a folder of such files that Flyway used works here unchanged:
//   - A file is `V<version>__<description>.sql`: a capital V, the version, two underscores, a description, `.sql`. The
//     version is whole numbers with a `.` or a `_` between them. Versions are compared number by number, and a number
//     that is not there counts as 0: `1_2` comes before `1_10`, `2` comes before `10`, and `1` and `1_0` are one version.
//   - A file may hold several statements. It goes to the database unchanged: no word in it is replaced.
//   - Every other file in the folder that ends in `.sql` is a fault. A file with another ending is left alone.
//
// What the start does, in the phase `resources`, so before every start function of the application and before the
// port opens. A constructor runs earlier: read a table in a start function, and never in a constructor.
//   1. It reads every folder of `jumper.flyway.locations`, with its subfolders.
//   2. It takes a lock in the database, on one connection of the pool. A second program that starts on the same
//      database waits there until the first has finished, and then finds the work done (DATA-06).
//   3. It compares the files with the table `flyway_schema_history`, which has one row for each file that ran, with
//      the checksum of the file. Each of these stops the start, and nothing is applied: a file that ran and has changed
//      since (DATA-07), a file that ran and is gone, and a new file with a lower version than one that ran.
//   4. It applies each new file, in the order of the versions, each in a transaction of its own together with its
//      row in the table. A file that fails stops the start: its transaction is undone, and no later file is applied.
//      On a database that cannot undo a change to a table, what the file did before it failed stays.
//   5. It gives the lock back.
//   The fault of a start that was stopped names the version and the file.
//
// The table and the checksum are those of Flyway: a database that Flyway brought to its version goes on from there,
// and so does Flyway after this library. The table is made when it is not there.
//
// The settings keep the names that Spring Boot gives them:
//   - `jumper.flyway.enabled`, true. With `false`, nothing is read and nothing is applied.
//   - `jumper.flyway.locations`, `db/migration`: one folder or several, on the disk, read from the working folder of
//     the program unless a path begins at the root. `filesystem:` before a path is read and dropped. `classpath:` is a
//     fault: a C++ program has no such place, and ships the folder beside it. A folder that is not there is a fault.
//
// `--jumper-check` and `Application::check()` do step 1 and what needs no database: a folder that is not there, a file
// with a wrong name, and two files of one version (CLI-02).
//
// Rules:
//   - The files are code. They run with every right of `jumper.datasource.username`, and whoever can write the folder
//     can change the database at the next start. Ship the folder as the program is shipped, and let nobody else write it.
//   - Never change a file that ran: write a new one. The checksum counts every character but the line ends.
//   - The program prints no version. A test reads the table.
#pragma once

#include <jumper/base/error.hpp>
#include <jumper/container/container.hpp>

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
void migrate_parts(StarterRegistry& starter);
} // namespace detail

namespace starters {
/// Applies the migrations at the start. It needs `jumper::starters::sql` and the starter of a driver.
inline constexpr Starter migrate{"migrate", detail::migrate_parts};
} // namespace starters

namespace codes {
/// A folder of `jumper.flyway.locations` cannot be read. Details: `location`, and `why` (`missing`, `classpath` or
/// `unreadable`).
inline constexpr Code migration_location_refused{"JUMPER-MIGRATE-0001"};
/// A file in a folder of migrations that is no versioned migration. Details: `file`, and `why`: `name` (it does not
/// fit `V<version>__<description>.sql`), or `kind` (a repeatable or an undo migration of Flyway, which 0.1 does not run).
inline constexpr Code migration_name_refused{"JUMPER-MIGRATE-0002"};
/// Two files have one version. Details: `version`, and `file` twice.
inline constexpr Code migration_version_twice{"JUMPER-MIGRATE-0003"};
/// A file that ran has changed since (DATA-07). Details: `version`, `file`, `applied_checksum` and `file_checksum`.
/// The fix says to put the file back as it was, and to write the change as a new version.
inline constexpr Code migration_changed{"JUMPER-MIGRATE-0004"};
/// A new file has a lower version than one that ran. Details: `version`, `file` and `highest_applied`.
inline constexpr Code migration_out_of_order{"JUMPER-MIGRATE-0005"};
/// A version that ran has no file any more. Details: `version`, and `script` (the name of the file when it ran).
inline constexpr Code migration_missing{"JUMPER-MIGRATE-0006"};
/// The database refused a statement of a file. Details: `version`, `file`, and those of the failure of the database:
/// see `jumper::codes::duplicate_key` in <jumper/sql/sql.hpp>.
inline constexpr Code migration_failed{"JUMPER-MIGRATE-0007"};
/// The table `flyway_schema_history` cannot be used: it has other columns, or it holds a row of a migration that
/// failed half way. Details: `why` (`columns` or `failed_row`), and `version` for a row.
inline constexpr Code migration_history_refused{"JUMPER-MIGRATE-0008"};
} // namespace codes

} // namespace jumper

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
