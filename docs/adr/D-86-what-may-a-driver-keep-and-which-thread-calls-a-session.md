# D-86. What may a driver keep, what is a session reset to, and which thread calls a session?

Proposed 2027-01-02 by the designer of issue #26.
Closed 2027-01-02.

**The owner's answer, 2027-01-02:** "Yes merge it", to the question whether the owner signs all four parts of the header changes, with the new contract WEB-12, so that
pull request #28 can merge. Each part had a recommendation, its price, what speaks against it and the exact words.

- A reset keeps what the driver prepared, as option D says.
- The header no longer promises one event loop for a session. The pool stays as it is.
- What is not built comes back to the owner when the build or the second measurement shows that it is wrong.

Where the text below says "proposal" or "recommended", that is what the owner decided. A claim with † is still from memory: check it before
somebody builds on it.

The figures are in `docs/releases/0.1/thin-slice.md`, section 8, "Two experiments on the CPU", cited here as TS. These are rows 12 and 27 of
section 2 there. D-72 has the rules of a driver that this record changes.

Two sentences of the signed headers each cost about a sixth of the CPU of the reference service:

| | The sentence | What it costs | Measured how |
|---|---|---|---|
| Row 12 | `postgres.hpp`: "A session is put back with `discard all`" | 16 percent of the CPU of the whole load (10 to 26). A `PUT` about 1.5 ms, and the read after it about 0.5 ms | Experiment B: a copy of the driver outside the repository, 8 rounds, less CPU in each |
| Row 27 | `driver.hpp`: "It calls every function of one session on one event loop" | 17 percent (8 to 31) | Experiment A: a copy outside the repository, 8 rounds, less CPU in each. **The copy is not complete:** see section 2 |

**The two together were never measured.** Both save work of the same statements, so nobody knows whether they give 33 percent together or
much less. The second measurement must run each alone and both together.

## 1. Row 12: what a reset keeps

The reference service prepares each statement once for each connection. `discard all` makes PostgreSQL forget them. So after each kept
connection the next requests prepare again.

`discard all` is nine commands in a row, by PostgreSQL's own manual (<https://www.postgresql.org/docs/17/sql-discard.html>, read on 2027-01-02):
`close all`, `set session authorization default`, `reset all`, `deallocate all`, `unlisten *`, `select pg_advisory_unlock_all()`,
`discard plans`, `discard temp`, `discard sequences`.

| | What a reset sends | Its price |
|---|---|---|
| A | `discard all`, as now | The 16 percent |
| B | The nine without `deallocate all` and `discard plans`, as one text | A statement that a caller prepared by hand stays in the session. See below |
| C | B, and then `deallocate` for each prepared statement whose name does not begin with `jumper_` | One more round trip for each reset, to read the names. It gives back a part of the gain, and nobody measured how much |
| **D, recommended** | B. And the driver reads the name of the command that PostgreSQL gives with each answer (`PQcmdStatus`). After a `prepare`, a `deallocate` or a `discard` in a text of a caller, the next reset of that connection sends the whole `discard all`, and the driver forgets its statements. The `discard temp` of a reset itself does not count | A comparison of a short text for each answer. Two cases remain: a `prepare` inside a function, a procedure or a `do` block †, and a `prepare` through `jumper::SqlClient`, which no reset follows. **Not built and not measured** |

**The recommendation is D.** B has the whole gain of experiment B, and it leaks: what one caller prepared by hand reaches the next caller of
that connection. D closes that for a caller who writes `prepare` as a statement, and costs a reset nothing when nobody did. A program that
prepares by hand on every request gets the whole `discard all` each time, which is today's price. **Nobody built D, and nobody measured the
comparison.** If the owner prefers B alone, the third line of row 5 in section 3 goes, and the sentence of option B's leak comes back:
"So a statement that a caller prepared with `prepare` in SQL of his own stays too, for the next caller of that connection: write `deallocate`
before the connection goes back, or prepare nothing by hand."

