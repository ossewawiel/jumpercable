# Trial 6: awaiting work stops before its component is destroyed

Issue #14, stage 1. D-47 asked for it: "a test that runs" for the stop of awaiting work. The trial also tries the rest of the headers of that
stage. Round 2 added eight tests, for what a critic and a newcomer found in round 1. Round 3 took the group and its test out, and added
checks for what the two found in round 2. This is throwaway code. Nothing may build on it.

## What it is

The public headers are the real ones: `libs/async/include/jumper/async/async.hpp`, `libs/base/include/jumper/base/context.hpp`,
`libs/base/include/jumper/base/clock.hpp` and `libs/container/include/jumper/container/container.hpp`. What stands behind them is the trial's:

- `src/engine.cpp`: event loops, one timer queue for each clock, the two pools, the watch for blocked loops, the scope, `all`, `first`, the
  completion, the time limit, the context and the test clock. About 990 lines of C++23.
- `src/app.cpp`: the smallest application. It reads the rows that the real `container.hpp` writes, builds the components in the order of their
  needs, and stops them as D-43 says: stop functions in reverse order, each on a thread of its own with its limit, a stuck one left behind, its
  component and what that needs kept alive and named, everything else destroyed.
- `tests/works.cpp`: sixteen tests, written as a user writes: C++20, public names only, components registered with `app.add<T>(jumper::deps<...>{})`.

## Result

**All sixteen tests pass on GCC 14, GCC 15, Clang 21.1.8 and Visual Studio 2026 (MSVC 14.52), on 2026-12-28.**

| Compiler | Debug | Optimised | Thread sanitizer | Address sanitizer |
|---|---|---|---|---|
| GCC 14, Linux container | 16 of 16 | 16 of 16 | 16 of 16, no report | 16 of 16, with the undefined-behaviour sanitizer, no report |
| GCC 15, Linux container | 16 of 16 | 16 of 16 | 16 of 16, no report | 16 of 16, with the undefined-behaviour sanitizer, no report |
| Clang 21, Linux container | 16 of 16 | 16 of 16 | 16 of 16, no report | 16 of 16, with the undefined-behaviour sanitizer, no report |
| Visual Studio 2026, Windows 11 | 16 of 16 | 16 of 16 | Visual Studio has none | 16 of 16, no report |

The header has no compiler-specific mark any more (D-48), so all four compilers build the same code.

## What each test shows

