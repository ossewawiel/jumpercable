# D-70. What does a failure of the database look like, and what is the pool?

Proposed 2026-12-29 by the designer of issue #1, stage 1. Not closed: only the owner closes a decision.

Contracts: DATA-03, DATA-04, DATA-05, CTX-05.

## A failure

- **The proposal.** Every failure is a `jumper::Error`, thrown (D-06, AG-09). Its code is its kind: `jumper::codes::duplicate_key`,
  `broken_reference`, `broken_constraint`, `deadlock`, `serialization_failure`, `statement_timeout`, `lost_connection`, `no_free_connection`,
  `statement_refused`, `database_failed`, `cannot_connect`. The first fault carries what the database said, as details: `sqlstate`,
  `vendor_code`, `constraint`, `said`, `answered`.
- **Why codes, and not a class for each kind.** Spring has a class for each. Here a code is the stable name of a kind of fault (ERR-01),
  a class that derives from `jumper::Error` adds no data, and a retry in 0.3 takes a list of kinds, which a list of codes is. A caller
  writes `if (error.code() != jumper::codes::duplicate_key) throw;`. *The cost:* a `catch` cannot choose by kind, so it ends with `throw;`.
- **`broken_reference` is a kind of its own.** DATA-03 asks for it. Spring puts it under the same class as every other broken rule.
- **The name of the broken rule is data.** `constraint` is `account_email`. So a handler can say which value is taken, as
  `examples/handle-a-database-failure.cpp` does, and takes no text apart.
- **`said` is for a log.** The first line of the database's message can hold a value of the statement:
  `invalid input syntax for type integer: "..."`. The line that repeats the row is dropped by the driver. No answer to a client shows a
  fault (WEB-05). *The cost if we are wrong:* a value in a log. Spring logs the whole message.
- **`answered` says whether the statement was done.** `yes`: the database refused it, and nothing was done. `no`: no answer came, and
  nobody knows. Trial 5, point 5, needs this for a retry that must not place an order twice. The driver knows it, so it is in the
  driver's interface from the start.
- **The library repeats nothing.** Not a statement, not a connect after the first one of the pool.
- **A statement that returns nothing useful is no failure.** `single()` with no row is `JUMPER-SQL-0003`, as in Spring.

## Time limits and cancellation

- **A statement has no limit of its own, unless `timeout(...)` gives it one.** Spring's default is the same. Past the limit the library asks
  the database to give the statement up, awaits its answer, and throws `statement_timeout` with the database's code. The probe's
  `too-slow` expects exactly that: the kind and `57014`.
  *Why not `jumper::with_timeout`:* it works too, in awaiting code, and throws `jumper::DeadlineExceeded`. But plain code has no such
  call, and the caller would not get the database's code.
- **The limit of the work passes on (CTX-05).** The wait for a connection and the statement end with what is left of it. Then the call
  ends as every wait does, with `jumper::Cancelled`, and the server answers 503 (D-64). `jumper::HttpClient` draws the same line (D-63).
- **A cancelled statement is given up at the database (DATA-05).** In every case: its own limit, the limit of the work, a client that
  went away, the stop. Spring lets the statement run to its end †.
- **Who waits for the answer.** The pool runs each statement in a scope of its own, and the caller waits beside it. When the caller is
  cancelled, the pool asks the database to give up and goes on waiting. The connection comes back when the answer is there and an open
  transaction is undone. After 5 seconds without that, the pool closes it. So no caller ever gets a connection with the answer of
  somebody else on it.

## The pool

- **One bounded pool.** `maximum-pool-size`, 10, and `connection-timeout`, 30s: the names and the defaults of HikariCP, which Spring Boot uses.
  A call that waits past the limit throws `no_free_connection`, and the fault has `size`, `in_use`, `waiting` and `waited`. Its reason says
  the first two in words, which is what the probe reads.
- **The keys.** `jumper.datasource.url`, `.username`, `.password`, `.hikari.maximum-pool-size` and `.hikari.connection-timeout`. D-39 gives the
  rule: Spring's key with our first word. *The question:* `hikari` is the name of another project's pool, and ours is not that pool. The
  two keys mean here what they mean there, and a settings file of a Spring service works after one word is changed. *The other way:*
  `jumper.datasource.pool.*`, which is honest about the product, and which every ported file gets wrong once. CFG-04 then stops the start
  and names the closest key.
- **The address takes `jdbc:` before it.** `jdbc:postgresql://localhost:5432/timewarp` is the address of the original, unchanged.
- **The pool opens one connection at the start, and the others when they are needed.** HikariCP opens all of them by default †. *Why not:*
  ten connections for a service that needs two. *The cost:* the first requests after a start wait for a connect. It closes a connection
  that nobody used for 10 minutes. The other settings of HikariCP are not there.
- **A start without a database fails,** with `cannot_connect`. HikariCP does the same by default †.
- **`check()` opens nothing (CLI-02).** It binds the settings and lets the driver read the address. A fault there is `datasource_refused`.
- **The password is a secret field.** It reaches the driver in `jumper::SqlAddress` and stands in no fault.

- **The cost if we are wrong.** The set of kinds is too small: then a kind is added, and old code that compares codes still works. It is
  too large: a code cannot be taken away.
- **What would reopen it.** jumper-tx in 0.3, when the retry reads the kinds. A second pool in one program.
- **Rows for the map:** kinds as codes; `broken_reference`; a cancelled statement; `timeout(...)`; a pool that opens when needed.
- **Where it shows:** the codes and the top of `<jumper/sql/sql.hpp>`, `examples/handle-a-database-failure.cpp`, sketches 6 and 7.
