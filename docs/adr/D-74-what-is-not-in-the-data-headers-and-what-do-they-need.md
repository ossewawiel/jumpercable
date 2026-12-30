# D-74. What is not in the data headers, and what do they need?

Proposed 2026-12-29 by the designer of issue #1, stage 1. Changed the same day, after a newcomer wrote a program from the headers alone.
Changed again the same day, after a critic, two newcomers and a fact checker tried the headers: the changes carry the word *Review*.
The facts behind them are in `docs/research/08-data-access-facts.md`, cited here as 08 with the number of a row.
Closed in part on 2026-12-29: only the points directly under the owner's answer. The rest is still a proposal, and only the owner closes it.

**The owner's answer, 2026-12-29:** "Yes to all the questions", to eight questions with a recommendation each, and to the signature of the headers of jumper-sql.

- A change to `describe.hpp` may be prepared: a time and bytes as kinds of field. The header is signed, so the change comes back to the owner for a signature.
  It came back, and the owner signed it on 2026-12-30 (D-83).

The rest of this record is the proposal. Only the points above are decided.

Stage 1 gives four headers: `<jumper/sql/sql.hpp>`, `<jumper/sql/driver.hpp>`, `<jumper/postgres/postgres.hpp>` and `<jumper/migrate/migrate.hpp>`. Each name
in them has an example, a sketch or a contract behind it. What follows is left out on purpose. Each row says what a user does today and
what it costs to add the thing later. Every row is an addition, unless the row says otherwise.

## 1. Left out of the four headers

| Left out | What a user does today | What it costs to add later |
|---|---|---|
| The transaction handle, propagation, a retry, actions after a commit (TX-01 to TX-08) | One connection, with `begin` and `commit` as statements (D-71) | jumper-tx, in 0.3. One function on the statement classes for TX-08 |
| SQL text that is made while the program runs | A `switch` over texts in quotes. A table whose name is a setting cannot be written (D-68) | One static function of `jumper::Sql` |
| SQL in files, and the check of every statement against a test database (D-08) | A named constant in a header. The check is planned for 0.2 | A function that reads a file at the start. The check finds every statement by a search, because each is a literal |
| A field of a struct that is a date or an enum. A time and bytes were in this row too, until D-83 made them kinds of field | A row function, or text with a cast in the statement (D-69) | One more kind of field in `describe.hpp`. A date also needs a new `SqlValue::Kind` (D-83, section 2) |
| A date, a time of day, an interval, a UUID, an array and JSON as values of their own | Text, with a cast in the statement. A text that does not fit is `value_refused` | One more `SqlValue::Kind` for each. **Not free:** a driver must learn the new kind. One that has not refuses it aloud (D-69) |
| An exact number with decimals as a C++ value | A text with `::numeric` | A type of our own, and `decimal` as a kind on the way in. **Not free**, as the row above |
| A struct inside a row, and a list of rows inside a row | Two statements, and a loop that puts the parts together: `examples/query-a-database.cpp` | Spring Data JDBC's aggregates, tier 3 |
| Rows one at a time, for a large result | The whole answer in memory. `limit` and `offset` in the statement | A fourth ending of `query`, and a function of `SqlSession` |
| Many rows in one call: a batch | A loop of statements on one connection | A function on the statement, and one of `SqlSession` |
| A value without a name, for `?` | A name (D-68) | Not planned |
| The id that the database made, without `returning` | `insert ... returning id` on PostgreSQL. MariaDB has it too. MySQL has not | One field of `SqlAnswer` |
| A time limit for every statement, as a setting | `timeout(...)` on a statement. The request's own limit holds for all (D-70) | One key under `jumper.datasource` |
| The other settings of the pool: a least number of idle connections, the longest life of a connection, a test query | Fixed behaviour: one connection at the start, the others when needed, closed after 10 minutes without use | A key each |
| A call that fails at once when its own work holds a connection already | It waits the whole `connection-timeout`. The header says to send every statement of one piece of work over the kept connection (D-70) | Need 2 below. Then inside the library |
| A session that is put back after every single statement of the client | A statement that changes its session goes over a kept connection, which is put back. A client statement that begins with `set` is refused, and the header says what else stays behind (D-70) | A setting, at the price of a round trip for each statement |
| A password from `PGPASSWORD` or a password file, a certificate of a client, a login without a password | `JUMPER_DATASOURCE_PASSWORD` in the environment, and a login with a password (D-72) | A parameter of the address each |
| What a database says beside an answer: a notice | The driver drops it | One field at the end of `SqlAnswer` |
| Two databases in one program | One | A tag on the pool and the clients. The container has tags |
| A read replica, and a choice of host | One host in the address | A driver's own affair, in its address |
| A statement that is prepared once and kept | Each statement is sent with its values, and the database plans it each time | Inside a driver. No header changes |
| What the pool is doing, as numbers | The fault of an exhausted pool has them | Need S1 below |
| For migrations: repeatable and undo files, callbacks, placeholders, settings for one script, a baseline, several schemas, a report without a change, files inside the program | Versioned files in a folder. Each of the others stops the start, and is never passed over (D-73) | A key or a kind of file each |
| A migration outside a transaction, for `create index concurrently` | By hand, before the start | A rule for one file, and a second way to run it and to record it |
| A setting for how long the migrations try for their lock | 50 tries, one a second, as Flyway's default | One key |
| Migrations on a database that cannot undo a change to a table: MariaDB | No driver for it in 0.1 | One fact that a driver tells, with a default body, and a row that says "failed" |
| A marker other than `$1` and `?`, for a third database | Its driver cannot be written | One more value of `SqlDialect::Marker` |
| A helper that escapes `%` and `_` in a value for `like` | The caller escapes them. The header says that the library does not | One free function |
| A sentence of our own for a query that is awaited without `.list()`, and for a connection that is used without `co_await` | The compiler's own words, which name the class | Two overloads that exist only to say what to write |
| A fake database for a test | A test database with the real migrations, and work that is undone: `examples/test-against-a-database.cpp`. Or a driver of the test's own, which is one function of a session and four of a driver: sketch 12 | jumper-test, in stage 2. Section 3, S8, says what it needs, and that these headers do not change for it |

