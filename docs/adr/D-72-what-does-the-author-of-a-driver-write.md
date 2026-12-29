# D-72. What does the author of a driver write?

Proposed 2026-12-29 by the designer of issue #1, stage 1. Changed the same day, after a newcomer wrote a program from the headers alone.
Changed again the same day, after a critic, two newcomers and a fact checker tried the headers: the changes carry the word *Review*.
The facts behind them are in `docs/research/08-data-access-facts.md`, cited here as 08 with the number of a row.
Not closed: only the owner closes a decision.

D-32 wants PostgreSQL now and MariaDB next. D-55 says how something outside the library ends a wait: with a `jumper::Completion`.

- **Two headers, three readers.** A user includes `<jumper/sql/sql.hpp>`. The author of a driver includes `<jumper/sql/driver.hpp>`, and so does
  a test that puts a driver of its own in the place of the real one (sketch 12). The owner signs both (D-09): the second one carries
  the password. *Review:* the first version said that a user never includes the second header, and then that a test may replace the
  driver. Both headers name the test now.

  | For a user | For a driver's author, and for a test with a driver of its own |
  |---|---|
  | `Sql`, `SqlClient`, `SqlStatement`, `SqlQuery`, `SqlConnection`, their awaiting forms, `SqlRow`, the codes, `starters::sql` | `SqlDriver`, `SqlSession`, `SqlAddress`, `SqlDialect`, `SqlAnswer`, `SqlColumn`, `SqlFailure`, `SqlLock`, `SqlOpened` |
  | `SqlValue`, only for a column of an unknown kind | `SqlValue`, as the form of every value |

- **A driver is a component.** Its starter is one line: `starter.add_default<jumper::SqlDriver, MariaDriver>();`. The pool asks for a
  `jumper::SqlDriver`. So a driver from outside the project needs nothing that ours does not have (AG-08).
  *Review, not closed in code:* any component can take `jumper::SqlDriver` and open a session of its own, past the pool and past DATA-01.
  The header says that a driver is for the pool, and that a review finds such a component by its include. Functions that only the pool
  can call would stop a driver that wraps another one, which a test and a tracer need.
- **Review: one function must be written, and six have a default body.** A session must run one statement: `run`. `run_script`, `give_up`,
  `reset`, `usable`, `try_lock` and `unlock` each have a body that says "this database cannot", in the way that is safe. A script and a lock
  are refused. `give_up` says that it could not ask. `reset` says that the session is lost. `usable` says yes. So a driver for a test is one
  function (sketch 12), and a database without named locks still has a driver. A driver itself tells four things: its name, its dialect,
  the faults of an address, and how a session is opened.
- **Review: how the header grows.** D-74 plans rows one at a time and a batch as new functions of a session. A pure virtual one breaks
  every driver that exists. Three rules stand in the header now. A new function has a default body. A new field comes at the end of
  its struct, with a default that means what the pool did before, and a driver fills these structs by the names of their fields. A new
  kind of value reaches only a driver that can take it (D-69).
- **The pool does what every database needs the same way.** It finds the names in the text, keeps the time limits, decides when to give
  up, cleans a connection, and turns a failure into a `jumper::Error`. *Why:* the scanner for names, quotes and comments is the part where a
  mistake is an injection. It exists once, and `SqlDialect` tells it the few things in which PostgreSQL and MariaDB differ.
  *Review:* three flags more. PostgreSQL has a comment inside a comment (08, section 5). MariaDB begins a comment with `--` only before
  white space, and runs what stands in `/*! ... */`. Without the flags the pool finds a name inside a comment, or misses one.
- **Review: a statement that was given up cannot hit the next one.** The first version let `give_up` return "when the request is on its
  way". A cancel request of PostgreSQL names a server process, and no statement (08, P-9). A request that arrives late cancels what that
  process runs by then: the statement of the next caller, who gets a time-out for nothing. Now:
  - `give_up` returns true when the database has taken the request. PostgreSQL has closed the connection that carried it. MariaDB has
    answered `KILL QUERY`.
  - The pool uses the session again only when the call in flight and `give_up` have both ended.
  - `give_up` returns false when it could not ask, and the pool then closes the session. The first version could not say so, and a
    MariaDB server with no free login has no way to be asked.
  - It serves every call that can wait: `run`, `run_script`, `try_lock` and `unlock`.
