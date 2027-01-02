# D-72. What does the author of a driver write?

Proposed 2026-12-29 by the designer of issue #1, stage 1. Changed the same day, after a newcomer wrote a program from the headers alone.
Changed again the same day, after a critic, two newcomers and a fact checker tried the headers: the changes carry the word *Review*.
The facts behind them are in `docs/research/08-data-access-facts.md`, cited here as 08 with the number of a row.
Closed in part on 2026-12-29 and 2026-12-30: only the points directly under the owner's answers. The rest is still a proposal, and only the owner closes it.

**The owner's answer, 2026-12-29:** "Yes to all the questions", to eight questions with a recommendation each, and to the signature of the headers of jumper-sql.

- The PostgreSQL driver sends a plain-text password only to a server whose identity was checked, or to this computer.

**The owner's answer, 2026-12-30:** "Ja vir alles, ek teken" (yes to everything, I sign), to sixteen questions with a recommendation each.

- The PostgreSQL driver uses only the settings of the program. It ignores `PGPASSWORD` and its like, and a program that finds `PGSERVICE` set does not start.

The rest of this record is the proposal. Only the points above are decided.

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
  kind of value can reach a driver that does not know it, and that driver refuses it (D-69): the pool cannot know what a driver knows.
  So the header says to write a `default` in every `switch` over a kind. Without one, a new kind stops the build of a driver where
  warnings are errors.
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
  jumper-migrate sends text of its own too: the statements for its table through `run`, and each file through `run_script`.
- **A session can be put back, and can say that it is dead.** `reset` puts a session back as it was after its login. The pool
  calls it for a connection that somebody kept (D-70).
  - *The order.* A transaction that is open is undone first, with `rollback`. PostgreSQL refuses `discard all` inside a transaction (08,
    section 5).
  - *What ends a `reset` that hangs.* It is no statement that `give_up` serves. After 5 seconds of real time without an answer the pool
    cancels the call and destroys the session.
  - *What it costs.* One round trip for each kept connection that is given back, and the plans that the session had: PostgreSQL forgets
    them (08, section 5). In 0.1 that is the price of a kept connection. In 0.3 every transaction is a kept connection, and jumper-tx must
    decide whether each one pays it: a question for that record, and no change to this interface.
  - `usable` says, without a wait, whether the other side has closed the connection. The pool asks before it hands out a session that
    was idle, so a restart of the database does not cost one failed request for each idle connection.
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
  D-86 replaced the first two sentences: the header no longer promises one loop, and a driver guards what `give_up` shares with the call in flight.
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
what each column is, and which code of the database is which kind. The driver is built on PostgreSQL's own client library, from version
17 on: the limit on the ways of login needs 16, and the cancel request that does not block needs 17 (08, P-8).

What follows about that library was read in its source, in the branch `REL_18_STABLE` of PostgreSQL: 08 has each file and place, as
P-13 to P-19. Nothing of it was run.

- **The settings decide a connection, and nothing beside them.** The library fills a parameter that the program leaves out from a
  variable of the environment, and reads a password file and a service file (08, P-3). So `PGSSLMODE=disable` or `PGHOSTADDR` on a machine
  would change a connection that the settings describe, and nobody would see why. *Why so strict:* `--jumper-config` shows the settings,
  and a connection must not depend on what it does not show. How the promise is kept, part by part:
  - *Every parameter.* The driver gives the library every parameter that the library knows, which the library lists itself, each from
    the settings or with the library's own default. A variable counts only for a parameter that was not given.
    Two rules for the builder: `service` is left out, because an empty one fails the connection, and a parameter that is a number gets a
    number, such as `connect_timeout=0`.
  - *A certificate in the home folder.* Without `sslrootcert`, the library reads `root.crt` in the home folder of the user, and then checks
    the server. With `prefer`, a check that fails makes it try again without encryption. So the driver names a file that is not there.
  - *An empty password.* When the parameters go as an array, an empty value counts as not given, and `PGPASSWORD` applies. In a
    connection string, `password=''` stays empty and wins (08, P-13). The password file is still read for an empty password, unless the
    parameter `passfile` names a file that is not there (08, P-14). So the driver sends a connection string, with both. The promise "an
    empty setting sends no password" can be kept.
  - *The service file.* The library reads the service that `PGSERVICE` names whenever the program names none, and an empty name does not
    switch that off (08, P-15). What the driver names still wins over the service, but a service that is not there fails the connection.
    So the smallest honest promise is a fault: a program that finds `PGSERVICE` set stops with `JUMPER-SQL-0016`, and the fault names it.
  - *The time zone and the date style.* The library has no parameter for either, so the driver asks for them in `options`. But the
    library adds `PGTZ` and `PGDATESTYLE` to the start of the connection by itself, after `options` (08, P-16), and the server takes the
    later value (08, P-17). `discard all` goes back to that same value (08, P-18). With `PGTZ=America/New_York` a day would be stored as
    the day before again (D-69). So the driver does not rely on what it sent. The server reports the four settings of the session to
    the library, and the driver reads them after the login and after each `reset`, and sets each one that differs. A default of the
    role or of the database is overruled the same way.
  *The cost:* a machine that is set up with `PGPASSWORD` names the password as `JUMPER_DATASOURCE_PASSWORD`, and one with `PGSERVICE` set
  for another program must start this one without it.
