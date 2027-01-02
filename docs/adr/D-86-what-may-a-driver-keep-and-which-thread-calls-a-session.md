# D-86. What may a driver keep, what is a session reset to, and which thread calls a session?

Proposed 2027-01-02 by the designer of issue #26. Nothing here is decided: only the owner closes it, and the two headers that it changes are signed (D-09).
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
| **B, recommended** | The nine without `deallocate all` and `discard plans`, as one text | A statement that a caller prepared by hand stays in the session. See below |
| C | B, and then `deallocate` for each prepared statement whose name does not begin with `jumper_` | One more round trip for each reset, to read the names. It gives back a part of the gain, and nobody measured how much |

**The recommendation is B.** It is also the smaller of the two changes of this record, and every service gains from it that keeps a
connection for a transaction (TS).

What stays clean with B, as before: every setting of the session, the role, every lock of the session, every temporary table, every open
cursor, every `listen`, and the numbers that a sequence handed out in advance.

What B costs:

- **A statement that a caller prepared by hand stays.** `prepare q as ...` in SQL of the caller's own now lives as long as the connection. The
  next caller of that connection who prepares a `q` gets a failure, on that connection only. So the failure comes and goes with the
  connection that the pool hands out. The header of the driver says so, and says what to write. Option C would remove the case.
- **A plan lives as long as its connection, and no longer only as long as one piece of work.** PostgreSQL plans a prepared statement again
  when a table that it uses changed, when the statistics changed, and when `search_path` changed
  (<https://www.postgresql.org/docs/17/sql-prepare.html>, Notes, read on 2027-01-02). One case stays: after `alter table`, a prepared
  `select *` can be refused because its columns changed †. Row 13 of the slice says what the driver does then: it prepares again and sends
  the statement once more, when no transaction is open. Row 13 is not in this record.
- **PostgreSQL holds the prepared statements of each connection in its own memory.** The slice keeps at most 256 texts for each connection.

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
   one place where a mistake is a data race, and no compiler sees it. A cancel request of PostgreSQL goes over a connection of its own, which
   is made for this.
3. **A wait must go through the library.** A driver that waits in a way of its own would block an event loop in one place and be right in
   the other. So the header says: `co_await`, and no other way.
4. **Every driver that exists was written under the stronger words.** That is the PostgreSQL driver, and each driver of a test. They stay
   right for as long as the pool uses one loop. Before the pool calls a session from a plain thread, each is read again for points 1 to 3.

What the pool must solve before it uses the thread of a caller, and what no header says: a time limit for such a statement, its end when the
request is cancelled, and a `give_up` from another thread. These decide how much of the 17 percent is left.

## 3. The exact words

Five places in two headers. Rows 6 and 7 of D-87 are in the same two headers.

| # | Header | The words now | The exact words | The reason | The price |
|---|---|---|---|---|---|
| 1 | `driver.hpp`, "Who calls a driver" | "It calls every function of one session on one event loop, the destructor too: two of them never run at the same moment, and they take turns only where one of them waits. Another session can have another loop." | "The functions of one session never run at the same moment, the destructor too, with the one exception of `give_up` below. A driver does not rely on which thread calls them: an event loop, or the thread of a plain caller, and another one for the next call. So a session keeps nothing that belongs to one thread. The pool of 0.1 uses one event loop for each session. A later pool may not, and this header then stays as it is." | Row 27, option C | Section 2, points 1 and 4 |
| 2 | The same part, the next line. Added after "the pool calls it while another call is in flight" | | ", and it may come from another thread, at the same moment. So a driver guards what `give_up` shares with the call in flight." | Without it, row 1 would say "never at the same moment" and the pool could break it with `give_up` | Section 2, point 2 |
| 3 | `driver.hpp`, "What every driver promises", a new line after the one about `jumper::Completion` | | "A driver waits with `co_await` and in no other way: for a `jumper::Completion`, for `jumper::blocking`, or for a task. Then the pool decides what a wait is. On an event loop the task gives way. On the thread of a plain caller, the thread itself may wait." | Row 27 asks for "a form of the wait that needs no loop". The form is the one that a driver has already. The sentence makes it the only one | Section 2, point 3. It also promises that these waits work on a plain thread, which is not built |
| 4 | `driver.hpp`, `SqlSession::reset` | "So a reset costs one round trip for each kept connection, and whatever the database must build again after it: PostgreSQL forgets the plans of the session." | "A driver may keep what it has prepared: a statement that it prepared for a text, and the plan that the database made for it. Where the database cannot tell those from a statement that a caller prepared by hand, that one stays too, and the header of the driver says so." And later: "So a reset costs one round trip for each kept connection." | Row 12, option B. The header of a driver could not keep a prepared statement and also put the session back "as it was after the login" | Section 1 |
| 5 | `postgres.hpp`, "What the driver does for the pool" | "A session is put back with `discard all`, and then set as "The session" says." | "A session is put back with the parts of `discard all` but two, sent as one text: `close all`, `set session authorization default`, `reset all`, `unlisten *`, `select pg_advisory_unlock_all()`, `discard temp` and `discard sequences`. Then it is set as "The session" says. The two parts that are left out are `deallocate all` and `discard plans`: the driver prepares a text on its first use, under a name that begins with `jumper_`, and keeps it and its plan for as long as the connection lives. So a statement that a caller prepared with `prepare` in SQL of his own stays too, for the next caller of that connection: write `deallocate` before the connection goes back, or prepare nothing by hand." | Row 12, option B | Section 1 |

**Row 13 of the slice**, which is not in this issue, asks who prepares, for how long, and what happens when the database has lost a plan.
Rows 4 and 5 answer the first two: the driver, for as long as the connection lives, also over a reset. They do not answer the third.

## 4. Not built yet

- The driver in the repository still sends `discard all`. Experiment B was a copy outside the repository.
- The pool calls each session on one event loop. No wait of `async.hpp` was ever run on a plain thread inside the repository.
- Nobody has read the `give_up` of the PostgreSQL driver for two threads.

## 5. The rest

- **The cost if we are wrong.** For row 12: a failure that depends on the connection, for a program that prepares by hand. For row 27 with
  option C: nothing at run time, because the pool does not change. A driver from outside that was written to the old words would have to be
  read again, and there is none.
- **What would reopen it.** A measurement of both together. A database whose client library is bound to one thread. A complete form of
  experiment A that saves too little to be worth point 2.
- **D-72.** Its line "one session, one event loop" becomes what row 1 says. Nothing else of D-72 changes.
- **Rows for the map.** Section 7 of `01-spring-map.md`: what the pool does when a connection goes back.
- **Where it shows.** `libs/sql/include/jumper/sql/driver.hpp`, `libs/postgres/include/jumper/postgres/postgres.hpp`.