| Test | Contract | What it shows |
|---|---|---|
| `stop_while_awaiting` | D-47, CTX-04, APP-03 | A task waits five minutes. The stop ends the wait at once. The order is: task ended, stop function returned, component destroyed, the store that the task used destroyed. A loop that catches `std::exception` does not swallow the stop |
| `ignores_cancellation` | APP-03 | A task swallows its cancellation with `catch (...)`. The stop gives up after its 300 ms, names the component as stuck, and keeps it, its store, `jumper::EventLoops` and the event loops. The task goes on and still uses the store. Nothing is destroyed under it |
| `deadline` | CTX-05 | On a test clock: two calls together under a limit of two seconds, one needs one second and one needs five. At two seconds the caller gets `jumper::DeadlineExceeded` with `JUMPER-BASE-0004` and `limit=2s`, after the second call has ended. `time_left()` gives 1500 after 500 ms, the nearer of two limits, 2 for 1.5 ms and 1 for 100 ns. A stop inside a limit is a `Cancelled` and no `DeadlineExceeded`. Under a limit beyond the end of the clock the work reads no limit |
| `children` | CTX-04 | `all` throws the first failure after the other task has ended. `first` gives the first result after the loser has ended, and the loser wrote into a local of the caller. Fifty results come in the order of their tasks. A component without a stop function: the destructor of its scope ends the task before the members go, and warns. In `first`, of two tasks that do not wait the first listed wins and the second never starts. A loser that ends with a value after the winner changes nothing, and nothing is logged. A signal that is complete wins its tie, also under a time limit |
| `blocking` | CTX-06 | A call runs on another thread, for the same request, and the task goes on where it was. One loop stays free while a call blocks. `EventLoops::wait` is refused on a loop and inside a call. The third call on a pool of one thread and one place is refused with the pool's size. A stop removes the call that waits, and waits for the call that runs. A loop that is held for 300 ms is reported with the name of its work |
| `test_clock` | TST-04 | The example `test-with-a-moved-clock.cpp`, running: nothing after four minutes, one order after five, three after fifteen, each at its own time, although the save runs on the blocking pool. A hundred waits of one hour in under a second. `advance` is refused from inside the work, and with a negative time |
| `context` | CTX-01, CTX-02 | The answer is "none", and nothing throws: before any application, in a constructor, in a start and a stop function, and on a thread of the test. A thousand tasks at the same time on four loops each see their own identity after every wait and inside every blocking call. `EventLoops::wait` passes the caller's request on. A task of a scope starts with none. `with` keeps the time limit |
| `stop_with_limit` | APP-02, APP-03 | A stop function that takes its time receives 600 ms, its own limit, and less when the whole stop has less. A letter that needs 100 ms is sent, one that needs an hour is cut off, and the stop function returns after both |
| `server` | CTX-03, APP-02 | The sketch of a web server, with a pretend wire: one task for each request, a plain handler on the plain pool that sees the name of its request, a time limit that answers 503, a client that goes away and cancels its request, and a stop that lets one request finish and cuts off another. No request outlives the server |
| `refusals` | D-49, D-50, D-53 | A scope as a local of an awaiting function is refused with `JUMPER-ASYNC-0001`, and inside a blocking call with `0002`, on an application with one loop. `TaskScope::stop` is refused on a loop, inside a blocking call, and in a plain handler that a task of that scope awaits. A task that is awaited twice, or waited for twice, throws `0007` |
| `scope_rules` | CTX-04, APP-03 | Two threads call `stop`, the first with a grace below zero. The endless task ends at once, and neither call returns while a blocking call still runs. After the stop, `start` returns false and the task runs no step. A scope that nobody stopped names its task. Under a test clock that stands still, a grace of 200 ms takes 200 ms of real time. A hundred tasks that hold one shared value: the value is free again while the scope lives. In the grace step `start` returns true, and a task of 300 ms that starts there finishes its wait although the first task has ended. After the grace step `start` returns false |
| `failures` | CTX-04 | The loser of `first` fails while it is cancelled: logged with `JUMPER-ASYNC-0004`. A second failure in `all`: logged. A call that fails after the time limit around it: its own failure arrives, not the limit. Two calls that end after the limit: both results arrive. `all` over a value and nothing |
| `completion` | D-55, CTX-01 | A value before the wait, and twice. A signal from a thread of the test, under another identity: the task goes on on its own loop, as who it was. One signal for five tasks. A handle that was moved from still works. A value whose move throws: nothing is completed, and the next call counts. A value that comes in the same moment as a cancellation is given. A hundred waits that lose against one signal leave no wait behind. A wait that only a time limit ends. A wait that a stop ends, a `complete` after the application is gone, and a later wait that gets that value |
| `drain` | D-56, APP-02 | Three connections that wait for their next request and one with a request of 150 ms, under a stop function with two seconds. Each connection races the signal of the stop against a wait that takes nothing, and reads after the race. The stop returns in under a second: the request is answered first, and nobody waits for the idle ones |
| `starve` | CTX-06 | On one loop: a task that only awaits tasks that never wait, beside one that ticks. The ticking one runs, and a stop ends both |
| `context_rules` | CTX-02 | A `std::stop_callback` of ann's work, run by bob's stop, sees nobody. A context that somebody kept is over when its work has ended: after a scope task, `all` and `with_timeout`. An empty subject is nobody. A sleep and a limit beyond the end of the clock. A plain handler that waits for a sleeping task, under a test clock: `advance` returns |

## The tests can fail

`tests/faults.sh` plants one fault at a time in a copy of the trial and of the headers, builds it with a sanitizer, and runs **the one test
that the script names for that fault**. A fault counts as caught only when that test goes red, hangs, or ends in a report of a sanitizer.
In round 1 any red test counted, and five claims had a fault that no test saw.
On GCC 14: **79 faults, 79 caught. The two controls without a fault stayed green** on all sixteen tests, one under each sanitizer.
All 77 of round 3 ran in one go. Parts 2 and 7 ran again with the two faults that the last review added.
`DRY=1 bash tests/faults.sh all` only checks that every fault still finds its line. It needs no compiler.