- **`sslmode` is `prefer` when the address does not say.** That is the default of PostgreSQL's own client library and of its JDBC driver
  (08, P-1): the connection is encrypted when the server offers it, and nobody checks who the server is. The header says to set
  `verify-full` and `sslrootcert` for a database on another network. *The other way:* refuse a connection that is not checked, unless the
  address says `sslmode=disable`. It is safer, and it breaks every local database of a developer and of a test at the first start.
- **The plain password goes out only to a server that was checked, or to this computer.** By default the library takes any way of
  login that the server asks for, also the password as plain text (08, P-2). Whoever stands between the program and the database can
  ask for it. Encryption alone does not stop that: `require` encrypts and checks no certificate, so the one in between shows any
  certificate and gets the password. So the driver takes the plain-text way only with `sslmode=verify-full`, or when the host has an
  address of 127.x.x.x or ::1. Everywhere else it takes `scram-sha-256` and `md5`, and refuses a server that asks for the plain
  password, with a fix that names `verify-full` with `sslrootcert`, or another way of login at the server.
  *The cost:* a server that asks for the plain password is refused until the address has `verify-full` and a certificate to trust, or
  the server changes its way of login. `scram-sha-256` is the default of PostgreSQL since version 14 †, so a server of today is not
  touched.
- **A server that asks for no password is accepted.** A local database of a developer is often set up so. Nothing is sent to such a
  server, so nothing can be taken. Who the server is, only `verify-full` tells, as for every other way of login.
- **The certificate and the mode go together.** `verify-full` and `verify-ca` need `sslrootcert`. `sslrootcert` with a mode that checks
  nothing is a fault: the library would check the certificate all the same, and the header would say that it does not. The word
  `system` works with `verify-full` alone (08, P-19), so it is a fault with any other mode.
- **The cancel request** does not block (08, P-8). The driver waits until the server has closed the connection of the request, as the
  blocking call of the library does for the same reason (08, P-9).
- **More codes have a kind.** `23001` is a broken reference, and codes that begin with `22` are a refused value (D-70). `25P04` and
  `57P05` are a lost connection, beside `25P03`. `55P03` stays a time-out, and the header says that `nowait` gives it too.
- **The fault of a connection that could not be opened** has the address, the stage and what the library said. It has no `sqlstate` as
  a rule: the client library gives a code for a statement, and none for a connection.
- **What a statement can hold.** At most 65,535 values, of which each element of a list is one. The database refuses more, aloud, and
  no code of ours names it.
- These paragraphs of the header are defaults about security, so the owner should read "What decides a connection" and "Encryption, and
  the password", though the header is not on the list of D-09.

- **The cost if we are wrong.** The interface is too narrow for a database that is not like these two: one that cannot give a statement
  up, or one that streams rows. Its driver then leaves the default bodies, and the pool closes a connection where it would have used it
  again.
- **What would reopen it.** The MariaDB driver in 0.2. A driver for a database that streams rows.
- **The two questions for the owner, both answered as recommended.** *May the PostgreSQL driver refuse to send the password as plain text unless the server was
  checked with `verify-full` or is this computer?* Yes, on 2026-12-29. *May it ignore `PGPASSWORD` and its like, and stop when `PGSERVICE` is set?* Yes, on 2026-12-30. *The cost if wrong:* a
  setup that worked with PostgreSQL's own tools needs one setting more here, and the fault says which.
- **Rows for the map:** the JDBC driver interface, which the map has already; what decides a connection.
- **Where it shows:** `<jumper/sql/driver.hpp>`, `<jumper/postgres/postgres.hpp>`, sketches 10 and 12.
