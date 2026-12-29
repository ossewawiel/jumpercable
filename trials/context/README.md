# Trial 4: request context

Issue #11. It tests P-06 and TL-10: identity, trace, deadline and cancellation stay with their request, in plain and in awaiting code. This is
throwaway code. Nothing may build on it.

## Result

**The mechanism works on GCC 14, GCC 15, Clang 21 and Visual Studio 2026, with four gaps, below.** The trial was written in a cloud session, and its
Windows run was done on a PC. 2,000 requests, of which 1,000 awaiting ones are in flight at the same moment, never see each other's identity. ThreadSanitizer
and AddressSanitizer report nothing on Linux. Neither sanitizer ran on Windows.

```cpp
jumper::Task<> handler() {                                 // awaiting
    auto me = jumper::current().identity();                // the same call in both styles
    auto [stock, price] = co_await jumper::all(find_stock(), find_price());
    auto file = co_await jumper::blocking([] { return read_file(); });
}
void handler() {                                           // plain: a pool thread per request
    auto me = jumper::current().identity();
    auto stock = jumper::wait(find_stock());               // the loop works, this thread waits
}
```

| Contract | In the trial |
|---|---|
| CTX-01 | Holds after a move to another loop, a blocking call, a child on another loop, and an awaitable that resumes on a stranger's thread |
| CTX-02 | Holds for our own tasks. The 1,000 awaiting requests wait for each other, so they really overlap. The 1,000 plain ones share 32 threads. It does not hold inside a foreign coroutine, below |
| CTX-03 | **Holds in part.** A disconnect ends each sleep, also in children and in plain code. A `blocking()` call that is queued or running holds the request up, and so does **an awaitable of somebody else**, which hears of neither the disconnect nor the deadline. The trial calls `disconnect()`. **Nothing here notices a closed socket** |
| CTX-04 | Children end before the state of the handler, also when the handler throws or a child fails. One trap stays, below |
| CTX-05 | `time_left()` gives the time at the moment of sending. The trial has two pretend clients, and no real HTTP or SQL |
| CTX-06 | `blocking()` keeps the loop free. A loop that is blocked is reported with its route, while it is still blocked |

## How it works

- **One immutable `Context`**, shared by pointer. `with_identity`, `with_trace` and `with_deadline` give a new one. A deadline can only come nearer.
- **A task holds a pointer to its context, and a child inherits it.** The loop installs that pointer for the thread before each resume and removes it
  after. There is one such place for awaiting code, and one guard for plain code. So `current()` is right in both.
- **A task always continues on its own loop.** When an awaitable of somebody else resumes on another thread, the task is posted home first.
- **Code that runs for no request has no context.** `current()` then throws. A silent "nobody" would hide a mistake. `jumper::carry(f)` takes the
  context along to a thread that we do not own.
- **Cancellation is an exception**, `Cancelled` or `DeadlineExceeded`, thrown by a wait. It is the same in both styles.

## Cost

Optimised build, best of five rounds, on 2026-12-27. The first three ran in a cloud session with 4 processors, and Visual Studio on a PC with other work on
it. So compare the rows, and not the last column with the others. Read them as sizes, not as exact figures.

| | GCC 14 | GCC 15 | Clang 21 | Visual Studio 2026 |
|---|---|---|---|---|
| Read the current context | 17 ns | 17 ns | 15 ns | 12 ns |
| Make a new context with a nearer deadline | 79 ns | 75 ns | 64 ns | 119 ns |
| Await a task that is ready | 26 ns | 24 ns | 23 ns | 94 ns |
| Await two tasks together with `all` | 0.55 µs | 0.53 µs | 0.52 µs | 1.5 µs |
| Move to another loop | 13 µs | 13 µs | 13 µs | 1.6 µs |
| A call on the blocking pool, and back | 26 µs | 26 µs | 25 µs | 20 µs |
| Plain code that waits for an awaiting call | 26 µs | 27 µs | 25 µs | 0.4 µs |
| Memory that one waiting request asks for | 840 bytes | 824 bytes | 784 bytes | 951 bytes |

The context itself is cheap. Waking another thread is what costs, and a plain call pays for that at each wait. On Windows the waiting thread often sees the answer before it sleeps.

## What the design must take from this

1. **`std::function` cannot hold an awaiting handler.** With the lifetime attributes of TL-11, Clang refuses `std::function<Task<>()>`. The router needs its
   own small holder, marked as a wrapper. A user's lambda that only passes a task on is refused too. It must
   `co_await` the task, because a C++20 lambda cannot carry that mark.
2. **The lint check of TL-12 forbids our own style of handler.** `cppcoreguidelines-avoid-capturing-lambda-coroutines` flags each awaiting lambda with
   captures: 30 times in the test file, and AddressSanitizer found no fault in them. The engine or the
   caller's expression keeps those lambdas alive. Step 4 must choose: switch the check
   off for user code, or show handlers that capture nothing.
3. **A child must not use the locals of a `scope` body.** They die when the body ends, and the children go on. No compiler and neither lint check
   said a word about a pointer to such a local. AddressSanitizer found it at run time. `all(a(), b())` does not have this trap, so it must be the first choice in the
   documentation, and `scope` the exception.
4. **Zero means "no limit".** PostgreSQL's `statement_timeout` and many HTTP clients read it so. A remaining 0.4 ms that is rounded down would remove
   the limit just when time runs out. `time_left()` rounds up, and throws when nothing is left.
