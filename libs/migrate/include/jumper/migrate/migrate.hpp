// jumper-migrate: brings the tables of the database to the version that the program expects, at the start, from SQL
// files with a version in their names. The starter does the work. The header has one class, `jumper::Migrations`,
// which a component names to come after the migrations.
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
// The files are the versioned migrations of Flyway, and the record of what ran is Flyway's own table. A database that
// Flyway brought to its version goes on from there, and Flyway goes on after this library. This library runs a part
// of what Flyway runs, and refuses the rest aloud: see "Where this differs from Flyway".
//
// The files:
//   - A file is `V<version>__<description>.sql`: a capital V, the version, two underscores, a description, and `.sql`
//     in small or capital letters. The description may be left out with its underscores: `V3.sql`. The version is
//     whole numbers with a `.` or a `_` between them. Versions are compared number by number, and a number that is
//     not there counts as 0: `1_2` comes before `1_10`, `2` comes before `10`, and `1`, `1_0` and `001` are one
//     version.
//   - A file is UTF-8, and may hold several statements. It goes to the database unchanged.
//   - Every other file in the folder that ends in `.sql` or in `.sql.conf` is a fault. A file with another ending is
//     left alone.
//
// What the start does. It is the start function of the component `jumper::Migrations`, in the phase `resources`:
//   1. It reads every folder of `jumper.flyway.locations`, with its subfolders.
//   2. It takes one connection of the pool, and on it a lock of the database (DATA-06). When another program holds
//      the lock, it tries again each second of real time, 50 times, as Flyway does, and logs a line every 10
//      seconds. After the last try the start fails with JUMPER-MIGRATE-0009. A program that waited and got the lock
//      finds the work done.
//   3. It makes the table `flyway_schema_history` when it is not there, as Flyway makes it.
//   4. It compares the files with the table. Each of these stops the start, and nothing is applied: a file that ran and
//      has changed since (DATA-07), a new file with a lower version than one that ran, a row that says that a
//      migration failed, and a file that ran and is gone. One version without a file is no fault: a version above
//      every file of the folder. So an older program starts on a newer database, as with Flyway.
//   5. It applies each new file, in the order of the versions. A file and its row in the table are one transaction: a
//      file that fails leaves nothing behind, stops the start, and no later file is applied.
//      Before each file, and again before its row, the library puts the settings of the session back as they were
//      after the login: the search path, the role and every other one. The lock stays. So a file that changes a
//      setting changes it for itself alone, and neither the next file nor the table of the library feels it.
//   6. It gives the lock back, and then the connection, which the pool puts back as it was.
//   The fault of a start that was stopped names the version and the file.
//
// When that is, for the components of a program:
//   - Every start function in a later phase runs after the migrations. `application` is later, and it is the phase of
//     a component that names none. The port opens after them.
//   - A component whose start function runs in the phase `resources` too, and reads a table there, takes a
//     `jumper::Migrations&` in its constructor: that need alone puts it later.
//   - A constructor runs before every start function, and before the pool runs. Never read a table in a constructor.
//   - A request to stop that arrives during the start waits for the start, as `jumper::run` says. So a program that
//     waits for the lock ends after its last try at the latest.
//
// The table is Flyway's, and so are the checksum and the lock:
//   - A row of this library has what a row of Flyway has: the next rank, the version with a `.` between its numbers
//     and otherwise as the name of the file has it, the description with spaces for its underscores, the type `SQL`,
//     the path of the file from its folder, the checksum, the user of the database, the time that the file took in
//     milliseconds, and success.
//   - The checksum is CRC-32 over the lines of the file, each as UTF-8 and without its line end, with a byte order
//     mark at the start left out. It is stored as a number of 32 bits with a sign. So the kind of line end and an
//     empty line change nothing, and every other character does.
//   - The lock is the lock of the driver with the name that Flyway gives it: the schema and the table in double
//     quotes, `"public"."flyway_schema_history"`. A Flyway that runs on the same database at the same moment is kept
//     out, and keeps this library out.
//   - A row that Flyway wrote is read as Flyway reads it, and no row is ever changed or removed. A row of the type
//     `SCHEMA` is passed over, and so is a row without a version, which is a repeatable migration. A row of the type
//     `BASELINE` or `SQL_BASELINE` says that every version up to its own is in the database: no file up to that
//     version is applied or compared. A row of the type `JDBC` is a version that ran, and needs no file. A row of the
//     type `DELETE` cancels the earlier row of its version, as if that version had never run. A row of any other type
//     stops the start with JUMPER-MIGRATE-0008.
//
// Where this differs from Flyway. A folder that Flyway used works here when it holds versioned SQL files, and nothing
// that this list names:
//   - A folder that is not there stops the start. Flyway goes on without it.
//   - A `.sql` file whose name does not fit stops the start. Flyway passes it over.
//   - 0.1 runs versioned files only. A repeatable file (`R__`), an undo file (`U`), a baseline file (`B`) and a
//     callback such as `afterMigrate.sql` stop the start.
//   - No word in a file is replaced. Flyway replaces `${name}`, so a file that is about to run and holds `${` stops
//     the start. A file that ran is compared by its checksum alone: what Flyway ran with `${` in it and without
//     replacing passes.
//   - No settings of a script are read. A file `V2__x.sql.conf` stops the start.
//   - A file and its row are one transaction, on one connection, under a lock of the session. By default Flyway uses
//     two connections, and saves the file before its row.
//   - Every file runs in a transaction. A statement that cannot run in one fails, such as `create index concurrently`,
//     and the start stops with JUMPER-MIGRATE-0007. Flyway runs such a file without a transaction. 0.1 has no way to
//     run one.
//   - A file must not end its transaction itself, with a `commit` or a `rollback` of its own. The library sets a
//     savepoint before the file and releases it after. That fails when the file ended the transaction, also when it
//     began another one after it. The start then stops with JUMPER-MIGRATE-0007 (`why` is `transaction`). What the
//     file did before its `commit` stays, and has no row: repair the database by hand.
//   - The table is in the schema that the connection uses by default, under Flyway's name for it. Flyway's settings
//     for a schema, for another name, for a baseline and for files out of their order are not there.
//   - 0.1 has PostgreSQL, which undoes a change to a table with its transaction. A database that cannot do that
//     needs a rule that this header does not have yet (D-74).
//
// The settings keep the names that Spring Boot gives them:
//   - `jumper.flyway.enabled`, true. With `false`, nothing is read and nothing is applied.
//   - `jumper.flyway.locations`, `db/migration`: one folder or several, on the disk, read from the working folder of
//     the program unless a path begins at the root. `filesystem:` before a path is read and dropped. `classpath:` is a
//     fault: a C++ program has no such place, and ships the folder beside it. A folder that is not there is a fault,
//     and the fault gives the whole path that was looked at.
//
// `--jumper-check` and `Application::check()` do step 1 and what needs no database: a folder that is not there, a file
// that 0.1 does not run by its name, and two files of one version (CLI-02). They do not look for `${`: only the
// table tells which file is about to run.
//
// Rules:
//   - The files are code. They run with every right of `jumper.datasource.username`, and whoever can write the folder
//     can change the database at the next start. Ship the folder as the program is shipped, and let nobody else write it.
//   - Never change a file that ran: write a new one.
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
struct migrate_state; // What the start has read and done. Only the library sees inside.
void migrate_parts(StarterRegistry& starter);
} // namespace detail

