# D-70. What does a failure of the database look like, and what is the pool?

Proposed 2026-12-29 by the designer of issue #1, stage 1.
Changed again the same day, after a critic, two newcomers and a fact checker tried the headers: the changes carry the word *Review*.
The facts behind them are in `docs/research/08-data-access-facts.md`, cited here as 08 with the number of a row.
Closed in part on 2026-12-29: only the points directly under the owner's answer. The rest is still a proposal, and only the owner closes it.

**The owner's answer, 2026-12-29:** "Yes to all the questions", to eight questions with a recommendation each, and to the signature of the headers of jumper-sql.

- The settings of the pool keep the word `hikari`.
- A statement through the client that changes the settings of the session with `set` is refused.

The rest of this record is the proposal. Only the points above are decided.

Contracts: DATA-03, DATA-04, DATA-05, CTX-05.

## A failure

- **The proposal.** Every failure is a `jumper::Error`, thrown (D-06, AG-09). Its code is its kind: `jumper::codes::duplicate_key`,
  `broken_reference`, `broken_constraint`, `deadlock`, `serialization_failure`, `statement_timeout`, `lost_connection`, `no_free_connection`,
  `statement_refused`, `value_refused`, `database_failed`, `cannot_connect`. The first fault carries what the database said, as details:
  `sqlstate`, `vendor_code`, `constraint`, `said`, `answered`.
- **Why codes, and not a class for each kind.** Spring has a class for each. Here a code is the stable name of a kind of fault (ERR-01),
  a class that derives from `jumper::Error` adds no data, and a retry in 0.3 takes a list of kinds, which a list of codes is. A caller
  writes `if (error.code() != jumper::codes::duplicate_key) throw;`. *The cost:* a `catch` cannot choose by kind, so it ends with `throw;`.
- **`broken_reference` is a kind of its own.** DATA-03 asks for it. Spring puts it under the same class as every other broken rule
  (08, S-6). *Review:* from PostgreSQL 18 on, a row that is removed against a `restrict` rule has the code `23001`, and no longer `23503`
  (08, P-6). The first version made a 500 of it. Both are a broken reference now.
- **A value that the database cannot take has a code of its own, `value_refused`.** 0.1 sends a date, a UUID and JSON as text with a
  cast, so a text from a request reaches the database unchecked: `abc` for a UUID is `22P02`, and a text that is too long is `22001`
  (08, section 5). With the code of a grammar error for both, a handler could not tell a caller's bad value from a programmer's bad
  statement. Every code that begins with `22` is `JUMPER-SQL-0017`.
  - *The code alone is no reason to answer 400.* The same class holds faults of the program: a division by zero (`22012`), a sum that
    outgrew its type (`22003`), a logarithm of zero (`2201E`), a negative length (`22011`), a sequence at its end (`2200H`). The width rule
    of D-69 makes one of them more likely: `:n * 2` with an `int` of 2000000000 is `22003`. A handler that answered 400 for the whole code
    would hide a fault of the server from everybody.
  - *So the header says:* answer 400 only where the handler knows which value the failure is about, and `sqlstate` tells the case.
    `examples/handle-a-database-failure.cpp` casts one text to a date, and answers 400 for `22007`, `22008` and `22009` alone. A name that is too
    long passes on as a fault.
  - *Not chosen: two codes,* one for a text that does not fit its cast and one for the rest. The classes of PostgreSQL do not divide
    that way: `22003` is a caller's number in one statement and the program's sum in the next.
- **Review: which kind can be tried again.** `deadlock` and `serialization_failure` both say it in the header. A newcomer had to guess for
  the first.
- **The name of the broken rule is data.** `constraint` is `account_email`. So a handler can say which value is taken, as
  `examples/handle-a-database-failure.cpp` does, and takes no text apart.
- **`said` is for a log.** The first line of the database's message can hold a value of the statement:
  `invalid input syntax for type integer: "..."` (08, P-7). The line that repeats the row is dropped by the driver. No answer to a client
  shows a fault (WEB-05). *The cost if we are wrong:* a value in a log. Spring logs the whole message.