- **Review: a driver runs in work of the pool, and never in the work of the caller.** After `jumper::Cancelled` no wait of the same work
  succeeds (D-50). In the work of a request, `give_up` would end at its first wait. So the limit of a request reaches a driver only as a
  call of `give_up`. `jumper::Cancelled` reaches a driver in two cases: an `open` that took too long, and a session that the pool gives up
  for lost. In both the pool destroys what is left.
- **A failure is a value, with its kind.** Only the driver knows that `23505` and `1062` both mean a duplicate key.
  *Review:* `answered` has one definition: the database itself reported the failure (D-70). A connection that was found dead, the codes
  `08007` and `40003`, and every doubt are "no". A function of a driver that throws all the same loses its session: the pool destroys it,
  and hands the exception to the caller. `SqlFailure` has two fields more, `stage` and `fix`: only the driver knows at which step a
  connection failed, and what to change in the address.
- **Review: the state after a statement has four values, and the default is `lost`.** `failed_transaction` is new (D-71). A driver that
  forgets the field loses its session. With the first default, `idle`, it gave an open transaction to the next caller. A driver reads
  the state from the answer of the database, and never from the text. The pool sends one statement of its own: `rollback`, through `run`.
- **Review: a session can be put back, and can say that it is dead.** `reset` puts a session back as it was after its login. The pool
  calls it for a connection that somebody kept (D-70). `usable` says, without a wait, whether the other side has closed the connection.
  The pool asks before it hands out a session that was idle, so a restart of the database does not cost one failed request for each idle
  connection.
- **Review: a column says its kind and its width,** so the pool checks a result once, also with no row (D-69). Its `type` is the name
  that the database has for it, or what the driver knows: PostgreSQL's client library gives a number for a type, and a name only for
  the types that the driver has a table of.
- **The values travel apart, in the interface itself.** `run(text, values)` has no form with the values in the text. A driver that has no
  such call in its database cannot be written against this header, which is intended (DATA-01).
- **A script has no values.** `run_script` is for the file of a migration. It is the one place where text that was not written in the
  code reaches a database.
- **The lock is a function of the session, and it never waits.** jumper-migrate needs a lock that holds across programs (DATA-06) and ends
  with its connection. *Review:* the first version had `lock(name)`, which waited with no limit. MariaDB's `GET_LOCK` has no such wait,
  and a wait inside the database is a statement in flight, which a time limit of the database's own can end. Now `try_lock` tries once,
  and the caller tries again (D-73). Whom a lock keeps out differs: the sessions of one database in PostgreSQL (08, P-11), and those of
  the whole server in MariaDB. Each driver's header says it, and says how a name becomes a lock of its database.
- **One session, one event loop.** The pool calls every function of one session on one loop, also `give_up` and the destructor. So a
  driver needs no lock between `run` and `give_up`. The pool destroys every session before the driver.
- **A wait of a driver ends through `jumper::Completion`.** A completion copies its value, and a `SqlOpened` holds a session that cannot
  be copied. The header says to complete with what the callback gave, and to build the `SqlOpened` in the task: the first newcomer's one
  compile error was this. A client library with callbacks or threads of its own completes it from any thread: sketch 10 is such a
  driver, for MariaDB. jumper-postgres uses the sockets of the library itself, which have no public header (D-65).
  *Review, a need:* the second newcomer wrote a driver on PostgreSQL's own client library from the public headers. That library hands out
  a socket and expects the program to wait for it. No public header has such a wait, so the driver brought a thread of its own. D-74,
  section 2, records the need and who has it.
- **Review: no function of a driver holds the event loop.** The lookup of a host name blocks in both client libraries. The header says
  to send such a call through `jumper::blocking`.
- **Review: sketch 10 was wrong in the two places that matter.** It took its lock with a wait of -1, for which MariaDB takes no lock
  and reports no error, so two programs would have migrated at once. And it said `answered` for every failure, also for a connection
  that broke, so a caller might repeat an order that was placed. Both are corrected, and the sketch shows `give_up` with its answer.
- **No type of a database's own client library is in a header.** `<jumper/postgres/postgres.hpp>` holds a starter and a comment.
- **One driver in one program.** Two starters of drivers in `main` have two defaults for one type, and the start says so. *To add a
  second database later:* a tag on the pool and the clients, which the container has.