| Part | Faults | Caught by |
|---|---|---|
| 1. The stop | `TaskScope::stop` returns before the last task. The destructor of a scope does not wait. A scope never cancels. A sleep ignores its cancellation. A kept component is destroyed. The engine ends its loops in a stop function. `Cancelled` is a `std::exception` | A red check on the order of the story, a use after free under the address sanitizer, or a hang |
| 2. Children | `all` does not wait for the others. `first` does not cancel the loser. A failure spares the others. `all` ignores the cancellation above it. A scope does not count its task. A failed task is silent. `first` starts its tasks from the end of the list. A loser starts after the winner has ended. A late value replaces the winner's. A chain loses its turn after four steps, so a complete signal loses its tie | `children` with a use after free, a hang or a red check, `deadline`, `stop_while_awaiting` |
| 3. Time limits | A limit shows as a cancellation. A stop shows as a limit. A limit grows inside a nearer one. `time_left` rounds down. A limit never ends. A limit does not reach the work. A limit beyond the end of the clock sets a deadline | `deadline`, `server` |
| 4. Pools | A blocking call runs on the loop. A pool has no limit. A queued call starts after its cancellation. A wait on a loop is allowed. A wait inside a blocking call is allowed. The plain pool may wait for itself. The watch is silent. The watch reads without its lock. A result is lost | `blocking`, `server`. The thread sanitizer reports the missing lock |
| 5. The context | No context is put in use. A blocking call has none. `EventLoops::wait` loses the caller. A scope task keeps the caller. `with` escapes its limit. A child has no context. One context for all threads. `with` does not put the old context back | `context`, `blocking`, `server`, `deadline`. The thread sanitizer reports the shared context, the address sanitizer the context that was not put back |
| 6. The clock and the stop's time | `advance` fires nothing. `advance` does not wait. Every timer sees the end time. `advance` is allowed inside the work. A sleep runs on the real clock. A stop function gets its own limit although the stop has less. `grace` is ignored. A stuck stop function is waited for | `test_clock`, `deadline`, `stop_with_limit`, `server`, `ignores_cancellation` |
| 7. Refusals and the scope | A scope is allowed on a loop. `TaskScope::stop` is allowed anywhere. A stop from its own work is allowed. A task may be used twice. A task starts after the stop. A second `stop` returns at once. The grace runs on the test clock. An unstopped scope names nothing. A chain of ready tasks never yields. Awaiting a task is no wait. A scope keeps a task that has ended. A scope starts nothing in its grace step. The grace step waits only for the tasks that were there when it began | `refusals`, `scope_rules`, `starve` |
| 8. Failures and completions | Another failure is silent. A cancellation hides a failure. A completion before the wait is forgotten. A second `complete` counts. A cancellation does not end the wait. `complete` wakes one task. `complete` runs the waiting task itself. An ended wait is kept. A value is lost to a cancellation. A completion counts before its value is stored. A handle is empty after a move | `failures`, `completion`, `drain` |
| 9. The context and time | A stop callback sees who stopped. A kept context lives on. An empty subject is somebody. A sleep without end overflows. A handler that waits counts as busy | `context_rules` |

One more fault is new in part 4: a blocked loop is reported again and again, for the claim "once for each step".

## What the design took from the trial

- **The event loops end when `jumper::EventLoops` is destroyed, and not in a stop function.** The first engine ended them in a stop function. Every
  stop function runs before any component is destroyed (D-43). So a component without a stop function was destroyed after the loops had gone,
  and the destructor of its scope waited for a task that no loop could run. The test `children` hung. The header now says where the loops end,
  and D-49 records it.
- **`TaskScope::stop` is also refused inside `jumper::blocking`,** with `JUMPER-ASYNC-0002`. There the blocking pool would wait for an event loop.
- **The library needs the inside of a clock.** `jumper::Clock` got one accessor "for the library", as `jumper::EventLoops` has.
- **Round 2 took its changes from the critic and the newcomer, and not from the trial.** The trial's part was to make each of their findings
  fail first. Each of the seven new tests that remain has at least one fault in `tests/faults.sh` that puts the old behaviour back.
- **Round 3 found that the engine already kept two promises that the header did not make.** A scope destroyed a task at its end, and a
  completion erased a wait that ended. The header promises both now, and each has a test and a fault. The rule for a tie in `first` is
  also what the engine did: it starts the tasks in the order of the list.

## What it does not show

- **No real input or output.** The wire of the `server` and `drain` tests is a flag that a task polls every millisecond. Sockets, back-pressure and a
  connection limit are stage 2.
- **No cost.** Nothing here is measured: not the hop to a pool, not a task, not a context for each request, not the watch. The engine takes a
  lock and copies a name for each step of a task. The real one must not. Trial 4 holds the only numbers so far, for its own engine.
- **Not the real application.** `src/app.cpp` follows D-43 for stop functions and for what is kept. It has no phases, no conditions, no events
  during the stop, no failed start, no settings and no logger. Its "log" is a list of lines.