- **`answered` says whether the database itself reported the failure.** `yes`: it did, the statement has ended there, and the database has
  undone what the statement did. `no`: no report came, and nobody knows. Trial 5, point 5, needs this for a retry that must not place an
  order twice. The driver knows it, so it is in the driver's interface from the start.
  *Review:* the first version said "nothing was done" for `yes`, and two reviewers found where that is false. A procedure that commits and
  then fails leaves its row (08, section 5): the header names that exception. And a `commit` that did not come to its end may have
  saved the work. When its connection was lost, the fault says `no`. When its work was cancelled, the call ends with `jumper::Cancelled`,
  which is no `jumper::Error`, has no fault, and tells nothing.
- **The library repeats nothing.** Not a statement, not a connect after the first one of the pool.
- **A statement that returns nothing useful is no failure.** `single()` with no row is `JUMPER-SQL-0003`, as in Spring (08, S-2).
  *Review:* when a call throws for the shape of its answer, the statement has run. An `insert ... returning id` whose row does not fit has
  inserted. The header says it at `query` and at the two codes.

## Time limits and cancellation

- **A statement has no limit of its own, unless `timeout(...)` gives it one.** Spring's default is the same. Past the limit the library asks
  the database to give the statement up, awaits its answer, and throws `statement_timeout` with the database's code. The probe's
  `too-slow` expects exactly that: the kind and `57014`.
  *Review:* a statement that finished all the same gives its result, and no failure. The first version read as a failure in both cases.
  *Why not `jumper::with_timeout`:* it works too, in awaiting code, and throws `jumper::DeadlineExceeded`. But plain code has no such
  call, and the caller would not get the database's code.
- **The limit of the work passes on (CTX-05).** The wait for a connection and the statement end with what is left of it. Then the call
  ends as every wait does, with `jumper::Cancelled`, and the server answers 503 (D-64). `jumper::HttpClient` draws the same line (D-63).
- **A cancelled statement is given up at the database (DATA-05).** In every case: its own limit, the limit of the work, a client that
  went away, the stop. Spring lets the statement run to its end †.
- **Who waits for the answer.** The pool runs each statement in work of its own, and the caller waits beside it. When the caller is
  cancelled, the pool asks the database to give up and goes on waiting. The connection comes back when the answer is there and an open
  transaction is undone. After 5 seconds without that, the pool closes it. So no caller ever gets a connection with the answer of
  somebody else on it.
  *Review:* that was not enough. A request to give up that arrives late hits the statement of the next caller (08, P-9). The connection
  now serves nobody until two things have ended: the statement, and the request to give it up (D-72).
- **Review: each time says which clock counts it.** Two follow the clock of the application, so a test moves them: the wait of a caller
  for a connection, and `timeout(...)`. Three are real time, because a database does not follow the clock of a test: opening one
  connection, the 5 seconds for an answer after a request to give up, and the 10 minutes after which an idle connection is closed.
- **Opening a connection has a limit.** It is `connection-timeout`, in real time. PostgreSQL's client library has no limit of its own
  when it is used without blocking, so a host that does not answer would hold a caller for ever.
- **Which code a call gets that found no connection.** Two limits can end the wait, `connection-timeout` and `timeout(...)`, and two
  codes could fit, `no_free_connection` and `cannot_connect`. One rule decides for both limits: the state of the pool at that moment.
  With a connection open, the code is `JUMPER-SQL-0012`: the load is the cause, and the fault counts the connections. With none open, it
  is `JUMPER-SQL-0015`, with what the last attempt to open one said: the database is the cause, or no attempt has ended yet. An attempt that fails while none is open
  ends the calls that wait at once, because the library does not try again for them. *Why the state and not the limit:* a handler that
  answers 503 for a busy pool and raises an alarm for a database that is gone needs the two apart, whichever clock ran out.

## The pool

- **One bounded pool.** `maximum-pool-size`, 10, and `connection-timeout`, 30s: the names and the defaults of HikariCP, which Spring Boot uses.
  A call that waits past the limit throws `no_free_connection`, and the fault has `size`, `in_use`, `opening`, `waiting`, `waited` and `limit`. Its reason says
  the first two in words, which is what the probe reads.
