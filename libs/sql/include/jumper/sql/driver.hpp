// jumper-sql, for the author of a driver: what a database must offer so that the pool and the clients of
// <jumper/sql/sql.hpp> can use it. Two readers include this header: the author of a driver, and a test that puts a
// driver of its own in the place of the real one. A program that only uses a database needs <jumper/sql/sql.hpp> alone.
// Contracts: DATA-03, DATA-05, DATA-06, and the database half of CLI-02. Records: D-32, D-55, D-72, D-86, D-87.
//
//     class MariaDriver final : public jumper::SqlDriver { ... };
//     void mariadb_parts(jumper::StarterRegistry& starter) { starter.add_default<jumper::SqlDriver, MariaDriver>(); }
//     inline constexpr jumper::Starter mariadb{"mariadb", mariadb_parts};      // the application lists it beside jumper::starters::sql
//
// In this file, in this order: `SqlAddress`, `SqlDialect`, `SqlFailure`, `SqlColumn`, `SqlAnswer`, `SqlLock`, `SqlSession`,
// `SqlOpened`, `SqlDriver`. `jumper::SqlValue`, one value, is in <jumper/sql/sql.hpp>.
//
// Who calls a driver:
//   - The pool, and nobody else. A component that takes `jumper::SqlDriver` and opens a session of its own has left the
//     pool: no bound, no time limit and no rule of DATA-01 holds for what it sends. A review finds it by this include.
//   - The pool owns every session. It opens one with `SqlDriver::open`, and destroys it to close it. It destroys every
//     session before the driver.
//   - The functions of one session never run at the same moment, the destructor too, with the one exception of
//     `give_up` below. A driver does not rely on which thread calls them: the next call may come on another one. So a
//     session keeps nothing that belongs to one thread. The pool of 0.1 uses one event loop for each session. A later
//     pool may not, and this header then stays as it is.
//   - It calls the functions of one session one at a time, and awaits each to its end. `give_up` is the one exception:
//     the pool calls it while another call is in flight, and it may come from another thread, at the same moment. So a
//     driver guards what `give_up` shares with the call in flight. The connection is such a thing: a client library may
//     read it to make the object of a cancel request, as PostgreSQL's `PQcancelCreate` does. So a driver makes that
//     object before the call, or guards the connection, and never holds that guard while it waits for the database:
//     `give_up` would wait for the call that it must end. A `give_up` has ended, by itself or cancelled by the pool,
//     before the destructor of its session runs. `usable` is called only between calls.
//   - It calls every function in work of its own, and never in the work of the caller. So no time limit and no
//     cancellation of a request reaches a wait of a driver. jumper::Cancelled reaches a driver in two cases: an `open`
//     that took too long, and a session that the pool gives up for lost. In both the pool destroys what is left.
//
// What the pool does, and what it leaves to the driver:
//   - The pool finds the names in the text of a statement, and gives the driver the text with the driver's own
//     markers and the values in their order. A list of values has one marker for each value, with commas between
//     them. `SqlDialect` tells the pool how the database writes a marker, a quoted text and a comment.
//   - The pool sends one statement of its own: `rollback`, through `run`, with no values. Every other text comes
//     from the code of a user, or from jumper-migrate: that sends the statements for its table through `run`, and
//     the file of a migration through `run_script`. A driver reads the state of a transaction from the answer of the
//     database, and never from the text.
//   - The pool keeps the time limits. When a call must end early, it calls `give_up` and goes on awaiting the call,
//     which then ends as the database answers. It uses the session again only when both have ended. When no answer
//     comes in 5 seconds, or `give_up` says that it could not ask, the pool cancels what is in flight and destroys
//     the session.
//   - A call of `reset` is no statement that can be given up. When it has not answered in 5 seconds, the pool
//     cancels it and destroys the session.
//   - The pool puts a session that somebody kept back with `reset`, and asks `usable` before it hands out a session
//     that was idle.
//
// What every driver promises:
//   - A session counts time in UTC from its login on: a moment that goes in as a `timestamp` value is that moment in
//     the database, whatever the time zone of the server is. Text travels as UTF-8. Where the database lets a session
//     choose how it writes a date or reads a text in quotes, the driver chooses at the login, and its header says
//     what. `reset` leaves these as they were after the login.
//   - The values travel apart from the text: a driver never writes a value into the text (DATA-01).
//   - A value arrives with one of six kinds: `boolean`, `integer`, `real`, `text`, `bytes` or `timestamp`. A driver
//     answers a kind that it does not know with a failure of the kind `statement_refused`, and never guesses.
//   - A driver reports what a database or a network does as a value, in `SqlAnswer::failure`, and says which kind it
//     is: only the driver knows the codes of its database. When a function of a driver throws all the same, the pool
//     destroys the session and hands the exception to the caller.
//   - No function of a driver holds the event loop: a call of a client library that can block, such as the lookup of
//     a host name, goes through `jumper::blocking`, and a large answer is read as it arrives.
//   - A driver that uses a library with callbacks or threads of its own ends each wait with a `jumper::Completion`
//     (<jumper/async/async.hpp>). `complete` is safe from any thread. A completion copies its value: complete it with
//     what the callback gave, and build a `SqlOpened`, which cannot be copied, in the task. A library that keeps a
//     pointer to the text gets a copy that lives as long as the session: after jumper::Cancelled the task is gone,
//     and its parameters with it.
//   - A driver waits with `co_await`, and never holds up the thread that calls it. A call of a client library that
//     blocks goes into `jumper::blocking`.
//   - A driver never logs a value of a statement, and never the password. It drops what a database says beside an
//     answer, such as a notice.
//   - A driver keeps an answer within `SqlAddress::max_answer_size`. It counts while it reads: the bytes of each value
//     as it arrived, some bytes for each row, and some for each column of each row, a null too. So a row without a
//     value and a column without a byte count as the memory that they take. When the count is over the limit it reads
//     no further, and answers with a failure of the kind `answer_too_large`, with `answered` as false and `after` as
//     `lost`: the rest of the answer is still on the connection. Its header says what a row and a column cost, how far
//     an answer can pass the limit before the driver looks, and what it cannot limit.
//
// How this header grows, so that a driver of today builds tomorrow:
//   - A new function of `SqlSession` or of `SqlDriver` has a default body, as every function of a session but `run`
//     has today.
//   - A new field of a struct comes at its end, with a default that means what the pool did before. Fill these
//     structs by the names of their fields.
//   - A new kind of value can reach a driver that does not know it, and that driver refuses it, as the promise
//     above says. So write a `default` in every `switch` over a kind: without one, a new kind stops the build of the
//     driver where warnings are errors. `Kind::other` is the way back for a type that has no kind.
#pragma once

