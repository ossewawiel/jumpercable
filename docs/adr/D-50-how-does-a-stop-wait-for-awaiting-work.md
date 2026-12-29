# D-50. How does a stop wait for awaiting work?

Proposed 2026-12-28 by the designer of issue #14, stage 1. It changes a header that the owner signed. Closed in part on 2026-12-28: only the points
directly under the owner's answer. The rest is still a proposal, and only the owner closes it.

**The owner's answer, 2026-12-28:** "Yes to all" (yes to the seven questions that came with pull request #50, and the signature).

- When work refuses to stop, the program reports the component by name, and keeps alive what that work still uses. APP-03 has new wording, which
  follows from this.

The rest of this record is the proposal. Only the points above are decided.

D-47 named the gap: in the first sketch, the stop function of an awaiting component asked its task to end and returned before the task had ended.
The container then destroyed the component under a task that still ran. D-47 asked for a way to wait, and for a test that runs.

- **The proposal: a stop function stays plain, and `jumper::TaskScope::stop` waits.**
  `void stop() { work_.stop(); }` asks the tasks of the scope to end, and returns only when no task of the scope runs any more. The container calls
  that function as it calls every stop function (D-43). So the story of D-43 holds for awaiting work without a new rule:
  - The task ends in time: the stop function returns, and the component is destroyed after it.
  - The task does not end: the stop function does not return. At its limit the container leaves it behind, reports the component by name with
    `JUMPER-APP-0003`, and keeps the component and what it needs alive. The event loops are among what it needs, so the task goes on running on
    live objects. A program that Jumpercable runs then ends with status 1 (APP-03).
- **`TaskScope::stop(grace)` in three steps.**
  1. It waits for the tasks to end by themselves, for at most `grace`. Without `grace` it does not wait. In this step the scope still
     starts tasks, and waits for them too: a request in flight may need a task of its own to finish. From step 2 on, `start` returns false.
     The test `scope_rules` starts a task during the grace step, and the fault `grace-step-starts-nothing` is caught by it.
  2. It asks the tasks that still run to end. Each of their waits ends with `jumper::Cancelled` (D-51).
  3. It waits until every task has ended. This wait has no limit of its own.
  - *Why step 3 has no limit.* A limit there would let the stop function return while a task still runs, and the container would destroy the
    component under it. The limit that counts is the container's: it knows which components to keep.
  - *What step 3 waits for.* A call inside `jumper::blocking` that has begun runs to its end: nothing can interrupt it. A task that swallows the
    cancellation and never waits again does not end.
  - *A grace of zero or less does not wait.* Round 1 did not say what a negative grace does. A stop function that subtracts its reserve from
    a short limit gets one: `limit - 500ms`.
  - *A second call waits like the first.* Two threads may call `stop`, and neither returns while a task still runs. After the stop, `start`
    returns false (D-49).
  - *Who may call it.* Plain code that is no work of this scope. On an event loop it throws `JUMPER-ASYNC-0001`, and inside `jumper::blocking`
    `JUMPER-ASYNC-0002`, as round 1 had it. Round 2 adds one case: a plain handler that a task of this scope awaits. The stop would wait for
    that task, and the task waits for the handler. It hung in round 1. It throws `JUMPER-ASYNC-0002` now. The application's own `stop()` has
    the same trap one level up, and the signed `app.hpp` gains a sentence for it.
- **A task that only waits for more work must not use up the grace.** A connection that is kept alive waits for its next request, maybe for a
  minute. With `stop(grace)` alone, every stop of a server would last the whole grace. The stop function tells such tasks first, with a
  `jumper::Completion<>` that each of them awaits beside the wait for its next request (D-55, D-56):
  `void stop(std::chrono::milliseconds limit) { listener_.close(); stop_began_.complete(); connections_.stop(limit - reserve); }`.
  The trial's test `drain` has three idle connections and one request of 150 ms, and a stop function with 2 seconds: the stop returns in
  under a second, after that request is answered.
- **A stop function may learn its time: `void stop(std::chrono::milliseconds limit)`.** D-47 names this addition. `limit` is the function's own
  limit, or what is left of the whole stop when that is less. A server uses it to let requests finish and still have time to cut off the rest:
  `void stop(std::chrono::milliseconds limit) { listener_.close(); requests_.stop(limit - std::chrono::milliseconds{500}); }`.
  - *A duration and not a moment.* The rest of the header speaks durations (`sleep_for`, `with_timeout`, `time_left`), and a moment would need a
    clock type in a signed header. The cost: the function must subtract what it has already used. In practice it calls one thing.
  - *Real time, also under a test clock.* A stop guards against work that hangs, and work hangs in real time (D-52).