† Read from PostgreSQL's manual and not run: PL/pgSQL can run a command from a text with `execute`, and such a command has no answer of
its own that the driver sees.

**A reset follows a kept connection only.** The pool resets a connection that a caller kept and gave back. A statement through
`jumper::SqlClient` is followed by no reset (`libs/sql/src/pool.cpp`, `serve`). So under every option, also under A, a `prepare` through
the client stays until a caller keeps that connection and gives it back. `sql.hpp` now names `prepare` among what "stays where it was
made".

What stays clean with B, as before: every setting of the session, the role, every lock of the session, every temporary table, every open
cursor, every `listen`, and the numbers that a sequence handed out in advance.

What B and D cost:

- **With B alone, a statement that a caller prepared by hand stays.** `prepare q as ...` in SQL of the caller's own then lives as long as the
  connection. The next caller of that connection who prepares a `q` gets a failure, on that connection only. So the failure comes and goes
  with the connection that the pool hands out. D removes the case on a kept connection, but for a `prepare` inside a function, a procedure
  or a `do` block.
- **A plan lives as long as its connection, and no longer only as long as one piece of work.** PostgreSQL plans a prepared statement again
  when a table that it uses changed, when the statistics changed, and when `search_path` changed
  (<https://www.postgresql.org/docs/17/sql-prepare.html>, Notes, read on 2027-01-02). One case stays: a prepared `select *` is refused when
  its columns are no longer the same (SQLSTATE 0A000). That comes after a change to a table, or when `search_path` or a temporary table
  gives the name another table. A statement that somebody removed with `deallocate all` is refused with 26000.
- **A failure that passed must not last. This is row 13 of the slice, and the words of section 3 answer it whole.** The slice forgets the
  statement and sends once more, but only outside a transaction: inside one it returns before it forgets
  (`libs/postgres/src/driver.cpp`, in `run`). So after a migration, each later use of that text on that connection failed again inside a
  transaction. The words now: the driver forgets the statement in both cases. Outside a transaction it prepares again and sends once more,
  and the caller sees nothing. Inside one the caller gets the failure, because the database has ended his transaction. **The price is one
  failed transaction for each connection and each text,** because each connection keeps its own statements. Only a refusal of the kept
  statement itself counts, before it has begun: the same code from inside a function or a procedure goes to the caller. The slice does not
  tell these apart for 26000.
- **The number of kept statements has a bound: 256 for each connection.** PostgreSQL holds them in its own memory. The slice stops
  preparing at 256: every later text goes unprepared for the life of the connection, also the one that the service sends most. The words
  now: for one text more, the driver drops the one that was unused longest. The price: a program that builds more than 256 different texts,
  such as an `in (...)` of every length, pays a drop and a prepare for each. **Not built and not measured.**

Where Spring stands: its pool, HikariCP, sends no `discard all` when a connection goes back, and PostgreSQL's JDBC driver keeps a statement
that ran five times prepared for the life of the connection †. So B moves toward Spring, and stays stricter than Spring in every other part.

## 2. Row 27: which thread calls a session

A plain thread that sends a statement wakes an event loop, and the loop wakes the thread: two changes of thread for each statement.
Experiment A ran the coroutine of the driver on the plain thread itself. Where the driver waited for its socket, the thread waited.

**What the copy of experiment A left out** (TS): a statement with a time limit still went by the loop. Nothing ended a statement of a plain
thread early when its request was cancelled. `give_up` would have to come from another thread. "So a complete form gives up a part of the
gain. How much is **not measured**."

| | What `driver.hpp` says | Its price |
|---|---|---|
| A | "on one event loop", as now | The 17 percent stay, whatever a later measurement shows, until the signed header changes again |
| B | The functions of a session run on the thread of the caller | The header promises what is not built, and what was measured only in a form that is not complete |
| **C, recommended** | The header promises a driver less: never two at the same moment, and no word on which thread. The pool of 0.1 still uses one loop | A driver loses what it could rely on. See below. No gain in CPU until the pool is changed |

**The recommendation is C.** The signed header stops promising the event loop. The pool does not change with this record. When a complete
form is built and measured, the pool may use it with no new signature. When the measurement is poor, the pool stays as it is, and nothing is lost
but a promise that no driver needed.

**The safety that C costs**, in the words of the task: what a driver could rely on, and cannot any more.

1. **Nothing in a session may belong to one thread.** Under the old words a session lived on one loop, so a driver could keep state of a
   client library that is bound to a thread. Under the new words the next call may come from another thread. PostgreSQL's library allows that:
   it is safe for threads from version 17 on, and only forbids two threads on one connection at the same moment
   (<https://www.postgresql.org/docs/17/libpq-threading.html>, read on 2027-01-02). A library that must be told about each thread that uses
   it gives its driver that duty.
2. **`give_up` may run at the same moment as the call that it ends, on another thread.** Under the old words the two took turns on one
   loop, "only where one of them waits", so a driver needed no lock. Under the new words the driver guards what the two share. This is the
   one place where a mistake is a data race, and no compiler sees it. The cancel request of PostgreSQL travels over a connection of its
   own. But the object of that request is made from the session's connection: `PQcancelCreate` reads it, and the slice calls it inside
   `give_up`, while a statement is in flight (`libs/postgres/src/driver.cpp`). On one loop that is safe. From another thread it is a read
   beside a write. So the header tells the author: make that object before the call, or guard the connection. It also says that a
   `give_up` has ended before the destructor of its session runs.
3. **A driver never holds up the thread that calls it.** The first form of this record also said how a wait behaves on the thread of a plain
   caller. Those sentences are gone: `async.hpp` says that a task runs every step on one event loop, nobody ran such a wait, and "in no other
   way" shut out the wait of our own driver for its socket. What is left: a driver waits with `co_await`, and a call that blocks goes into
   `jumper::blocking`.
4. **Every driver that exists was written under the stronger words.** That is the PostgreSQL driver, and each driver of a test. They stay
   right for as long as the pool uses one loop. Before the pool calls a session from a plain thread, each is read again for points 1 to 3.

What the pool must solve before it uses the thread of a caller, and what no header says: a time limit for such a statement, its end when the
request is cancelled, and a `give_up` from another thread. These decide how much of the 17 percent is left.

## 3. The exact words

Eight places in three headers. Rows 6 and 7 of D-87 are in the same two headers.

| # | Header | The words now | The exact words | The reason | The price |
|---|---|---|---|---|---|
| 1 | `driver.hpp`, "Who calls a driver" | "It calls every function of one session on one event loop, the destructor too: two of them never run at the same moment, and they take turns only where one of them waits. Another session can have another loop." | "The functions of one session never run at the same moment, the destructor too, with the one exception of `give_up` below. A driver does not rely on which thread calls them: the next call may come on another one. So a session keeps nothing that belongs to one thread. The pool of 0.1 uses one event loop for each session. A later pool may not, and this header then stays as it is." | Row 27, option C | Section 2, points 1 and 4 |
| 2 | The same part, the next line | "It calls the functions of one session one at a time, and awaits each to its end. `give_up` is the one exception: the pool calls it while another call is in flight. `usable` is called only between calls." | "It calls the functions of one session one at a time, and awaits each to its end. `give_up` is the one exception: the pool calls it while another call is in flight, and it may come from another thread, at the same moment. So a driver guards what `give_up` shares with the call in flight. The connection is such a thing: a client library may read it to make the object of a cancel request, as PostgreSQL's `PQcancelCreate` does. So a driver makes that object before the call, or guards the connection, and never holds that guard while it waits for the database: `give_up` would wait for the call that it must end. A `give_up` has ended, by itself or cancelled by the pool, before the destructor of its session runs. `usable` is called only between calls." And at `SqlSession::give_up`: "It may run on another thread than the call in flight, at the same moment: see "Who calls a driver" at the top." | Without it, row 1 would say "never at the same moment" and the pool could break it with `give_up` | Section 2, point 2 |
| 3 | `driver.hpp`, "What every driver promises", a new line after the one about `jumper::Completion` | | "A driver waits with `co_await`, and never holds up the thread that calls it. A call of a client library that blocks goes into `jumper::blocking`." | What a driver may rely on no longer says which thread. So the header says what it must not do on any | Section 2, point 3 |
| 4 | `driver.hpp`, `SqlSession::reset` | "So a reset costs one round trip for each kept connection, and whatever the database must build again after it: PostgreSQL forgets the plans of the session." | "Puts the session back as it was after the login: no setting of the session, no lock of the session, no temporary table. A driver may keep what it has prepared: a statement that it prepared for a text, and the plan that the database made for it. Its header states how many it keeps, and what happens to one more. When the database says that a kept one is gone, or has other columns now, the driver forgets it, also inside a transaction. Outside a transaction it prepares again and sends the statement once more, and the caller sees nothing. A statement that a caller prepared by hand on a kept connection does not reach the next caller, and the header of the driver names each case in which it can. An answer with `idle` says that the session is put back. With any other answer the pool closes the session." And later: "So a reset costs one round trip for each kept connection." | Rows 12 and 13. The header of a driver could not keep a prepared statement and also put the session back "as it was after the login" | Section 1 |
| 5 | `postgres.hpp`, "What the driver does for the pool", three lines for one | "A session is put back with `discard all`, and then set as "The session" says." | "A session is put back with the parts of `discard all` but two, sent as one text: `close all`, `set session authorization default`, `reset all`, `unlisten *`, `select pg_advisory_unlock_all()`, `discard temp` and `discard sequences`. Then it is set as "The session" says. The two parts that are left out are `deallocate all` and `discard plans`: the driver prepares a text on its first use, under a name that begins with `jumper_`, and keeps it and its plan over a reset." | Row 12, option B | Section 1 |
| | | | "It keeps at most 256 statements for one connection. For one text more it drops the one that was unused longest, and prepares the new one. When PostgreSQL says that a kept statement is gone (26000), or that its answer has other columns now (0A000, after a change to a table, or when `search_path` or a temporary table gives the name another table), the driver forgets it, also inside a transaction. Outside a transaction it prepares the text again and sends it once more, and the caller sees nothing. Only a refusal of the kept statement itself counts, before it has begun. The same code from inside a function or a procedure goes to the caller. Inside a transaction the caller gets the failure, which has ended the transaction, and the next use of the text prepares it again." | Row 13, and the bound | One failed transaction for each connection and each text, after a change that makes a kept statement wrong |
| | | | "PostgreSQL names the command of each answer. When that was `prepare`, `deallocate` or `discard`, in a text of a caller, that caller has changed what is prepared. The `discard temp` of a reset itself does not count. After a `deallocate` or a `discard` the driver forgets every statement at once. Those that PostgreSQL still holds then stay there until the next reset of that connection, and do not count for the 256. After any of the three, the next reset sends the whole `discard all`, and the driver forgets every statement. So a statement that a caller prepared by hand on a kept connection does not reach the next caller. Two cases remain. A `prepare` that runs inside a function, a procedure or a `do` block passes unseen, and its statement can stay for as long as the connection lives. And a `prepare` through `jumper::SqlClient` is followed by no reset: its statement stays until a caller keeps that connection and gives it back." | Option D | Section 1 |
| 6 | `sql.hpp`, at `SqlConnection`, "Giving it back", one sentence added. And at `SqlClient::sql`, a `prepare` named among what the library cannot see | "The library cannot see the rest: `select set_config(...)`, a lock of the session and a temporary table stay where they were made." | "A statement that the caller prepared with `prepare` in SQL of his own is gone too, but in the case that the header of the driver names." And: "The library cannot see the rest: `select set_config(...)`, a `prepare`, a lock of the session and a temporary table stay where they were made." | The caller of a connection reads `sql.hpp`, and not the header of a driver. No reset follows a statement through the client | None |


**Row 13 of the slice** asks who prepares, for how long, and what happens when the database has lost a plan. Rows 4 and 5 answer all three:
the driver, for as long as the connection lives and within 256, and it forgets what the database refuses.


## 4. Not built yet

**Built (#30)**, with tests in `libs/postgres/tests/database_test.cpp` against PostgreSQL 17 and in `driver_test.cpp` against a server of our own:

- The reset that keeps the prepared statements, and the whole `discard all` after a `prepare`, `deallocate` or `discard` of a caller.
- The 256 statements of a connection. One more closes the one that was unused longest.
- A statement that the database refused is forgotten, also inside a transaction. The same code from inside a function goes to the caller, and
  nothing is sent twice. The driver tells the two apart by the context of the error. A server that names the values of a statement there
  (`log_parameter_max_length_on_error`) and speaks another language than English cannot be read: the caller then gets one failure, and the next
  use of the text prepares it again.
- A text that contains the word `execute` is never sent again. `explain execute` and `create table as execute` work out their arguments before
  PostgreSQL refuses the statement that the caller prepared, and that refusal looks like one of the driver's own. So a text that has the word in
  a comment or a name also gets one failure after a change to its table.
- `give_up` uses a request that the driver makes at the login, so it reads nothing of the connection. ThreadSanitizer found a race in the driver
  of before, when the server ends the connection during the request. The preset `tsan` now builds the client library with the sanitizer too,
  because the race is inside it.

**A proposal to the owner, who signs `postgres.hpp`. Not decided, and nothing is changed there yet.** Two sentences are no longer exact:

- "Only a refusal of the kept statement itself counts, before it has begun." The driver also forgets its statement when the 0A000 came from
  inside a function, or from a statement that the caller prepared. That costs one more `prepare`, and the caller does not see it.
- "Outside a transaction it prepares the text again and sends it once more, and the caller sees nothing." In two cases the caller sees one
  failure: the text contains the word `execute`, or the server shows the values in its errors and speaks another language than English.

These words would stand in the place of both: "Outside a transaction it prepares the text again and sends it once more, and the caller sees
nothing. It does so only when it is sure that the statement had not begun. Otherwise the caller gets the failure, and the next use of the text
prepares it again. That is so for a refusal from inside a function or a procedure, for a text that contains the word `execute`, and for a server
that shows the values in its errors (`log_parameter_max_length_on_error`) in another language than English."

Still open:

- The driver sees a `prepare` of a caller by the command of the answer. One that runs inside a function or a `do` block has another command, so
  the reset keeps what it prepared.
- The pool calls each session on one event loop. No wait of `async.hpp` was ever run on a plain thread inside the repository.
- Our own driver still keeps something that is bound to one loop: its `watched_socket` waits for the socket on the event loop of the session
  (`libs/postgres/src/socket.hpp`). It is right for as long as the pool uses one loop, and it is the first thing to read again before that changes.
- The second measurement has not run. If it disagrees with a part of this record, that part comes back to the owner.

## 5. The rest

- **The cost if we are wrong.** For row 12: a failure that depends on the connection, for a program that prepares by hand. For row 27 with
  option C: nothing at run time, because the pool does not change. A driver from outside that was written to the old words would have to be
  read again, and there is none.
- **What would reopen it.** A measurement of both together. A measurement of option D that costs more than it saves. A database whose client
  library is bound to one thread. A complete form of
  experiment A that saves too little to be worth point 2.
- **D-72.** Its line "one session, one event loop" becomes what row 1 says. Nothing else of D-72 changes.
- **Rows for the map.** Section 7 of `01-spring-map.md`: what the pool does when a connection goes back.
- **Where it shows.** `libs/sql/include/jumper/sql/driver.hpp`, `libs/postgres/include/jumper/postgres/postgres.hpp`,
  `libs/sql/include/jumper/sql/sql.hpp`.