#include <jumper/async/async.hpp>
#include <jumper/base/error.hpp>
#include <jumper/sql/sql.hpp>

#include <cstddef>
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
    /// `jumper.datasource.max-answer-size`, in bytes: the most that one answer of a session may hold, for every session
    /// that is opened with this address. 0: the pool gave no limit, and the driver keeps none.
    std::size_t max_answer_size = 0;
};

/// How the database writes the parts of a statement that the pool must know to find the names in it. A flag that is
/// wrong shows as a statement that the database refuses: a name that was not replaced, or one value too many.
struct SqlDialect {
    enum class Marker : unsigned char {
        dollar_number, ///< `$1`, `$2`: PostgreSQL. A name that stands twice in the text becomes one marker.
        question_mark, ///< `?`: MariaDB. A name that stands twice becomes two markers, and its value is given twice.
    };
    Marker marker = Marker::question_mark;
    bool backslash_escapes = false;        ///< `'it\'s'` is one text, and so is `"it\"s"`.
    bool dollar_quotes = false;            ///< `$body$ ... $body$` is one text.
    bool escape_strings = false;           ///< `E'it\'s'` is one text, where `'...'` alone has no such escape.
    bool backtick_names = false;           ///< `` `order` `` is a name in quotes.
    bool hash_comments = false;            ///< `# ...` is a comment to the end of the line.
    bool nested_comments = false;          ///< `/* a /* b */ c */` is one comment: PostgreSQL.
    bool dash_comment_needs_space = false; ///< `--` begins a comment only before white space: MariaDB.
    bool code_in_comments = false;         ///< `/*! ... */` holds code that the database runs: MariaDB. The pool refuses such a statement.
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
        statement_refused, ///< Grammar, a name that is not there, a missing right, a statement or a value that the driver does not send.
        value_refused,     ///< The database cannot take a value: a text that is no date, a number that is out of range.
        cannot_connect,    ///< From `SqlDriver::open`.
        answer_too_large,  ///< The answer is larger than `SqlAddress::max_answer_size`, and the driver read no further.
        other,
    };
    Kind kind = Kind::other;
    /// True when the database itself reported the failure: the statement has ended there. False when no report came:
    /// nobody then knows whether the statement was done, and a caller must not repeat it blindly. False in doubt.
    bool answered = false;
    std::string sqlstate;    ///< Five characters, or empty when the database gave none.
    std::string vendor_code; ///< The database's own number for the failure, where it has one. MariaDB: `1062`.
    std::string constraint;  ///< The name of the rule that was broken, where the database tells it.
    std::string said;        ///< What the database or its client library said, without a line that only repeats the values of a row.
    std::string stage;       ///< For `cannot_connect`: `address`, `connect` or `login`.
    std::string fix;         ///< What to do about it, where the driver knows: "set sslmode=verify-full and sslrootcert". It becomes the fix of the fault.
};

