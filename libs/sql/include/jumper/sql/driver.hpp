// jumper-sql, for the author of a driver: what a database must offer so that the pool and the clients of
// <jumper/sql/sql.hpp> can use it. A user of the database includes that header, and never this one.
// Contracts: DATA-03, DATA-05, DATA-06, and the database half of CLI-02. Records: D-32, D-55, D-72.
//
//     class MariaDriver final : public jumper::SqlDriver { ... };
//     void mariadb_parts(jumper::StarterRegistry& starter) { starter.add_default<jumper::SqlDriver, MariaDriver>(); }
//     inline constexpr jumper::Starter mariadb{"mariadb", mariadb_parts};      // the application lists it beside jumper::starters::sql
//
// In this file, in this order: `SqlAddress`, `SqlDialect`, `SqlFailure`, `SqlColumn`, `SqlAnswer`, `SqlSession`, `SqlOpened`,
// `SqlDriver`.
// `jumper::SqlValue`, one value, is in <jumper/sql/sql.hpp>.
//
// What the pool does, and what it leaves to the driver:
//   - The pool owns every session. It opens one with `SqlDriver::open`, and destroys it to close it. It calls the
//     functions of one session one at a time and awaits each to its end, with one exception: `give_up`, which it calls
//     while a `run` is in flight. It calls every function of one session on one event loop, also `give_up`: two of
//     them never run at the same moment, and they take turns only where one of them waits.
//   - The pool finds the names in the text of a statement, and gives the driver the text with the driver's own
//     markers and the values in their order. `SqlDialect` tells it how the database writes a marker, a quoted text and
//     a comment.
//   - The pool keeps the time limits and the cancellation. When a statement must end early, it calls `give_up` and
//     goes on awaiting the `run`, which then ends as the database answers. When no answer comes in time, the pool
//     cancels the `run` and destroys the session. So a driver never has to tell a cancelled wait from another one:
//     after jumper::Cancelled its session is gone.
//   - A driver reports a failure as a value, in `SqlAnswer::failure`, and says which kind it is: only the driver knows
//     the codes of its database. It throws nothing for what a database or a network does.
//   - A driver that uses a library with callbacks or threads of its own ends each wait with a `jumper::Completion`
//     (<jumper/async/async.hpp>). `complete` is safe from any thread. A completion copies its value: complete it with
//     what the callback gave, and build a `SqlOpened`, which cannot be copied, in the task. A library that keeps a
//     pointer to the text gets a copy that lives as long as the session: after jumper::Cancelled the task is gone,
//     and its parameters with it.
//   - A driver never logs a value of a statement, and never the password.
#pragma once

#include <jumper/async/async.hpp>
#include <jumper/base/error.hpp>
#include <jumper/sql/sql.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// A name in this header may be the same as a global name in the user's file. That is no fault, so the compiler stays quiet about it here.
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(push)
#pragma warning(disable : 4456 4457 4458 4459)
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wshadow"
#endif

