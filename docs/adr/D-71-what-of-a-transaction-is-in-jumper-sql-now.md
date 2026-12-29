# D-71. What of a transaction is in jumper-sql now?

Proposed 2026-12-29 by the designer of issue #1, stage 1.
Changed again the same day, after a critic, two newcomers and a fact checker tried the headers: the changes carry the word *Review*.
The facts behind them are in `docs/research/08-data-access-facts.md`, cited here as 08 with the number of a row.
Closed in part on 2026-12-29: only the points directly under the owner's answer. The rest is still a proposal, and only the owner closes it.

**The owner's answer, 2026-12-29:** "Yes to all the questions", to eight questions with a recommendation each, and to the signature of the headers of jumper-sql.

- 0.1 gives a kept connection, with `begin` and `commit` written as statements. The transaction handle waits for 0.3.
- After a transaction that failed, a kept connection takes only `rollback`.

The rest of this record is the proposal. Only the points above are decided.

jumper-tx ships in 0.3, and this record does not design it. But two things need a transaction in 0.1: the database probe, whose deadlock and
serialisation failure exist only inside one, and the thin slice, which will try one. And D-61 fixed the form that jumper-tx must offer:
`Transaction transaction = co_await database.begin();`, `co_await transaction.commit();`, and a destructor that rolls back and does not wait.

- **The proposal.** jumper-sql has one thing: `jumper::SqlConnection`, and its awaiting twin. It is one connection of the pool, kept for
  several statements. `db.connection()` takes it, and its destructor gives it back without a wait. The words `begin`, `commit` and
  `rollback` are statements like any other. The pool undoes a transaction that is still open when the connection comes back.
- **It is no transaction handle, and the header says so.** Nothing checks that `commit` was reached. A statement through the client
  meanwhile runs on another connection. TX-01 to TX-08 are promises of jumper-tx.
- **What is safe already.** A function that ends early commits nothing: with an exception, with a `return`, or as a task that was
  cancelled. That is the half of TX-02 that loses data when it is wrong. One exception is in the header: a `commit` that did not come
  to its end may have saved the work. A lost connection says so with `answered` as `no`, and `jumper::Cancelled` tells nothing (D-70).
- **Review: a transaction that failed takes only `rollback`.** PostgreSQL answers the `commit` of a transaction that failed with a rollback,
  and with no error (08, P-10, and section 5; trial 5, point 6). The first version left that to the handle of 0.3: a caller that swallowed
  the failure of a statement and then sent `commit` heard nothing, and had saved nothing. Now the driver reports a failed transaction as a
  state of its own, and the pool remembers it. On such a connection every statement throws `JUMPER-SQL-0004` with `why` as
  `failed_transaction`, and is not sent, unless it begins with the word `rollback`. So a `commit` that would save nothing throws.
  `rollback to savepoint` passes, and the database then says whether the transaction is whole again.
  - *What the pool reads.* The first word of the statement. White space, comments and capital letters before it do not count.
  - *What it refuses aloud.* `abort`, which PostgreSQL takes for `rollback`, and `end`, which it takes for `commit`. One word is the rule,
    and a caller that writes another gets a fault that names `rollback`.
  - *A `commit` that failed by itself,* as a rule that the database checks at the end can make it. The database has ended the transaction
    then. The connection still wants its `rollback` before the next `begin`: the pool keeps one rule for every failure in a transaction,
    and a `rollback` with no transaction open costs one round trip and does no harm.
  - *A kept connection that broke.* Every later statement on it throws `JUMPER-SQL-0004` with `why` as `lost`, and nothing is sent.
  *Why not send the `commit` and read its answer:* the answer names what was done in PostgreSQL alone, and a rule in the pool is the same
  for every driver. *The cost:* a database in which a failed statement leaves the transaction whole, as MariaDB does, reports
  `in_transaction`, and its `commit` saves the rest. That is what that database does.
- **Review: a statement through the client that leaves a transaction open throws.** `db.sql("begin").update()` compiled. The pool undid the
  transaction at once, every following statement committed alone, and the final `commit` was no error (08, section 5). Now that call
  throws `JUMPER-SQL-0004` with `why` as `transaction_left_open`, and the sentence gives the kept connection.
- **Review: a kept connection is put back before anybody else gets it.** An open transaction is undone, and then the session is put back
  as it was after its login, or closed: a `set`, a lock of the session and a temporary table of one caller do not reach the next (D-72).

## The proof that the handle can be added

