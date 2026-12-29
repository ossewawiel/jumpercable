# D-74. What is not in the data headers, and what do they need?

Proposed 2026-12-29 by the designer of issue #1, stage 1. Changed the same day, after a newcomer wrote a program from the headers alone.
Not closed: only the owner closes a decision.

Stage 1 gives four headers: `<jumper/sql/sql.hpp>`, `<jumper/sql/driver.hpp>`, `<jumper/postgres/postgres.hpp>` and `<jumper/migrate/migrate.hpp>`. Each name
in them has an example, a sketch or a contract behind it. What follows is left out on purpose. Each row says what a user does today and
what it costs to add the thing later. Every row is an addition, unless the row says otherwise.

## 1. Left out of the four headers

| Left out | What a user does today | What it costs to add later |
|---|---|---|
| The transaction handle, propagation, a retry, actions after a commit (TX-01 to TX-08) | One connection, with `begin` and `commit` as statements (D-71) | jumper-tx, in 0.3. One function on the statement classes for TX-08 |
| SQL text that is made while the program runs | A `switch` over texts in quotes. A table whose name is a setting cannot be written (D-68) | One static function of `jumper::Sql` |
| SQL in files, and the check of every statement against a test database (D-08) | A named constant in a header. The check is planned for 0.2 | A function that reads a file at the start. The check finds every statement by a search, because each is a literal |
| A field of a struct that is a time, a date, bytes or an enum | A row function, or text with a cast in the statement (D-69) | Need 1 below. Then nothing in `sql.hpp` |
| A date, a time of day, an interval, a UUID, an array and JSON as values of their own | Text, with a cast in the statement | One more `SqlValue::Kind` for each. **Not free:** every driver must learn the new kind |
| A struct inside a row, and a list of rows inside a row | Two statements, and a loop that puts the parts together: `examples/query-a-database.cpp` | Spring Data JDBC's aggregates, tier 3 |
| Rows one at a time, for a large result | The whole answer in memory. `limit` and `offset` in the statement | A fourth ending of `query`, and a function of `SqlSession` |
| Many rows in one call: a batch | A loop of statements on one connection | A function on the statement, and one of `SqlSession` |
| A value without a name, for `?` | A name (D-68) | Not planned |
| The id that the database made, without `returning` | `insert ... returning id` on PostgreSQL. MariaDB has it too. MySQL has not | One field of `SqlAnswer` |
| A time limit for every statement, as a setting | `timeout(...)` on a statement. The request's own limit holds for all (D-70) | One key under `jumper.datasource` |
| The other settings of the pool: a least number of idle connections, the longest life of a connection, a test query | Fixed behaviour: one connection at the start, the others when needed, closed after 10 minutes without use | A key each |
| Two databases in one program | One | A tag on the pool and the clients. The container has tags |
| A read replica, and a choice of host | One host in the address | A driver's own affair, in its address |
| A statement that is prepared once and kept | Each statement is sent with its values, and the database plans it each time | Inside a driver. No header changes |
| What the pool is doing, as numbers | The fault of an exhausted pool has them | Need S1 below |
| For migrations: repeatable and undo files, callbacks, a baseline, several schemas, a report without a change, files inside the program | Versioned files in a folder (D-73) | A key or a kind of file each |
| A marker other than `$1` and `?`, for a third database | Its driver cannot be written | One more value of `SqlDialect::Marker` |
| A helper that escapes `%` and `_` in a value for `like` | The caller escapes them. The header says that the library does not | One free function |
| A sentence of our own for a query that is awaited without `.list()`, and for a connection that is used without `co_await` | The compiler's own words, which name the class | Two overloads that exist only to say what to write |
| A fake database for a test | A test database with the real migrations, and work that is undone: `examples/test-against-a-database.cpp`. Or a driver of the test's own: sketch 12 | jumper-test, in stage 2 |

## 2. What the headers need from a signed header

Stage 1 changed no line of code in a signed header. It corrected two comments in `container.hpp`, in a commit of their own, so that they say
what D-61 says: the start does not find four rare kinds of object, and a row holds null when the object can hold no middleware or when
nothing can tell.

1. **`describe.hpp`: a moment in time and bytes as kinds of field.** D-69 has the need and what happens without it. It repeats need 2 of
   D-66. The database probe is the first place where its absence costs a judged answer.
2. **`context.hpp`, for 0.3 and not for 0.1: a mark that says "this work has a transaction open".** `02-architecture.md`, section 2.4, has it
   in the design. TX-08 cannot be kept without it (D-71). Nothing of 0.1 needs it.
3. **`app.hpp`: nothing.** The pool and the migrations use the phases and the stop functions as they are (D-43).

## 3. What stage 2 needs from these headers

Stage 2 designs jumper-telemetry, jumper-ops and jumper-test. It will ask these of jumper-sql. None is in a header yet, and each is an
addition:

| Stage 2 needs | For | What it is here |
|---|---|---|
| S1. The numbers of the pool: open, in use, waiting, the limit | Metrics, and a line of the health answer (OPS-01) | The pool has them for the fault of DATA-04. One struct and one function on `jumper::SqlClient` |
| S2. A check that the database answers | Readiness | `db.sql("select 1").update()` works today. A function `ping()` would let a driver use its own cheaper way |
| S3. A span for each statement, with its text and never its values | Traces (OPS-02) | The pool runs every statement, so one place makes the span. The text is a literal, so it is safe to show |
| S4. An action after a commit | Events that must not go out before the data is safe (TX-07) | jumper-tx, on its handle. A kept connection of 0.1 has no such thing |
| S5. A database for a test: a schema of its own for each test, or work that is undone | TST contracts | A kept connection with `begin` and `rollback` works for one connection. A store that takes `jumper::SqlClient&` does not use it: jumper-test needs a client that hands every statement the same connection, which is a second way to build `jumper::SqlClient` |
| S6. Which migrations ran | An information endpoint | The table. One function of a component of jumper-migrate |
| S7. A log line for a slow statement | Operations | The pool knows the time of each statement |

- **The cost if we are wrong.** A row here is needed in 0.1 after all. Then it is added, and the owner signs the header again.
- **What would reopen it.** The thin slice, PetClinic, or a newcomer who stops at one of these rows.