namespace jumper {

/// Where the database is and who asks, as the settings under `jumper.datasource` give it.
struct SqlAddress {
    std::string url;      ///< `jumper.datasource.url`, without a `jdbc:` before it.
    std::string username; ///< `jumper.datasource.username`.
    std::string password; ///< `jumper.datasource.password`. A secret: it goes to the database, and nowhere else.
};

/// How the database writes the parts of a statement that the pool must know to find the names in it.
struct SqlDialect {
    enum class Marker : unsigned char {
        dollar_number, ///< `$1`, `$2`: PostgreSQL. A name that stands twice in the text becomes one marker.
        question_mark, ///< `?`: MariaDB. A name that stands twice becomes two markers, and its value is given twice.
    };
    Marker marker = Marker::question_mark;
    bool backslash_escapes = false; ///< `'it\'s'` is one text.
    bool dollar_quotes = false;     ///< `$body$ ... $body$` is one text.
    bool escape_strings = false;    ///< `E'it\'s'` is one text, where `'...'` alone has no such escape.
    bool backtick_names = false;    ///< `` `order` `` is a name in quotes.
    bool hash_comments = false;     ///< `# ...` is a comment to the end of the line.
};

/// What went wrong with one statement or one connection.
struct SqlFailure {
    /// The kind, which becomes the code of the jumper::Error that the caller gets: see `jumper::codes` in
    /// <jumper/sql/sql.hpp>.
    enum class Kind : unsigned char {
        duplicate_key,
        broken_reference,
        broken_constraint,
        deadlock,
        serialization_failure,
        timeout,           ///< The database gave the statement up: after `give_up`, or for a limit of its own.
        lost_connection,   ///< The connection broke. The session is of no more use.
        statement_refused, ///< Grammar, a name that is not there, a value that cannot be read, a missing right.
        cannot_connect,    ///< From `SqlDriver::open`.
        other,
    };
    Kind kind = Kind::other;
    /// True when the database itself refused the statement, so that nothing of it was done. False when the answer
    /// never came: nobody then knows whether the statement was done, and a caller must not repeat it blindly.
    bool answered = false;
    std::string sqlstate;    ///< Five characters, or empty when the database gave none.
    std::string vendor_code; ///< The database's own number for the failure, where it has one. MariaDB: `1062`.
    std::string constraint;  ///< The name of the rule that was broken, where the database tells it.
    std::string said;        ///< The first line of what the database said. No line that only repeats the values.
    std::string stage;       ///< For `cannot_connect`: `address`, `connect` or `login`.
};

/// One column of an answer.
struct SqlColumn {
    std::string name; ///< As the database gives it.
    std::string type; ///< The database's own name for the type, for a fault: `numeric`, `timestamptz`.
};

/// The answer to one statement: its rows, or its failure.
struct SqlAnswer {
    /// The state of the session after the statement.
    enum class After : unsigned char {
        idle,           ///< No transaction is open. The session can serve anybody.
        in_transaction, ///< A transaction is open, also one that failed and can only be undone.
        lost,           ///< The session is of no more use. The pool destroys it.
    };
    std::vector<SqlColumn> columns;
    std::vector<std::vector<SqlValue>> rows; ///< Each row has one value for each column. 0.1 reads an answer whole.
    std::int64_t affected = 0;               ///< The rows that the statement changed, as the database counts them.
    std::optional<SqlFailure> failure;       ///< Set: the statement failed, and `rows` is empty.
    After after = After::idle;
};

/// One connection to the database. The destructor closes it, and does not wait.
class SqlSession {
public:
    virtual ~SqlSession() = default;
    /// Sends one statement with its values, and awaits the whole answer. `text` has the markers of `SqlDialect`, and
    /// `values` has one value for each marker. The values travel apart from the text: the driver never writes a value
    /// into the text (DATA-01). A value that is null still has its kind.
    virtual Task<SqlAnswer> run(std::string text, std::vector<SqlValue> values) = 0;
    /// Sends a text that can hold several statements, as a file of a migration does, with no values. The answer is
    /// that of the last statement, or the first failure, after which no later statement runs.
    virtual Task<SqlAnswer> run_script(std::string text) = 0;
    /// Asks the database to give up the statement in flight, and returns when the request is on its way. The `run`
    /// in flight then ends as the database answers: as a rule with a failure of the kind `timeout`. With no statement
    /// in flight it does nothing.
    virtual Task<> give_up() = 0;
    /// Takes a lock with this name for this session, and waits while another session holds it. The lock holds for
    /// every program that uses the same database server, until `unlock`, or until this session ends (DATA-06). An
    /// answer without a failure says that the lock is held. The wait has no limit of its own: the pool cancels it.
    virtual Task<SqlAnswer> lock(std::string name) = 0;
    virtual Task<SqlAnswer> unlock(std::string name) = 0;
};

/// What `SqlDriver::open` gives: a session, or the failure. Exactly one of the two is set.
struct SqlOpened {
    std::unique_ptr<SqlSession> session;
    std::optional<SqlFailure> failure;
};

/// A driver: a component that the starter of a database gives as `jumper::SqlDriver`. One application has one.
/// Its functions are called from several threads at the same time. A test may put a driver of its own in its place,
/// to answer what the test wants: `app.replace<jumper::SqlDriver>(fake)`.
class SqlDriver {
public:
    virtual ~SqlDriver() = default;
    /// The name of the database, in small letters: `postgresql`, `mariadb`. It stands in faults.
    virtual std::string_view name() const noexcept = 0;
    virtual SqlDialect dialect() const noexcept = 0;
    /// Every fault in the address, found without a connection (CLI-02): a form that this driver does not read, a
    /// part that is missing, a password inside the address. Each fault has JUMPER-SQL-0016, and never holds the password.
    virtual std::vector<Fault> check(const SqlAddress& address) const = 0;
    /// Opens one connection and logs in.
    virtual Task<SqlOpened> open(SqlAddress address) = 0;
};

} // namespace jumper

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
