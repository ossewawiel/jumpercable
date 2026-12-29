# D-71. What of a transaction is in jumper-sql now?

Proposed 2026-12-29 by the designer of issue #1, stage 1. Not closed: only the owner closes a decision.

jumper-tx ships in 0.3, and this record does not design it. But two things need a transaction in 0.1: the database probe, whose deadlock and
serialisation failure exist only inside one, and the thin slice, which will try one. And D-61 fixed the form that jumper-tx must offer:
`Transaction transaction = co_await database.begin();`, `co_await transaction.commit();`, and a destructor that rolls back and does not wait.

- **The proposal.** jumper-sql has one thing: `jumper::SqlConnection`, and its awaiting twin. It is one connection of the pool, kept for
  several statements. `db.connection()` takes it, and its destructor gives it back without a wait. The words `begin`, `commit` and
  `rollback` are statements like any other. The pool undoes a transaction that is still open when the connection comes back.
- **It is no transaction handle, and the header says so.** Nothing checks that `commit` was reached. A statement through the client
  meanwhile runs on another connection. TX-01 to TX-08 are promises of jumper-tx.
- **What is safe already.** A function that ends early commits nothing: with an exception, with a `return`, or as a task that was
  cancelled. That is the half of TX-02 that loses data when it is wrong.
- **What is not.** PostgreSQL answers the `commit` of a transaction that failed with a rollback, and with no error (trial 5, point 6). A
  caller that swallowed the failure of a statement and then sends `commit` hears nothing. The real handle remembers each failure and makes
  `commit` throw.

## The proof that the handle can be added

Sketch 11 of `examples/sketches/sql.cpp` type-checks on every compiler of the check. It has a `Transaction` and a `Database` that are written on
the public names of `<jumper/sql/sql.hpp>` alone, and under them the class `InTransaction` of `examples/run-code-around-every-request.cpp`, line for
line. So jumper-tx can be built on this header, and its arrival changes no line of a user:

| What jumper-tx needs | Where it is today |
|---|---|
| One connection for many statements, in both forms | `SqlConnection`, `AwaitingSqlConnection` |
| A destructor that rolls back and does not wait | The destructor gives the connection back, and the pool undoes the open transaction before anybody else gets the connection |
| A `commit` that is awaited | A statement |
| The same statements inside a transaction as outside | `sql(...)` on the connection gives the statement class of the client |
| Whether a transaction is open after a statement | `SqlAnswer::after` of the driver (D-72). The pool reads it, so the words can be sent as text and are still seen |
| Whether a failed statement was done or not (trial 5, point 5) | `SqlFailure::answered`, and the detail `answered` of the fault (D-70) |
| TX-04: two tasks cannot use one transaction | A second statement on a connection whose first has not ended throws `JUMPER-SQL-0004` |
| TX-05: `requires_new` on an exhausted pool fails at once | The pool knows its use. jumper-tx asks through the library, and no header changes |
| The isolation level | `begin isolation level serializable`, as text, in 0.1. jumper-tx gives it Spring's names |

Three things are not there, and each is an addition:

1. **TX-08: a statement through the client while the same request has a transaction open fails.** It needs a mark in the context of the
   request (`02-architecture.md`, section 2.4), which jumper-tx sets when its handle opens. The client reads the mark in the library. A
   program that never opens a handle never has the mark, so no statement of today starts to fail. The call that says "this one runs
   outside" is one new function on the two statement classes. *Not added now:* a function that does nothing in 0.1 would be a promise
   without a test.
2. **TX-07: actions after the commit.** They belong to the handle.
3. **`transaction(db, function)`, propagation and the refusal of a retry inside.** jumper-tx, as trial 5 showed them.

A connection that is kept with `begin` as text is not covered by TX-08 in 0.3 either. It stays what it is in 0.1.

## What a wrong guess says

`db.begin()` and `db.transaction(...)` do not compile. The sentence says that the handle comes with jumper-tx, and gives the three lines of
today (`examples/wrong/sql_transaction_on_the_client.cpp`).

- **The other way: the handle now.** `jumper::Transaction tx = db.begin({.isolation = serializable}); ... tx.commit();` in jumper-sql, in 0.1. It
  reads better, it has Spring's names for the isolation levels, and its `commit` can throw after a failure. *Why not proposed:* it is the
  centre of jumper-tx, and trial 5 left questions about it open for the owner: how it is written, and what counts as unfinished work.
  A handle that is signed now and changed in 0.3 costs more than three lines of text in a probe.
- **The cost if we are wrong.** Users of 0.1 write `begin` and `commit` by hand, and some forget the commit path of point "What is not".
  They move to the handle in 0.3 by choice, because the connection stays.
- **What would reopen it.** The owner's answer to the question below. A thin slice that needs more than one transaction in one place.
- **The question for the owner.** *Does 0.1 give a kept connection with `begin` and `commit` as text, or the transaction handle of 0.3 already?*
  *Recommended:* the kept connection. *The cost if wrong:* 0.1 looks poorer beside Spring, and the probe and the thin slice send two words
  by hand.
- **Rows for the map:** `TransactionTemplate` and `@Transactional` in 0.1.
- **Where it shows:** `jumper::SqlConnection` in `<jumper/sql/sql.hpp>`, sketches 6 and 11, `examples/query-a-database.cpp`.