/// A component of the starter `migrate`. Its start function applies the migrations, in the phase `resources`. It has no
/// call in 0.1. A component that must start after the migrations, and whose own start function runs in `resources`
/// too, takes it without a name:
///
///     class Sites {
///     public:
///         Sites(jumper::SqlClient& db, jumper::Migrations&) : db_(db) {}
///         void load();                                    // reads a table
///     };
///     app.add<Sites>(jumper::deps<jumper::SqlClient, jumper::Migrations>{}).phase(jumper::Phase::resources).on_start(&Sites::load);
///
/// A start function in the phase `application`, which is the phase of a component that names none, needs no such line.
class Migrations final {
public:
    explicit Migrations(detail::migrate_state& state) noexcept; // For the library.
    Migrations(const Migrations&) = delete;
    Migrations& operator=(const Migrations&) = delete;

private:
    detail::migrate_state* state_;
};

namespace starters {
/// Applies the migrations at the start, and gives `jumper::Migrations`. It needs `jumper::starters::sql` and the starter
/// of a driver.
inline constexpr Starter migrate{"migrate", detail::migrate_parts};
} // namespace starters

namespace codes {
/// A folder of `jumper.flyway.locations` cannot be read. Details: `location`, `looked_in` (the whole path), and `why`
/// (`missing`, `classpath` or `unreadable`).
inline constexpr Code migration_location_refused{"JUMPER-MIGRATE-0001"};
/// A file in a folder of migrations that 0.1 does not run. Details: `file`, and `why`: `name` (it does not fit
/// `V<version>__<description>.sql`), `kind` (a repeatable, an undo or a baseline file of Flyway, or a callback),
/// `settings` (a `.sql.conf` file), `placeholder` (a file that is about to run holds `${`) or `encoding` (the file is no
/// UTF-8).
inline constexpr Code migration_file_refused{"JUMPER-MIGRATE-0002"};
/// Two files have one version. Details: `version`, and `file` twice.
inline constexpr Code migration_version_twice{"JUMPER-MIGRATE-0003"};
/// A file that ran has changed since (DATA-07). Details: `version`, `file`, `applied_checksum` and `file_checksum`.
/// The fix says to put the file back as it was, and to write the change as a new version.
inline constexpr Code migration_changed{"JUMPER-MIGRATE-0004"};
/// A new file has a lower version than one that ran. Details: `version`, `file` and `highest_applied`.
inline constexpr Code migration_out_of_order{"JUMPER-MIGRATE-0005"};
/// A version that ran has no file any more, and a file of a higher version is there. Details: `version`, and `script`
/// (the name of the file when it ran).
inline constexpr Code migration_missing{"JUMPER-MIGRATE-0006"};
/// A file could not be applied. Details: `version`, `file`, and `why`. `statement`: the database refused a statement
/// of the file, and the fault also has the details of that failure: see `jumper::codes::duplicate_key` in
/// <jumper/sql/sql.hpp>. Nothing of the file stays. `transaction`: the file ended its transaction itself. What it did
/// before that stays.
inline constexpr Code migration_failed{"JUMPER-MIGRATE-0007"};
/// The table `flyway_schema_history` cannot be used. Details: `why`, and `version` and `row_type` for a row. `why` is
/// `columns` (the table has other columns), `failed_row` (a row says that a migration failed half way) or `type` (a
/// row of a type that 0.1 does not read).
inline constexpr Code migration_history_refused{"JUMPER-MIGRATE-0008"};
/// Another program held the lock of the migrations until the last try. Details: `lock`, `tries` and `waited`.
inline constexpr Code migration_lock_not_free{"JUMPER-MIGRATE-0009"};
} // namespace codes

} // namespace jumper

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