Sketch 11 of `examples/sketches/sql.cpp` type-checks on every compiler of the check. It has a `Transaction` and a `Database` that are written on
the public names of `<jumper/sql/sql.hpp>` alone, and under them the class `InTransaction` of `examples/run-code-around-every-request.cpp`, line for
line. So jumper-tx can be built on this header.

*Review: what the sketch does not prove.* The first version of this record said that the arrival of jumper-tx changes no line of a user.
That holds for the middleware, and not for a handler. In the sketch the middleware holds the transaction, and a store of the handler
that takes `jumper::SqlClient&` sends its statements on another connection, outside the transaction. Under TX-08 those statements fail.
`02-architecture.md`, section 2.4, and D-22 say how a statement takes part: the caller passes the handle, and the statement goes through
it. So a store that must take part in a transaction changes its lines in 0.3: it takes the handle. The comment of the sketch says so
now. The headers of 0.1 stay as they are.

What jumper-tx needs is there:

| What jumper-tx needs | Where it is today |
|---|---|
| One connection for many statements, in both forms | `SqlConnection`, `AwaitingSqlConnection` |
| A destructor that rolls back and does not wait | The destructor gives the connection back, and the pool undoes the open transaction before anybody else gets the connection |
| A `commit` that is awaited | A statement |
| The same statements inside a transaction as outside | `sql(...)` on the connection gives the statement class of the client |
| Whether a transaction is open after a statement, and whether it has failed | `SqlAnswer::after` of the driver (D-72), with four states. The pool reads it, so the words can be sent as text and are still seen |
| Whether a failed statement was done or not (trial 5, point 5) | `SqlFailure::answered`, and the detail `answered` of the fault (D-70) |
| TX-04: two tasks cannot use one transaction | A second statement on a connection whose first has not ended throws `JUMPER-SQL-0004` |
| TX-05: `requires_new` on an exhausted pool fails at once | The pool knows its use. jumper-tx asks through the library, and no header changes |
| The isolation level | `begin isolation level serializable`, as text, in 0.1. jumper-tx gives it Spring's names |

Four things are not there, and each is an addition:

1. **TX-08: a statement through the client while the same request has a transaction open fails.** It needs a mark in the context of the
   request (`02-architecture.md`, section 2.4), which jumper-tx sets when its handle opens. The client reads the mark in the library. A
   program that never opens a handle never has the mark, so no statement of today starts to fail. The call that says "this one runs
   outside" is one new function on the two statement classes. *Not added now:* a function that does nothing in 0.1 would be a promise
   without a test.
2. **TX-07: actions after the commit.** They belong to the handle.
3. **`transaction(db, function)`, propagation and the refusal of a retry inside.** jumper-tx, as trial 5 showed them.
4. **Review: a second connection for work that holds one fails at once.** TX-05 asks it of `requires_new`. The same mark of the context
   serves it (D-70, D-74).

A connection that is kept with `begin` as text is not covered by TX-08 in 0.3 either. It stays what it is in 0.1.

## What a wrong guess says

`db.begin()` and `db.transaction(...)` do not compile. The sentence says that the handle comes with jumper-tx, and gives the three lines of
today (`examples/wrong/sql_transaction_on_the_client.cpp`).

- **The other way: the handle now.** `jumper::Transaction tx = db.begin({.isolation = serializable}); ... tx.commit();` in jumper-sql, in 0.1. It
  reads better, it has Spring's names for the isolation levels, and its `commit` can throw after a failure. *Why not proposed:* it is the
  centre of jumper-tx, and trial 5 left questions about it open for the owner: how it is written, and what counts as unfinished work.
  A handle that is signed now and changed in 0.3 costs more than three lines of text in a probe.
- **The cost if we are wrong.** Users of 0.1 write `begin` and `commit` by hand. A caller that swallows a failure must send `rollback`
  before it goes on, and the fault says so. They move to the handle in 0.3 by choice, because the connection stays.
- **What would reopen it.** The owner's answer to the question below. A thin slice that needs more than one transaction in one place.
- **The question for the owner.** *Does 0.1 give a kept connection with `begin` and `commit` as text, or the transaction handle of 0.3 already?*
  *Recommended:* the kept connection. *The cost if wrong:* 0.1 looks poorer beside Spring, and the probe and the thin slice send two words
  by hand.
- **Rows for the map:** `TransactionTemplate` and `@Transactional` in 0.1.
- **Where it shows:** `jumper::SqlConnection` in `<jumper/sql/sql.hpp>`, sketches 6 and 11, `examples/query-a-database.cpp`.