- **A stuck blocking call.** The tests release every call that they hold. A call that never returns keeps its thread and its component, as the
  rules say, and no test ends a process in that state.
- **The frame of a task.** A scope counts a task as ended after its frame is destroyed. The code does that in this order, and no test would see
  the other order.
- **Short waits on Windows.** A wait of one millisecond takes about fifteen there (trial 4). The tests allow for it, and none measures it.
- **One loop for each task.** A task never moves to another loop here, so CTX-01's "goes on with another thread" is tried only through the
  pools: a call runs on a pool thread, and the task goes on at home.
- **libc++.** The Clang lane uses libstdc++, the standard library of its image. Nothing was tried with libc++.
- **The faults ran on GCC 14 only.**
- **No real `Application`.** `app.replace<jumper::Clock>(clock)` works in the trial's application. The sentence in the signed `app.hpp` that
  allows it (M7) has no test until jumper-app is built.
- **HTTP/2.** The group for many requests on one connection is not in 0.1 (D-56). Its engine, its test and its three faults are in
  commit `f585b70`.
- **A wrong use that the compiler stops.** Those are the files in `examples/wrong/`, which `scripts/check.sh fast` compiles.

## For the job that builds the library

The engine here is thrown away. The job that builds jumper-async starts from the headers, and from this list.

**The 79 faults are its first acceptance list.** Each one is a rule of the header that a real test must be able to see fail.

**Claims of the headers that no test of the trial checks:**

- `context.hpp`: a `std::stop_callback` that is made after the work was asked to end runs at once, under the context of the code that
  makes it. The critic ran it once. No test holds it.
- `async.hpp`: `sleep_for` with zero or less lets the other tasks of the loop run. `starve` covers a chain of tasks, and not this call.
- `async.hpp`: the order "a scope counts a task as ended after the task is destroyed". The engine does it so. No test would see the other
  order.
- `log.hpp`: a line carries the trace of the work that writes it. The trial has no logger.

**Faults of this engine that the library must not copy:**

- **A clock that starts before 1970.** A `jumper::TestClock` with a start before the epoch never wakes a sleep here. `later`, near the
  top of `src/engine.cpp`, computes `no_end - from`. With a `from` below zero that overflows, and the sleep falls due at the end of the
  clock. The critic ran it.
- **`loop::post` notifies after it unlocks.** A `complete` from a foreign thread that comes while the loops end could touch the condition
  variable of a loop that is already destroyed. The critic tried to force it and got no report, but the window is there by reading. Notify
  under the lock, or keep the loop alive for whoever may still post.
- **Two allocations for each completion.** The public lines allow one.
- **A lock and a copy of the work's name for each step of a task.** The watch for blocked loops needs neither.

**Behaviour that the headers leave to the library:**

- **A log line for work that a scope refused.** `TaskScope::start` returns false after the stop. A caller that ignores the `bool` loses the
  work without a word. A line at debug level costs nothing in the header.
- **`sleep_for` with a time that overflows before the call.** `jumper::sleep_for(std::chrono::hours{24 * 365 * 1000})` returns at once: the
  conversion to nanoseconds overflows in the user's expression. A template over the type of the duration repairs it, and breaks no caller.
- **A stop callback on a token that is already stopped.** It runs at once and sees the context of its own work. `context.hpp` says so now.
  A test must hold it.
- **A task that swallows its cancellation in a loop.** After a stop every wait throws at once, so the task spins, holds its loop, and may
  fill the log. The stop gives up on it and names the component. The library should say once, in the log, which work does this.
- **A task that throws `jumper::Cancelled` itself** ends as if it had been cancelled: `all` and `first` see no failure. Nobody should
  write that. The library decides whether to tell the two apart.
- **`JUMPER-ASYNC-0007` is a `std::exception`.** A retry loop that awaits the same moved task again catches it and spins. A debug build
  could end the program there instead.
- **The number of chained steps before a task takes its turn in the queue** is 64 here. The header does not name it.

## Run it

```
bash scripts/lane.sh gcc-14 bash trials/async-stop/run.sh            # debug, release, tsan, asan. Also gcc-15 and clang-21
bash trials/async-stop/run.sh                                         # Git Bash on Windows: debug, release, and the address sanitizer
bash scripts/lane.sh gcc-14 bash trials/async-stop/tests/faults.sh 1  # parts 1 to 9, a few minutes each, or `all`
```
