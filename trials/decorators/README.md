# Trial 5: decorators

Issue #12. It tests section 2.5 of `docs/spec/02-architecture.md`: retry, transaction and cache as visible wrappers, and a wrong nesting that does
not compile. This is throwaway code. Nothing may build on it.

## Result

**It works on GCC 14, GCC 15, Clang 21 and Visual Studio 2026, in plain and in awaiting code.** The compiler refuses a wrong nesting when the types show
it. When they do not, the call is refused when it runs, also when nothing has failed yet. "What it cannot do" below lists the cases that slip through.

```cpp
auto const place = jumper::retry(
    {.attempts = 3, .delay = 50ms, .jitter = 10ms, .on = {Kind::serialization, Kind::deadlock}},
    jumper::transaction(db, [](jumper::Transaction& tx, NewOrder const& order) { return save(tx, order); }));
place(order);                                              // the handle is gone from the signature

jumper::transaction(db, jumper::retry(policy, save));
// error: jumper: a retry inside a transaction repeats work that can only be undone.
//        Put the retry outside: retry(policy, transaction(db, function))
```

The transaction is a parameter (D-22). So a function that works inside a transaction shows it in its type, and `retry` and `cached` can refuse it.

| Wrong nesting | Who refuses it |
|---|---|
| A retry or a cache around a function that takes the handle | The compiler, and its error gives the right order |
| A transaction around a retry, also with a cache between them | The compiler |
| A retry that is called with the handle | The compiler |
| A retry inside a transaction, around a lambda that captured the handle | The first call: `JUMPER-RES-0004` |
| A second transaction, because somebody forgot to pass the handle | The first call: `JUMPER-TX-0001` |
| A function of one database that gets the handle of another | The first call: `JUMPER-TX-0004` |

RES-04 holds in both ways. The trial also touches RES-01, RES-02, TX-02, TX-03 and TL-14, and `tests/works.cpp` covers them for this code.

## How it works

- **Each word takes a callable and gives a callable.** The result has one plain signature, so it fits in a `std::function`, a route or a class member.
- **`transaction(db, f)` can be called in two ways.** `place(order)` starts a transaction and ends it. `place(tx, order)` takes part in the caller's.
  That is Spring's `required`. A failure in the second form makes the outer commit fail (TX-03).
- **The request remembers its open transaction.** It is one pointer in the context, and it moves with an awaiting request from pause to pause. `retry` and
  `transaction` look at it before they do anything.
- **`layers()` lists the wrappers from the outside in,** so the wiring graph can show them (P-03).

## Cost

Visual Studio 2026, optimised, best of seven rounds, on a PC with other work on it. The database does nothing. Read the figures
as sizes: another run gave the wrapper less than the code by hand.

| One call | Plain | Awaiting |
|---|---|---|
| The function alone | 1 ns | 110 ns |
| With retry | 9 ns | 340 ns |
| With a cache that has the value | 24 ns | not measured |
| With a transaction | 130 ns, and 110 ns by hand | 1.5 µs |
| With retry and transaction | 140 ns | 1.7 µs |

A plain wrapper allocates nothing. An awaiting retry costs one allocation of about 300 bytes, and a transaction eleven, for its BEGIN and COMMIT too.
Beside one trip to a database, both are small.

## What the design must take from this

1. **"The same signature" is not true for a transaction.** It takes the handle off, and the rest stays. Section 2.5 must say that. Exactly this difference makes the
   check possible.
2. **Startup cannot report a hidden nesting.** Section 2.5 promises it for what the types do not show. A captured handle exists only during a call, so nothing can be
   seen at startup. The call is the earliest moment. It is refused each time that it gets there, and not only on the day that the database fails. So a
   test finds it, unless a cache answers first (point 4).
3. **A cache belongs outside the transaction too.** Inside, it can keep a value that the rollback takes back. The same type check refuses it. A miss inside
   an open transaction, through a captured handle, gives the value and does not keep it.
4. **A cache must not hide a refusal.** `cached(transaction(read))` inside a transaction would work while the value is in the cache, and fail when it is not. So the
   cache asks what it wraps, and refuses a hit as well. It can only ask one of our wrappers. A lambda or a `std::function` between them hides the
   transaction, and then the call works on a warm cache and is refused on a cold one.
5. **A commit is unknown unless the database itself answered that it refused.** Everything else can hide a commit that happened: a lost connection, a timeout, a
   cancel, an exception of the driver. A retry would place the order twice. So the driver marks each failure that is a refusal by the database, and the
   kind of the failure does not decide it. The trial reports `outcome_unknown`, which a policy covers only when its author writes it there.
6. **A swallowed failure must still stop the commit.** PostgreSQL answers the COMMIT of a failed transaction with a rollback, and without an error. So the handle
   remembers each failed statement, and the commit throws. The caller would otherwise report an order that does not exist.
7. **A retry must never cover everything.** `on` has no default, and leaving it out does not compile. A policy that covers `std::exception` still does not repeat
   our own failures. Otherwise a cancelled request would try again.
8. **`attempts` counts all of them.** Spring's `maxRetries` does not count the first call, so we cannot use that name (D-28). Our `attempts = 3` is Spring's
   `maxRetries = 2`.
9. **`mandatory` needs no word of its own.** A function with `Transaction&` in its signature cannot be called without one.
10. **The parameters need written types.** A lambda with `auto` parameters has no single signature. The check could then only work at the call, and a route could
    not read the types either. It is refused, with the reason.
11. **An awaiting wrapper is often a temporary.** `return retry(policy, f)(order);` destroys the wrapper before its work starts. A call on a temporary therefore moves the
    wrapper into the task. Clang cannot see that and warns, unless the overload carries `coro_disable_lifetimebound`. The arguments then need
    `lifetimebound` one by one, or a dead argument goes unseen. Both are in the trial. Clang only warns about a dead argument or a dead wrapper, so our CMake
    target must pass `-Werror=return-stack-address` to its users. GCC and Visual Studio say nothing.
