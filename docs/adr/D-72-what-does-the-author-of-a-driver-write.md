# D-72. What does the author of a driver write?

Proposed 2026-12-29 by the designer of issue #1, stage 1. Changed the same day, after a newcomer wrote a program from the headers alone.
Not closed: only the owner closes a decision.

D-32 wants PostgreSQL now and MariaDB next. D-55 says how something outside the library ends a wait: with a `jumper::Completion`.

- **Two headers, two readers.** A user includes `<jumper/sql/sql.hpp>`. The author of a driver includes `<jumper/sql/driver.hpp>`. No name of the
  second header appears in a program that only uses a database, with one exception: a test may replace `jumper::SqlDriver` (sketch 12).
  The owner signs both (D-09): the second one carries the password.

  | For a user | For a driver's author |
  |---|---|
  | `Sql`, `SqlClient`, `SqlStatement`, `SqlQuery`, `SqlConnection`, their awaiting forms, `SqlRow`, the codes, `starters::sql` | `SqlDriver`, `SqlSession`, `SqlAddress`, `SqlDialect`, `SqlAnswer`, `SqlColumn`, `SqlFailure`, `SqlOpened` |
  | `SqlValue`, only for a column of an unknown kind | `SqlValue`, as the form of every value |

- **A driver is a component.** Its starter is one line: `starter.add_default<jumper::SqlDriver, MariaDriver>();`. The pool asks for a
  `jumper::SqlDriver`. So a driver from outside the project needs nothing that ours does not have (AG-08).
- **The interface is six waits and three facts.** A driver opens a session. A session runs one statement, runs a script, asks the
  database to give up, takes a named lock and gives it back. A driver tells its name, its dialect, and the faults of an address.
- **The pool does what every database needs the same way.** It finds the names in the text, keeps the time limits, decides when to give
  up, cleans a connection, and turns a failure into a `jumper::Error`. *Why:* the scanner for names, quotes and comments is the part where a
  mistake is an injection. It exists once, and `SqlDialect` tells it the few things in which PostgreSQL and MariaDB differ.
- **A driver never sees a cancelled wait that it must clean up after.** The pool awaits every `run` to its end. To end one early it calls
  `give_up` and goes on awaiting. Only when it gives the session up for lost does it cancel the `run`, and then it destroys the session.
  *Why:* after `jumper::Cancelled` no wait succeeds (D-50), so a driver could not read the answer to its own cancel request. This way it
  does not have to. PostgreSQL's cancel request and MariaDB's `KILL QUERY` both fit `give_up`: each goes over a connection of its own.
- **A failure is a value, with its kind.** Only the driver knows that `23505` and `1062` both mean a duplicate key. `SqlFailure::answered`
  says whether the database itself refused (D-70).
- **The values travel apart, in the interface itself.** `run(text, values)` has no form with the values in the text. A driver that has no
  such call in its database cannot be written against this header, which is intended (DATA-01).
- **A script has no values.** `run_script` is for the file of a migration. It is the one place where text that was not written in the
  code reaches a database.
- **The lock is a function of the session.** PostgreSQL has `pg_advisory_lock`, MariaDB has `GET_LOCK`. jumper-migrate needs one that holds
  across programs (DATA-06) and ends with its connection.
- **One session, one event loop.** The pool calls every function of one session on one loop, also `give_up`. So a driver needs no lock
  between `run` and `give_up`. The newcomer asked, and the first version said "its event loops".
- **A wait of a driver ends through `jumper::Completion`.** A completion copies its value, and a `SqlOpened` holds a session that cannot
  be copied. The header says to complete with what the callback gave, and to build the `SqlOpened` in the task: the newcomer's one
  compile error was this. A client library with callbacks or threads of its own completes it from any
  thread: sketch 10 is such a driver, for MariaDB, in sixty lines. jumper-postgres uses the sockets of the library itself, which have no
  public header (D-65).
- **No type of a database's own client library is in a header.** `<jumper/postgres/postgres.hpp>` holds a starter and a comment.
- **One driver in one program.** Two starters of drivers in `main` have two defaults for one type, and the start says so. *To add a
  second database later:* a tag on the pool and the clients, which the container has.

## jumper-postgres

- The header says which address it reads, what each C++ value is in PostgreSQL, and which code of the database is which kind.
- **`sslmode` is `prefer` when the address does not say.** That is the default of PostgreSQL's own client library and of its JDBC driver †:
  the connection is encrypted when the server offers it, and nobody checks who the server is. The header says to set `verify-full` for a
  database on another network. *The other way:* refuse a connection that is not checked, unless the address says `sslmode=disable`. It
  is safer, and it breaks every local database of a developer and of a test at the first start. This is a default about security, so the
  owner should read that paragraph of the header, though the header is not on the list of D-09.
- **Not checked by the designer:** whether the client library of PostgreSQL offers a cancel request that does not block in the version that
  the build pins. If it does not, the driver sends the request from the pool for blocking calls. The interface is the same.

- **The cost if we are wrong.** The interface is too narrow for a database that is not like these two: one without named locks, or one
  that cannot give a statement up. Its driver then fails the lock with a failure, and `give_up` does nothing: the pool closes the
  connection after 5 seconds.
- **What would reopen it.** The MariaDB driver in 0.2. A driver for a database that streams rows.
- **Rows for the map:** the JDBC driver interface, which the map has already.
- **Where it shows:** `<jumper/sql/driver.hpp>`, `<jumper/postgres/postgres.hpp>`, sketch 10.