/// One column of an answer.
struct SqlColumn {
    std::string name; ///< As the database gives it.
    std::string type; ///< For a fault: the database's own name for the type, or what the driver knows of it: `numeric`, `oid 16423`.
    /// What every value of this column is. `other` for a type that has no kind: the caller then casts the column in
    /// the statement, or reads it as a jumper::SqlValue.
    SqlValue::Kind kind = SqlValue::Kind::other;
    unsigned char width = 8; ///< For `integer` and `real`: 4 for a column of at most 32 bits, or of single precision.
};

/// The answer to one statement: its rows, or its failure.
struct SqlAnswer {
    /// The state of the session after the statement, as the database reports it.
    enum class After : unsigned char {
        idle,               ///< No transaction is open. After a failure it also says: the database has ended the transaction.
        in_transaction,     ///< A transaction is open, and takes more statements.
        failed_transaction, ///< A transaction is open and has failed: the database takes nothing but its end. Also when
                            ///< the driver cannot tell whether a failed statement left the transaction whole.
        lost,               ///< The session is of no more use. The pool destroys it.
    };
    std::vector<SqlColumn> columns; ///< Also for an answer with no rows.
    /// Each row has one value for each column, of the kind of that column. One exception: a value that its kind cannot
    /// hold, such as `infinity` in a time, has the kind `other` and the text of the database. 0.1 reads an answer whole.
    std::vector<std::vector<SqlValue>> rows;
    /// For an `insert`, an `update` and a `delete`: the rows that the statement added, matched or removed. A row that an
    /// `update` matched counts, also when its values stayed as they were. For every other statement: 0.
    std::int64_t affected = 0;
    std::optional<SqlFailure> failure; ///< Set: the statement failed, and `rows` is empty.
    /// A driver sets it in every answer. One that forgets it loses the session, and gives no open transaction away.
    After after = After::lost;
};

/// What `SqlSession::try_lock` and `SqlSession::unlock` give.
struct SqlLock {
    bool held = false;                 ///< After the call, this session holds the lock.
    std::optional<SqlFailure> failure; ///< Set: the database could not say. `held` is false.
};