5. **A task goes back to its loop between steps.** The usual way, where one coroutine jumps straight into the next, needs a tail call, and a
   debug build does not promise one. A fault that resumes on the stack crashed the test of 300,000 short awaits.
6. **Pools may wait in one direction only**: plain threads wait for loops, loops wait for the blocking pool, and that pool waits for nothing of ours. The first
   version ran the helpers of `parallel` on the blocking pool. Five children that each needed a blocking call then hung for ever, and neither a deadline nor
   a disconnect freed them. Now they run on the plain threads, the caller helps, and `wait()` inside `blocking()` is refused.
7. **A finished request must leave the queue.** The first version of `parallel` left unused helpers in the queue. They took the last places, and an
   innocent request was refused with "queue full". It showed as a test that hung about once in 13 runs on a busy computer.
8. **Our own plain waits can refuse on a loop at once**, with the route in the message. The watch is only needed for calls that we do not own.
9. **A new context must stay inside its scope.** The first `with` replaced everything, so a child under `with(current().with_deadline(...), ...)` kept the
   parent's stop token and missed the cancellation of its own scope. Now `with` always keeps the scope's cancellation and the nearer deadline.
10. **`with(context, task())` and `with(context, lambda)` differ.** A lambda that only makes a task would run it later, under the old context. That
   does not compile here, and the message says what to write.
11. **`current()` must never be inlined.** The language lets a compiler keep the address of a thread's variable across a suspension.
    `measure/tls.cpp` looks for it. GCC 14, GCC 15, Clang 21 and Visual Studio 2026 did not do it in that program.
12. **A short wait is long on Windows.** A pause of 50 µs takes about 15 ms there, because the loop waits on a condition variable and Windows wakes it at its next
    clock tick. A deadline is late by as much. The real loop needs a high-resolution timer on Windows, or the documentation must give this limit.

## Questions for the owner, in step 4

- **May user code read the context from anywhere?** `current()` is short, and it is what a Spring developer expects. It also hides that a function needs an
  identity. The other form passes `Context` as a parameter. Proposal: `current()` for both styles, because P-02 keeps it out of domain classes anyway.
- **What happens when a blocking call outlives the deadline?** Nothing can interrupt it. The request then waits for it (CTX-04), and the client gets its
  answer late. The other choice is to answer first and clean up later, which needs a rule for who owns the state.
- **CTX-03 needs a limit in its words.** A blocking call that has started runs to its end, also after a disconnect. So "cancels" holds at the next wait of
  our own. Proposal for awaitables of others: our clients for HTTP and SQL must take the stop token and the deadline, and the documentation says that any other one
  holds its request up.
- **What do we say about foreign coroutine types?** See the first line of the next section. Proposal: the documentation forbids `current()` there.

## What it cannot do

- **Protect code inside a foreign coroutine.** If request B resumes a coroutine of another library that request A waits for, `current()` inside that
  coroutine is B. That is the fault that CTX-02 forbids, and nothing reports it. Our own tasks, and the result that they fetch, always see A.
- **End a wait for an awaitable of somebody else.** After a disconnect or a deadline the handler still waits. If nothing ever resumes that awaitable, the
  request never ends, and the engine cannot close.
- **Give a stop callback its own request.** `std::stop_callback` on `current().stop()` runs on the thread that disconnects. If that thread works for another
  request, `current()` in the callback is that other one.
- **Keep a thread that a handler left behind safe.** Its context is cancelled when the request ends, or the scope in which it started, so its waits end. A thread that still runs when the
  engine is destroyed can touch freed memory.
- **Hand a context out of a child.** It ends with the scope of that child. A child that returns `current().with_identity(...)` gives back a context whose
  `check()` and `time_left()` throw, although the request goes on. `with(context, ...)` works, because it follows the request where it runs.
- **Stop a loop that computes and never waits.** The code must call `current().check()`.
- **Stop `catch (...)` from swallowing a cancellation.** The next wait throws again, so the request still ends, but later.
- **End a `blocking()` call that waits in the queue.** After a disconnect or a deadline it never starts, but the request still waits for its turn. Step 4 should
  take it out of the queue.
- **Free a child before its scope ends.** A scope that starts children for hours keeps every frame.
- **Tell a short pause of the whole computer from a blocked loop.** Both look the same to the watch.

## What it did not try

Real sockets, HTTP and PostgreSQL, OpenTelemetry's storage (`02-architecture.md`, section 2.4), work that outlives its request, memory per request from an
arena, the debugger scripts, and TX-08.

## Run it

```bash
bash trials/context/run.sh                                                      # Visual Studio 2026
bash scripts/lane.sh gcc-14 bash trials/context/run.sh                          # or gcc-15, clang-21
bash scripts/lane.sh gcc-14 bash trials/context/tests/faults.sh 1               # planted faults, parts 1 to 5
```

`run.sh` builds a debug and an optimised version, and on Linux also one for each sanitizer. `tests/faults.sh` plants 39 faults, one at a time, and each
turned a test red or made it hang on GCC 14. A copy without a fault stayed green under both sanitizers. A fresh reviewer found seven faults in the first version. Four are repaired. Three
are repaired in part, and the rest of them opens the list above: foreign coroutines, threads left behind, and a queued `blocking()` call. A second reviewer, on the version with
the Windows repairs, found that a thread that a child left behind was cut off from the request's cancellation. That is repaired. The wait for an awaitable of somebody
else, which nothing can end, is not.
