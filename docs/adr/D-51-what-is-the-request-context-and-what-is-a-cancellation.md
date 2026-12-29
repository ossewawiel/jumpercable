# D-51. What is the request context, and what is a cancellation?

Proposed 2026-12-28 by the designer of issue #14, stage 1. Changed in round 2 the same day. Closed in part on 2026-12-28: only the points
directly under the owner's answer. The rest is still a proposal, and only the owner closes it.

**The owner's answer, 2026-12-28:** "Yes to all" (yes to the seven questions that came with pull request #50, and the signature).

- A cancellation is no `std::exception`, so code that catches errors and goes on does not swallow a stop by accident. The owner knows the cost: a
  program with its own `main` can end in a crash when it does not handle a cancellation itself.

The rest of this record is the proposal. Only the points above are decided.

- **The proposal.** `jumper/base/context.hpp` holds a value, `jumper::Context`: who asks (`Identity`), for which trace (`Trace`), what the work is
  called (`name`), until when, and whether anybody still wants the answer. Code reads it with `jumper::Context::current()`, the same call in plain
  and in awaiting code (P-06). No parameter carries it. This is what trial 4 built, with public names.
- **A context never changes.** `with_identity`, `with_trace` and `with_name` give a new one. `jumper::with(context, code)` runs plain code under
  it, and `jumper::with(context, task)` runs a task under it.
- **Outside a request the answer is "none", and nothing throws.** D-47 asked for this, for the logger. `Context::current()` is `noexcept`. In a
  constructor, a start or a stop function, a listener of those and on a thread of the user's own, it returns an empty context: nobody, no
  trace, no name, no time limit, never cancelled. `time_left()` returns nothing there, and `check()` returns. The trial's test `context` asks in
  each of those places.
- **`with` changes who asks, and never how long.** The code under `with` gets the identity, the trace and the name of the new context. It keeps
  the time limit and the cancellation of the place where it runs. *The reason:* trial 4 planted the fault `with-escapes`, where code under a
  fresh context outlived its request. With this rule no context that a user builds can remove a limit.
- **A time limit is a duration, and it only comes nearer.** `jumper::with_timeout(time, task)` sets one. `Context::time_left()` reads it, for a
  client that passes it on (CTX-05). There is no public type for a moment and none for a deadline.
  - `time_left()` is never zero: a rest below one millisecond counts as one. Zero means "no limit" to PostgreSQL and to many clients (trial 4).
  - `time_left()` throws `jumper::Cancelled` when no time is left or the work was cancelled. An outgoing call for nobody should not start.
- **A cancellation is `jumper::Cancelled`, and it is no `std::exception`.** A wait throws it when its work was asked to end: by a stop, by a client
  that went away, by a time limit, or by a failure beside it in `jumper::all`.
  - *The reason:* the most common loop in a service is "try, log the failure, go on": `catch (const std::exception& e) { log(e); }`. If a
    cancellation were a `std::exception`, that loop would log the stop as a failure and go on, and the stop would hang on correct-looking code.
    Trio's `Cancelled` and `boost::thread_interrupted` are outside the common base for the same reason.
  - *What it costs:* `error.hpp` says of `jumper::Error`: "Every exception of the framework". That sentence was no longer whole. **It now
    says:** "Every failure that the framework throws. A cancellation is no failure: see `jumper::Cancelled` in `context.hpp`". The
    change is one comment in a signed header. The owner signed it with pull request #50.
  - *What still swallows it:* `catch (...)` without `throw;`. The next wait of the same work throws again at once, so a loop spins instead of
    sleeping, and the blocked-loop report names it (D-53). The stop then reports the component as stuck (D-50). The trial's test
    `ignores_cancellation` is that case.
- **A time limit that ends is `jumper::DeadlineExceeded` for the caller, and `Cancelled` for the work.** Inside `with_timeout` the task is
  cancelled like any other. When it has ended, `with_timeout` throws `DeadlineExceeded` to its caller, a `jumper::Error` with
  `JUMPER-BASE-0004`, the limit and the name of the work. So the code that set the limit can catch exactly its own limit. A stop or a client
  that went away during the same wait stays a `Cancelled`. The trial's test `deadline` shows both.