12. **The transaction counts what is unfinished.** A task that somebody gave up on runs no `catch`, and it can live longer than the transaction, so a destructor
    comes too late as well. A timeout does exactly that. An earlier version of this trial then saved half of an inner function and reported success. Now a
    function that is wrapped in `transaction` and takes part is counted at its start, and the commit is refused until it has ended. **Only a wrapped function is
    counted.** An ordinary function that takes the handle is not. If it is given up between two statements, its first half is committed.
13. **A connection is busy until its answer is there.** That holds for BEGIN, a statement, COMMIT and ROLLBACK, after a cut-off, a timeout or a lost connection. No
    other statement goes out on it, not even a ROLLBACK, and it is dropped at the end.
14. **Nothing may throw after the commit.** The caller would see a failure, and a retry would do the work again. So the result of a transaction must move without a
    throw, and a cache that cannot keep a value stays silent.
15. **A handle knows its database.** Without that check, a function of database B silently runs on A. Two databases never share a transaction.
16. **A decorated function must be const, and its arguments must survive a second call.** Many threads share it, and a retry copies each value. A
    `mutable` lambda and a move-only parameter are refused.

The decisions that need a row in `01-spring-map.md`: Spring's pages do not mention a retry inside an open transaction, and we refuse it. Spring retries on every
exception, and we ask for a list. Spring's `required` joins the open transaction by itself. Here the caller passes the handle, and a forgotten one is refused.

## Questions for the owner, in step 4

- **Is every retry inside a transaction wrong?** Two are not: one around `requires_new`, and one around a savepoint. The contract refuses them all, and so does the
  trial. Both hold the outer transaction and its connection open during the pauses. Proposal: stay strict until somebody shows a real need.
- **May a cache be read inside a transaction?** The value can be older than what the transaction sees. Spring allows it. Proposal: allow it, as the trial does,
  and never keep a value that was read there. The strict answer, no cache inside a transaction, would also close the hole of point 4.
- **What may a transaction return?** Point 14 refuses `std::map`, `std::set`, `std::list`, `std::deque` and `std::unordered_map` in Visual Studio,
  because moving them can throw there, and `std::deque` with GCC. The same goes for a struct that holds one of them. The
  other way is a failure of its own, "saved, but the result is lost", that no retry covers. Proposal: that failure, if users meet the rule often.
- **Must every child task end before the commit?** CTX-04 asks that of a request. The same scope around a transaction would cover wrapped and ordinary
  functions, and no task could outlive the handle. Proposal: yes.
- **How do we write it?** The Spring map says `tx.execute(options, callable)`. Proposal: `transaction(db, function)`, because it nests like the others.

## What it cannot do

- **See a handle that is captured, or hidden in a struct, when it compiles.** Only the call finds it.
- **See a transaction or a retry behind a lambda inside a cache.** While the value is in the cache, the call works. It is refused only on a miss.
- **Follow the request from plain into awaiting code.** A task that a plain function starts on a loop gets a request of its own here, so a retry in it is not
  refused. The bridge between the two must pass the request on, as trial 4 does.
- **Follow a thread that the function starts itself.** The mark belongs to the request, and that thread has none.
- **Notice that an ordinary function was given up.** `helper(tx)` runs a debit, waits for something else, and is given up before the credit. The debit is then
  committed, and the caller hears that all is well. Only a function wrapped in `transaction` is counted.
- **Stop a task that outlives its transaction.** When somebody keeps a task that got the handle and lets it go on after the end, it uses a transaction that is
  gone. The commit was refused only if the function was a wrapped one.
- **Keep a connection apart when memory runs out just before COMMIT.** Nothing is sent then, but the connection goes back with its transaction open.
- **Undo what is not in the database.** A retry sends the mail again. It also keeps what a failed attempt did to an argument that it got by reference.
- **Check the key of a cache.** When the function reads something that the key leaves out, one caller gets the value of another. With the current user, that is a
  security hole, and nothing reports it. Step 4 needs a rule: the function of a cache may not read the identity.
- **Join two callers that miss at the same moment.** Both do the work. Spring's default does the same.

## How it was tested

- `tests/works.cpp` holds the behaviour, in plain and in awaiting code. It also cuts a task off in BEGIN, in a statement,
  between two statements, in COMMIT and in ROLLBACK.
- The compiler must refuse each file in `tests/wrong`, with the right words. The two in `tests/wrong/clang` are only for Clang.
- GCC 14, GCC 15 and Clang 21 pass in debug, optimised, and with the address, undefined behaviour and thread sanitizers. Visual Studio 2026 passes in debug
  and optimised.
- `tests/faults.sh` plants 65 faults on GCC 14 and 2 on Clang 21, one at a time. The tests catch each one, and a copy without a fault stays green.

## What it did not try

A real PostgreSQL, because the pretend one only copies the behaviour that matters here. Isolation levels, savepoints and read-only transactions, TX-04 to TX-08, taking
a value out of a cache after a commit, limits on a cache, a circuit breaker, and the context of trial 4, for which a small stand-in is used.

## Run it

```bash
bash trials/decorators/run.sh                                                   # Visual Studio 2026
bash scripts/lane.sh gcc-14 bash trials/decorators/run.sh                       # or gcc-15, clang-21
bash scripts/lane.sh gcc-14 bash trials/decorators/tests/faults.sh 1            # planted faults, parts 1 to 4
bash scripts/lane.sh clang-21 bash trials/decorators/tests/faults.sh clang
bash trials/decorators/run.sh measure
```