## 2. What the headers need from a signed header

Stage 1 changed no line of code in a signed header. It corrected two comments in `container.hpp`, in a commit of their own, so that they say
what D-61 says: the start does not find four rare kinds of object, and a row holds null when the object can hold no middleware or when
nothing can tell.

*Review:* the repair round changed one comment more, in `json.hpp`, in a commit of its own: it sent the reader to `named` for a name that
somebody else fixed, and `describe.hpp` says that `json_name` does that.

1. **`describe.hpp`: a moment in time and bytes as kinds of field.** D-69 has the need and what happens without it. It repeats need 2 of
   D-66. The database probe is the first place where its absence costs a judged answer.
2. **`context.hpp`, for 0.3 and not for 0.1: a mark that says "this work has a transaction open".** `02-architecture.md`, section 2.4, has it
   in the design. TX-08 cannot be kept without it (D-71). Nothing of 0.1 needs it. *Review:* a mark "this work holds a connection" is the
   same need. With it the pool fails at once when work that holds a connection asks for a second one (D-70).
3. **Review. `async.hpp`: a wait for a socket.** *Asked:* a public call that suspends a task until a socket can be read or written, such
   as `Task<unsigned> jumper::socket_ready(std::intptr_t socket, unsigned want)`. *Who needs it:* the author of a driver outside this project,
   whose client library hands out a socket and expects the program to wait for it. PostgreSQL's and MariaDB's own libraries both work
   so. *Who does not:* jumper-postgres, which is built with the library and uses its sockets from inside (D-65). *Without the change:* such
   a driver brings a thread of its own that waits for sockets and completes a `jumper::Completion`. The second newcomer wrote it: two
   changes of thread for each wait, and a second thread that does what the event loop does already. `jumper::blocking` is no way out,
   because it holds one thread for each statement that runs. Nothing of 0.1 needs the call, and it is an addition.