- **The keys.** `jumper.datasource.url`, `.username`, `.password`, `.hikari.maximum-pool-size` and `.hikari.connection-timeout`. D-39 gives the
  rule: Spring's key with our first word. *The question, answered on 2026-12-29: the word stays.* `hikari` is the name of another project's pool, and ours is not that pool. The
  two keys mean here what they mean there, and a settings file of a Spring service works after one word is changed. *The other way:*
  `jumper.datasource.pool.*`, which is honest about the product, and which every ported file gets wrong once. CFG-04 then stops the start
  and names the closest key.
- **The address takes `jdbc:` before it.** `jdbc:postgresql://localhost:5432/timewarp` is the address of the original, unchanged.
- **The pool opens one connection at the start, and the others when they are needed.** HikariCP opens one when the pool is made, and
  fills the pool in the background, up to its size (08, H-1, H-2). *Why not:* ten connections for a service that needs two. *The cost:*
  the first requests after a start wait for a connect. It closes a connection that nobody used for 10 minutes. The other settings of
  HikariCP are not there.
- **A start without a database fails,** with `cannot_connect`. HikariCP waits for its first connection when the pool is made, and with
  Spring Boot the pool is made when the first connection is asked for (08, H-2). So a Spring service that asks for none at its start,
  with no Flyway and no JPA, starts without its database. Here every start fails.
- **`check()` opens nothing (CLI-02).** It binds the settings and lets the driver read the address. A fault there is `datasource_refused`.
- **The password is a secret field.** It reaches the driver in `jumper::SqlAddress` and stands in no fault. *Review:* a user or a password
  inside the address is refused, so the address holds no secret, and `--jumper-config` can show it. What else could decide a connection
  beside the settings, such as a variable of the environment, is the driver's affair: D-72.
- **Review: before the start and after the stop, a statement throws** `JUMPER-SQL-0004` with `why` as `not_running`. A constructor that
  reads a table gets that fault, and not a wait.
- **Review: what stays behind on a connection.** A statement through the client can change its session: `set`, `set role`, a lock of the
  session, a temporary table. The next caller of that connection would get them. Two rules now. A connection that somebody kept is put
  back as it was after its login before anybody else gets it, or it is closed (D-72). A single statement through the client is not
  followed by that, because a round trip after every statement is too dear. Two things are refused there instead, and the rest is
  documented at `SqlClient::sql`:
  - A client statement whose first word is `set` throws `JUMPER-SQL-0004` with `why` as `session_setting`, and is not sent. *Why:* such a
    statement is never useful through the client, because the next statement of the same caller can run on another connection. And it
    is silent and crosses requests: `set role`, or a setting for a tenant, would hold for the next request on that connection. The pool
    reads the first word already, so the check costs no round trip. A refusal that is added later breaks programs that run.
  - A client statement that leaves a transaction open throws: D-71.
  - `select set_config(...)`, a lock of the session and a temporary table cannot be seen in a text. They are documented, with the kept
    connection as the place for them.
- **Review, not repaired: a call that fails at once when its own work holds a connection.** A piece of work that keeps a connection and
  asks for a second one can wait for itself, for the whole `connection-timeout`. The pool cannot see that the two calls are one piece of
  work without the mark of D-74, need 2. The header says the danger, and says to send every statement of one piece of work over the kept
  connection.

- **The cost if we are wrong.** The set of kinds is too small: then a kind is added, and old code that compares codes still works. It is
  too large: a code cannot be taken away.
- **What would reopen it.** jumper-tx in 0.3, when the retry reads the kinds. A second pool in one program.
- **Rows for the map:** kinds as codes; `broken_reference`; `value_refused`; a cancelled statement; `timeout(...)`; a pool that opens when
  needed; a start without a database.
- **Where it shows:** the codes and the top of `<jumper/sql/sql.hpp>`, `examples/handle-a-database-failure.cpp`, sketches 6 and 7.