- **No stop function that returns a task.** D-47 listed "a start, stop or listener function that returns a task" as a possible form. Stage 1 does
  not add it.
  - *The reason:* a plain stop function with `TaskScope::stop` already waits, and it does so on the thread and under the limit that D-43 defines. A
    stop function that returns a task would need the event loops to be up during the stop, a second rule for "left behind", and a second way to
    write a stop (AG-02).
  - *A startup task that awaits* needs no new form either: `void load() { prices_ = loops_.wait(load_prices()); }`. Sketch 14 shows it.
  - The header says so where the mistake happens. `.on_stop(&T::stop)` with a function that returns a task fails with: "An awaiting function is
    not stopped here: a stop function ends its jumper::TaskScope".

**The lines that change in `libs/container/include/jumper/container/container.hpp`**, which the owner signed again:

- The comment "Every application also has" gains `jumper::Clock` (D-52).
- A new helper `detail::is_timed_step`, beside `detail::is_step`.
- The comment of `.on_stop` loses "The function is not told how much time it has" and gains four lines: three on the new
  form, and one on a class that has both forms.
- In `Added::on_stop`, the sentence of the `static_assert` names both forms and ends with "a stop function ends its
  jumper::TaskScope", and one more branch keeps a function that takes the time.
- No new include, no new type and no new function of `detail::writer`. The row of a stop function already carried an argument (D-43). The
  library now always passes the address of the time, and a stop function without a parameter ignores it.

**What the trial shows** (`trials/async-stop/`, 2026-12-28, on GCC 14 and 15, Clang 21 and Visual Studio 2026, with the sanitizers):

- `stop_while_awaiting`: a task that waits five minutes ends at once. The story is: task ended, stop function returned, component destroyed,
  the store that the task used destroyed. A loop that catches `std::exception` does not swallow the stop.
- `ignores_cancellation`: a task that swallows the cancellation. The stop reports the component as stuck, keeps it, its store, `jumper::EventLoops`
  and the event loops, and the task goes on using the store. Nothing is destroyed under it.
- `stop_with_limit`: the stop function receives 600 ms, its own limit, and less when the whole stop has less. A letter that needs 100 ms is
  sent. A letter that needs an hour is cut off. The stop function returns after both.
- `server`: a request in flight finishes during the stop, an endless one is cut off, and no request outlives the server.
- `scope_rules`: two calls of `stop` both wait, a negative grace does not wait, the grace is real time under a test clock, and `start` after
  the stop runs nothing. `refusals`: a stop from work of its own scope is refused.
- `tests/faults.sh` plants the opposite of each rule. It names the test that must see each fault, and counts the fault as caught only when
  that test goes red, hangs, or ends in a report of a sanitizer.

- **The cost if we are wrong.**
  - A stop function that forgets `TaskScope::stop` is the old fault again. The destructor of the scope is the net (D-49).
  - A component that drains needs to do the subtraction itself. If it passes the whole `limit` as `grace`, step 3 has no time left, and a task
    that needs cutting off makes the function late: the component is reported as stuck although it would have ended a moment later. The header
    shows the subtraction in its example.
- **What would reopen it.** A starter of jobs #15 to #18 whose stop must await something that no scope owns, such as a goodbye message on a
  connection. Then a stop function that returns a task is the addition that D-47 already names.
- **APP-03 now says, in place of its first sentence:** "Work still running at the stop deadline is cancelled where it waits and left behind where it
  does not: a blocking call that has begun, and a task that ignores its cancellation. What is left behind is reported by the name of its component,
  and that component and what it needs stay alive." The judge for it is not written yet.
- **Rows for the map:** the stop callback of a `SmartLifecycle`. It is in section 7 of `01-spring-map.md`.
- **Where it shows:** `libs/container/include/jumper/container/container.hpp`, `libs/async/include/jumper/async/async.hpp`, sketches 13 and 18 in
  `examples/sketches/async.cpp` (sketch 18 names its limit: `.on_stop(&Server::stop, std::chrono::seconds{5})`),
  `examples/wrong/stop_function_with_a_wrong_parameter.cpp`, `examples/wrong/stop_function_that_awaits.cpp`,
  `trials/async-stop/`.