4. **Review. `app.hpp`: a start function that can see a request to stop.** *Asked:* a way for a start function to learn that the
   application was asked to stop, or a start function that awaits. *Who needs it:* jumper-migrate, while it waits for its lock.
   *Without the change:* a replica that waits ends after its last try, which is 50 seconds at the latest (D-73), and a request to stop
   waits for that. The pool and the migrations use the phases and the stop functions as they are (D-43).
5. **Review. What the newcomers asked of other headers,** as notes for their owners, and nothing that these headers wait for:
   `config.hpp` shows no `application.yaml`, and says in no sentence that a secret comes from the environment, as `JUMPER_DATASOURCE_PASSWORD`.
   `jumper::Config{}` gives the compiler's own words, and no sentence that names `Config::of`. Plain code has no pause that ends when its
   work is cancelled, which a retry after a deadlock wants. And no header says whether a key such as `jumper.flyway.locations` stops the
   start of a program that does not list the starter of that key (CFG-04): a settings file that several programs share needs the answer.

## 3. What stage 2 needs from these headers

Stage 2 designs jumper-telemetry, jumper-ops and jumper-test. It will ask these of jumper-sql. None is in a header yet, and each is an
addition:

| Stage 2 needs | For | What it is here |
|---|---|---|
| S1. The numbers of the pool: open, in use, waiting, the limit | Metrics, and a line of the health answer (OPS-01) | The pool has them for the fault of DATA-04. One struct and one function on `jumper::SqlClient` |
| S2. A check that the database answers | Readiness | `db.sql("select 1").update()` works today. A function `ping()` would let a driver use its own cheaper way |
| S3. A span for each statement, with its text and never its values | Traces (OPS-02) | The pool runs every statement, so one place makes the span. The text is a literal, so it is safe to show |
| S4. An action after a commit | Events that must not go out before the data is safe (TX-07) | jumper-tx, on its handle. A kept connection of 0.1 has no such thing |
| S5. A database for a test: a schema of its own for each test, or work that is undone | TST contracts | A kept connection with `begin` and `rollback` works for one connection. A store that takes `jumper::SqlClient&` does not use it: jumper-test needs a client that hands every statement the same connection, which is a second way to build `jumper::SqlClient`. It is a constructor for the library, and no name of a user changes |
| S6. Which migrations ran | An information endpoint | The table. One function of a component of jumper-migrate |
| S7. A log line for a slow statement | Operations | The pool knows the time of each statement |
| S8. *Review.* A fake database, with no client library of a real one | A unit test of a class that takes `jumper::SqlClient&` | See below |

**S8, in full.** The review asked whether a small fake can be written later with no change to these headers. It can: sketch 12 is one,
on the public names alone. A session with `run` and nothing else, a driver with four functions, and `app.provide<jumper::SqlDriver>(fake)`
where the application lists no real driver. The pool, the names in the text, the check of the columns and every fault are then the real
ones. jumper-test adds what a newcomer missed, each as a function of its own header:

1. *A builder for an answer.* It names the columns with their kinds, and takes rows of plain C++ values. The newcomer wrote each
   `jumper::SqlValue` by hand, field by field.
2. *Which statement gets which answer.* By the text that the pool sends, which has the markers of the dialect, or by the order of the
   calls. The fake says which dialect it stands for, so the text is the one that production sends.
3. *The state of a transaction.* The pool reads it from the answer, and never from the text. So a fake reads the first word of each
   statement, `begin`, `commit` or `rollback`, and answers `in_transaction` or `idle`. An answer that leaves the state out loses the
   session, by the default.
4. *`reset` that answers `idle`,* so that a kept connection does not cost a new session each time.
5. *An application without a port.* The newcomer's test needed the web starter and an open port, because its module lists routes. That
   is a question for jumper-test and jumper-web, and none for these headers.

None of the five needs a new name in `sql.hpp` or in `driver.hpp`. What would need one: a fake that answers before the pool, in the
place of `jumper::SqlClient` itself. S5 has that as a second way to build the client.

- **The cost if we are wrong.** A row here is needed in 0.1 after all. Then it is added, and the owner signs the header again.
- **What would reopen it.** The thin slice, PetClinic, or a newcomer who stops at one of these rows.