## jumper-postgres

The header says which address it reads, what decides a connection, what the session is set to, what each C++ value is in PostgreSQL,
what each column is, and which code of the database is which kind.

- **Review: the settings decide a connection, and nothing beside them.** PostgreSQL's client library fills a parameter that the program
  leaves out from a variable of the environment, and reads a password file (08, P-3). So `PGSSLMODE=disable` or `PGOPTIONS` on a machine
  would change a connection that the settings describe, and nobody would see why. The driver gives the library each parameter itself,
  so those variables do not count, and the header lists them. A password setting that is empty sends no password: not `PGPASSWORD`, and
  not the password file. *Why:* `--jumper-config` shows the settings, and a connection must not depend on what it does not show.
  *The cost:* a machine that is set up with `PGPASSWORD` names the password as `JUMPER_DATASOURCE_PASSWORD`.
  *Not proven:* that every such variable can be overruled, because the library treats an empty value as one that was not given. The
  builder proves it with a test that sets each variable.
- **`sslmode` is `prefer` when the address does not say.** That is the default of PostgreSQL's own client library and of its JDBC driver
  (08, P-1): the connection is encrypted when the server offers it, and nobody checks who the server is. The header says to set
  `verify-full` and `sslrootcert` for a database on another network. *The other way:* refuse a connection that is not checked, unless the
  address says `sslmode=disable`. It is safer, and it breaks every local database of a developer and of a test at the first start.
- **Review: the plain password goes out only where nobody can read it.** By default the client library takes any way of login that the
  server asks for, also the password as plain text (08, P-2). With `prefer`, whoever stands between the program and the database can ask
  for it. The driver now takes the plain-text way only when `sslmode` is `require` or stronger, or when the host is this computer.
  Everywhere else it takes `scram-sha-256` and `md5`, and refuses a server that asks for the plain password, with a fix that names the
  two ways out. `verify-full` and `verify-ca` need `sslrootcert`, a file or the word `system` (08, P-4), and are a fault without it.
  *The cost:* an old server that asks for the plain password over a connection without TLS is refused, until the address says
  `sslmode=require` or the server changes. *What it does not stop:* with `require`, the connection is encrypted and the server is still
  not checked. Only `verify-full` checks it. These two paragraphs of the header are defaults about security, so the owner should read
  them, though the header is not on the list of D-09.
- **Review: the login sets the session** to UTC, ISO dates, UTF-8 and standard strings (D-69). `reset` is `discard all`.
  *Not proven:* that the four settings hold after `discard all`. They do when they travel as parameters of the connection, which become
  the defaults of the session †. The builder tests it.
- **Review: a cancel request that does not block exists,** from version 17 of the client library on (08, P-8). The first version of this
  record had left that open. The driver waits until the server has closed the connection of the request, as the blocking call of the
  library does for the same reason (08, P-9).
- **Review: more codes have a kind.** `23001` is a broken reference, and codes that begin with `22` are a refused value (D-70). `25P04`
  and `57P05` are a lost connection, beside `25P03`. `55P03` stays a time-out, and the header says that `nowait` gives it too.
- **Review: the fault of a connection that could not be opened** has the address, the stage and what the library said. It has no
  `sqlstate` as a rule: the client library gives a code for a statement, and none for a connection.
- **Review: what a statement can hold.** At most 65,535 values, of which each element of a list is one. The header says it. The database
  refuses more, aloud, and no code of ours names it.

- **The cost if we are wrong.** The interface is too narrow for a database that is not like these two: one that cannot give a statement
  up, or one that streams rows. Its driver then leaves the default bodies, and the pool closes a connection where it would have used it
  again.
- **What would reopen it.** The MariaDB driver in 0.2. A driver for a database that streams rows.
- **The question for the owner.** *May the PostgreSQL driver refuse to send the password as plain text over a connection that is not
  encrypted, and ignore `PGPASSWORD` and its like?* *Recommended:* yes to both. *The cost if wrong:* a setup that worked with PostgreSQL's
  own tools needs one setting more here, and the fault says which.
- **Rows for the map:** the JDBC driver interface, which the map has already; what decides a connection.
- **Where it shows:** `<jumper/sql/driver.hpp>`, `<jumper/postgres/postgres.hpp>`, sketches 10 and 12.