/// One connection to the database. The destructor closes it, and does not wait. Only `run` must be written: every
/// other function has a default body, and its comment says what a driver without that ability does.
class SqlSession {
public:
    virtual ~SqlSession() = default;
    /// Sends one statement with its values, and awaits the whole answer. `text` has the markers of `SqlDialect`, and
    /// `values` has one value for each marker. A value that is null still has its kind, and a whole number has its
    /// width. A statement that wants data from the program or sends a stream is answered with a failure of the kind
    /// `statement_refused`.
    virtual Task<SqlAnswer> run(std::string text, std::vector<SqlValue> values) = 0;
    /// Sends a text that can hold several statements, as a file of a migration does, with no values. The answer is
    /// that of the last statement, or the first failure, after which no later statement runs.
    /// The default body answers with a failure of the kind `statement_refused`.
    virtual Task<SqlAnswer> run_script(std::string text);
    /// Asks the database to give up what is in flight on this session: a `run`, a `run_script`, a `try_lock` or an
    /// `unlock`. The pool calls it only while one of those is in flight.
    /// It gives true when the database has taken the request, so that the request can hit nothing that this session
    /// sends later. PostgreSQL: the server has closed the connection that carried the cancel request. MariaDB: the
    /// server has answered `KILL QUERY`. The call in flight then ends as the database answers: as a rule with a
    /// failure of the kind `timeout`, and with its result when the statement was faster.
    /// It gives false when the request could not be made. The pool then closes the session.
    /// The default body gives false.
    /// It may run on another thread than the call in flight, at the same moment: see "Who calls a driver" at the top.
    virtual Task<bool> give_up();
    /// Puts the session back as it was after the login: no setting of the session, no lock of the session, no temporary
    /// table. A driver may keep what it has prepared: a statement that it prepared for a text, and the plan that the
    /// database made for it. Its header states how many it keeps, and what happens to one more. When the database says
    /// that a kept one is gone, or has other columns now, the driver forgets it, also inside a transaction. Outside a
    /// transaction it prepares again and sends the statement once more, and the caller sees nothing. A statement that a
    /// caller prepared by hand on a kept connection does not reach the next caller, and the header of the driver names
    /// each case in which it can. An answer with `idle` says that the session is put back. With any other answer the
    /// pool closes the session.
    /// The pool calls it for each kept connection that is given back, and only with no transaction open: where one
    /// is open, it sends `rollback` first. So a reset costs one round trip for each kept connection. It is not given up
    /// with `give_up`: after 5 seconds without an answer the pool cancels the call and destroys the session.
    /// The default body answers `lost`, which is always right, and costs a new connection each time.
    virtual Task<SqlAnswer> reset();
    /// Whether the connection still stands, as far as the driver can tell without asking the database and without a
    /// wait: a connection that the other side has closed is not usable. The default body says true.
    virtual bool usable() noexcept;
    /// Tries once to take the lock with this name for this session, and does not wait for it: the caller tries again.
    /// The lock belongs to the session: it holds until `unlock`, or until the session ends (DATA-06). Whom it keeps
    /// out, and how the name becomes a lock of the database, are in the header of the driver: PostgreSQL keeps out the
    /// sessions of one database, MariaDB those of the whole server.
    /// The default body answers with a failure of the kind `statement_refused`: a program that needs a lock, as
    /// jumper-migrate does, then stops at its start.
    virtual Task<SqlLock> try_lock(std::string name);
    /// Gives the lock back. For a lock that this session does not hold, it answers `held` as false, and no failure.
    virtual Task<SqlLock> unlock(std::string name);
};

/// What `SqlDriver::open` gives: a session, or the failure. Exactly one of the two is set.
struct SqlOpened {
    std::unique_ptr<SqlSession> session;
    std::optional<SqlFailure> failure;
};

/// A driver: a component that the starter of a database gives as `jumper::SqlDriver`. One application has one.
/// Its functions are called from several threads at the same time.
/// A test puts a driver of its own in the place of the real one, to answer what the test wants. Where the application
/// lists the starter of a driver, that is `app.replace<jumper::SqlDriver>(fake)`. Where it lists none, so that the
/// test needs no client library of a database, it is `app.provide<jumper::SqlDriver>(fake)`.
class SqlDriver {
public:
    virtual ~SqlDriver() = default;
    /// The name of the database, in small letters: `postgresql`, `mariadb`. It stands in faults.
    virtual std::string_view name() const noexcept = 0;
    virtual SqlDialect dialect() const noexcept = 0;
    /// Every fault in the address, found without a connection: a form that this driver does not read, a part that is
    /// missing, a password inside the address. Each fault has JUMPER-SQL-0016, and never holds the password. The pool
    /// calls it at the start, before it opens a connection. `--jumper-check` builds no component, so it cannot call
    /// this function. In 0.1 it finds these faults for the driver of jumper-postgres only, whose starter checks the
    /// address itself (CLI-02, D-88). For a driver from outside they show at the start.
    virtual std::vector<Fault> check(const SqlAddress& address) const = 0;
    /// Opens one connection and logs in. The pool gives it `jumper.datasource.hikari.connection-timeout` of real time,
    /// and cancels it after that: what the task holds then goes away with the task.
    virtual Task<SqlOpened> open(SqlAddress address) = 0;
};

} // namespace jumper

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