- **`Context::stop_token()`** gives a `std::stop_token` that is asked to stop on a cancellation and when the time limit is over. It is for code
  that waits with the tools of the standard library. `<stop_token>` is in the C++20 library of every supported compiler.
  - *A callback on that token runs without a context.* A `std::stop_callback` runs on the thread that ends the work: the thread of a stop, of a
    timer, or of another request. In round 1 it saw the identity of that thread's work, so a callback of ann's request could log as bob
    (CTX-02). The library now empties the context around every request to stop. `Context::current()` is empty in such a callback, and the
    header says so. The callback captures what it needs.
- **A context that somebody kept is over when its work has ended.** "Its work" is the task that ran under it, and for `with_timeout`, `all`,
  `first` and a scope also the tasks inside. `check()` and `time_left()` on a kept copy throw `jumper::Cancelled` from then on. Round 1 said
  so in a comment, and it held only for some of the waits.
- **Cleanup after a cancellation does not wait.** After `jumper::Cancelled` no wait of that work succeeds any more. A destructor and a `catch`
  that ends with `throw;` do plain cleanup: close, tell a library to give up, count. Cleanup that must wait, such as a rollback over the wire,
  is handed to a scope of a component that stops later. A shield, which lets a wait succeed for a limited time after a cancellation, is left out:
  see D-54 for what it costs to add.
- **`Context::name()`** is what the work is called in reports: the route of a request. CTX-06 asks for "the route name" in the blocked-loop
  report, and the report must not depend on jumper-web. A server sets it with `with_name`.
- **`Identity` is small on purpose.** It has a subject, and "nobody" when empty: `jumper::Identity{""}` is nobody too, where round 1 made it
  somebody without a name. jumper-security adds what a rule needs (roles, claims) in its own
  job. `Identity` holds a shared state, so a later field is an addition.
- **`Trace` is the three values of the `traceparent` header of W3C Trace Context,** as plain bytes. jumper-telemetry formats and parses the
  header. *What it lacks:* the `tracestate` header, a list of vendor entries that a service must pass on. `Trace` is a plain struct today, so a
  field with a default value is an addition for every user who names the fields. A user who lists three values in braces keeps compiling.
  jumper-telemetry decides whether that field is a string here or a value of its own beside the trace: a note for job #17.
- **A domain class does not include this header (P-02).** It gets the identity as a parameter from the code that wires it.

**Codes:** `JUMPER-BASE-0004 deadline_exceeded`, with the details `limit` and `work`.

- **The cost if we are wrong.**
  - `Cancelled` outside `std::exception` surprises a C++ programmer who writes `catch (const std::exception&)` in `main` and expects it to catch
    everything of a library. `EventLoops::wait` can throw it to plain code. The header says it at `Cancelled` and at `EventLoops::wait`.
  - Reading the context costs a thread-local read and a reference count. Trial 4 measured the read. If step 5 shows the count, `current()` can
    return a reference that lives for one step, as an addition.
  - A context from a thread-local is hidden input. P-06 chose it, so that plain and awaiting code read the same way.
- **What would reopen it.** A measured share of `Context::current()` in a request above the targets. A security design in step 9 that needs the
  identity to change inside one context. A user report that `Cancelled` escaped a `catch (const std::exception&)` in `main` and ended a program.
- **The cost if a cancellation outside `std::exception` is wrong:** a program whose outermost `catch (const std::exception&)` misses it ends through
  `std::terminate`. That is a host program with its own `main` that calls `EventLoops::wait` for a request that was cancelled. `jumper::run` has to
  catch it itself: a note for the job that builds jumper-app.
- **Rows for the map:** the thread-bound holders (`SecurityContextHolder`, `RequestContextHolder`, the MDC), and thread interruption. They are in
  section 7 of `01-spring-map.md`.
- **Where it shows:** `libs/base/include/jumper/base/context.hpp`, sketches 9 to 12 and 16 in `examples/sketches/async.cpp`,
  `examples/await-with-a-time-limit.cpp`, `examples/wrong/with_a_lambda_that_makes_a_task.cpp`, and the trial's tests `context` and
  `context_rules` with the faults `callback-sees-the-stopper`, `kept-context-lives-on` and `empty-subject-is-somebody`.
