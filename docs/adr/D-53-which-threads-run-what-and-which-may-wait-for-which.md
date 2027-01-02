# D-53. Which threads run what, and which may wait for which?

Proposed 2026-12-28 by the designer of issue #14, stage 1. Changed in round 2 the same day. Not closed: only the owner closes a decision.

- **The proposal: three kinds of threads, and waits that go one way.** This is TL-13 and section 6 of the architecture, with names.
  1. **Event loops** run awaiting functions. A task runs every step on one loop, its home, and is woken there (trial 4).
  2. **The blocking pool** runs calls that block a thread, for an awaiting function: `co_await jumper::blocking([&] { return store.find(id); })`.
  3. **The plain pool** gives a plain request a thread of its own (D-30). A server starter uses it through `jumper::plain_handler(handler)`.
- **The rule.** Plain code waits for an event loop, with `EventLoops::wait`. An event loop waits for a pool, with `jumper::blocking` and
  `jumper::plain_handler`. Code inside `jumper::blocking` waits for nothing of jumper. Trial 4 found the reason: with waits in both directions, a full
  pool waits for itself, and the program stops without an error.
- **The other direction is refused with a code,** in the line that tries it:
  - `EventLoops::wait`, `TaskScope::stop` or a new `jumper::TaskScope` on an event loop: `JUMPER-ASYNC-0001`. It would hold up every task of that loop.
  - `EventLoops::wait`, `TaskScope::stop` or a new `jumper::TaskScope` inside `jumper::blocking`: `JUMPER-ASYNC-0002`.
  - `TaskScope::stop` in a plain handler that a task of that scope awaits: `JUMPER-ASYNC-0002` (D-50).
  - `jumper::plain_handler` in work that a thread of the plain pool already waits for: `JUMPER-ASYNC-0002`. A plain handler may call `EventLoops::wait`. The
    awaiting function behind it may use `jumper::blocking`, and not `jumper::plain_handler`.
- **A call on a pool cannot be interrupted.** Once it runs, it runs to its end, and its task waits for it, also after a stop or a time limit. Its
  result arrives. A call that still waits in the queue when its work is cancelled never starts, and leaves the queue at once.
- **A full pool is an error, not a wait.** When no thread and no place in the queue is left, the wait throws `JUMPER-ASYNC-0006` with the pool,
  its size and the name of the work. A server answers that with 503 (architecture, section 6).
- **A lambda for `jumper::blocking` may capture.** The awaiting function waits until the call has returned, so what the lambda refers to is alive.
  That is the difference to an awaiting lambda (D-48), and the header says it.
- **`jumper::plain_handler` is a public name for the author of a server.** AG-08 asks that a starter is written with public names only. The pretend
  server of sketch 18 and of the trial uses it. An application does not need it.
- **A blocked event loop is logged with the name of the work (CTX-06).** A watch of the library looks at each loop. When one step of a task holds
  its loop for longer than `jumper.async.blocked-after`, the watch logs a warning with `JUMPER-ASYNC-0003`, the name of the work
  (`Context::name()`, the route of a request) and the time so far, once for each step.
  - *No event any more.* Round 1 also published `jumper::LoopBlocked`. Nothing in the examples, the sketches or the web sketch needed it, and a
    listener of it would run while a loop is stuck. It is out of the header. jumper-actuator can count the log line, or ask for the event back:
    one struct and one line in the library.
- **Awaiting a task is a wait, and the loop is fair (round 2).** A task that only awaits tasks that never wait, such as a cache that always
  hits, never reached a real wait in round 1. It could not be cancelled, the other tasks of its loop starved, and the watch stayed quiet,
  because each step was short. Now every `co_await` of a task first asks whether the work was asked to end, and throws `jumper::Cancelled`
  then. And after 64 steps that follow each other without a real wait, the loop puts the task at the end of its queue. The trial's test
  `starve` runs such a task beside a ticking one, on one loop, and stops both.
- **A lock held over `co_await` is not caught by the compiler.** The task goes on later, and the next task of the same loop that wants the lock
  holds up the loop for good. What covers it:
  - The header names the trap in its rules.
  - The blocked-loop report shows it when it happens, with the name of the work.
  - TL-12 puts clang-tidy's coroutine checks in the build. **Measured on 2026-12-28 with clang-tidy 21.1.8,** against this header:
    `cppcoreguidelines-no-suspend-with-lock` reports `std::lock_guard<std::mutex> lock(mutex_);` and `std::unique_lock<std::mutex>
    lock(mutex_);` held over a `co_await`, in the line of the `co_await`. It reports **nothing** for the same two locks written without
    the brackets, as `std::lock_guard lock(mutex_);`, which is how most new code writes them. A lock that is released before the `co_await`
    is not reported. So the check is a partial cover, and the blocked-loop report is the one that always fires.

**The settings, each a proposal until the first measurements of step 5:**

| Key | Default | What it sets |
|---|---|---|
| `jumper.async.loops` | 0 | The event loops. 0: one for each processor that the program may use (CN-08) |
| `jumper.async.blocking.threads` | 16 | Threads of the blocking pool |
| `jumper.async.blocking.queue` | 1000 | Calls that may wait for a thread |
| `jumper.async.plain.threads` | 0, which D-85 decided: 20 for each processor, 200 at most. It was 200 | Threads of the plain pool: the plain requests that run at the same time |
| `jumper.async.plain.queue` | 1000, which D-85 decided. It was 100 | Plain requests that may wait for a thread |
| `jumper.async.blocked-after` | 100ms | How long one step may hold its loop before the report |

Spring names its keys `spring.task.execution.*`. D-39 keeps a Spring key with `jumper.` as its first word. These keys differ, because the pools
differ: Spring has one executor for `@Async` work, and here are two pools with two jobs. A row in the map says so.

**Codes:** `JUMPER-ASYNC-0001 blocks_a_loop`, `-0002 pool_waits_for_itself`, `-0003 loop_blocked`, `-0004 task_failed`,
`-0005 scope_not_stopped`, `-0006 pool_full`, `-0007 task_used_up`. Each constant in the header lists its details.

**What the trial shows** (`trials/async-stop/`, 2026-12-28): the test `blocking`. A call runs on another thread, for the same request, and the
task goes on where it was. One loop stays free while a call blocks. Both wrong waits are refused with their code. With one thread and one place,
the third call is refused. A stop removes the call that waits and waits for the call that runs. A loop that sleeps for 300 ms is reported with
its name. The test `server` shows the refused `jumper::plain_handler`. `tests/faults.sh` plants a call that runs on the loop, a pool without a limit,
a queued call that starts after its cancellation, both wrong waits allowed, a silent watch and a watch without its lock.

- **The cost if we are wrong.**
  - Two pools are two sizes to set. A service with only plain handlers and a service with only awaiting handlers each have one pool that idles.
    Idle threads cost stack address space and no CPU.
  - The plain pool's 200 threads are Tomcat's number, taken as a start. The memory target of CN-08 may ask for fewer.
  - A blocking call that never returns holds its thread for good, and the stop keeps its component (D-50). Nothing shorter is honest: C++ cannot
    interrupt a thread.
- **What would reopen it.** The measurements of step 5: the cost of the hop to a pool and back, and the memory of the idle threads. A driver that
  needs to wait for an event loop from inside a blocking call.
- **Rows for the map:** the keys `spring.task.execution.*`. They are in section 7 of `01-spring-map.md`.
- **Where it shows:** `libs/async/include/jumper/async/async.hpp`, sketches 6, 7 and 18 in `examples/sketches/async.cpp`,
  `examples/wrong/blocking_with_an_awaiting_function.cpp`.
