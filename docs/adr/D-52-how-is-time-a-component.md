# D-52. How is time a component?

Proposed 2026-12-28 by the designer of issue #14, stage 1. Changed in round 2 the same day. Closed in part on 2026-12-28: only the points
directly under the owner's answer. The rest is still a proposal, and only the owner closes it.

**The owner's answer, 2026-12-28:** "Yes to all" (yes to the seven questions that came with pull request #50, and the signature).

- `jumper::TestClock` is in jumper-base, beside `jumper::Clock`.

The rest of this record is the proposal. Only the points above are decided.

- **The proposal.** `jumper/base/clock.hpp` has two classes. `jumper::Clock` gives the time of day, and every application has one, as it has a
  logger. `jumper::TestClock` is a clock that stands still until a test moves it. A test puts it in place with the call that replaces any
  component: `app.replace<jumper::Clock>(clock)` (TST-03, TST-04).
- **One clock moves the time of day and every wait.** `jumper::sleep_for` and the limit of `jumper::with_timeout` run on the application's clock.
  So `clock.advance(std::chrono::minutes{5})` moves `clock.now()` and wakes the task that slept for five minutes, in one call. D-47 asked for
  exactly this: "a test clock must also drive timers and waits".
- **`advance` returns when the application is quiet again.** It fires every timer that falls due on the way, in the order of their times. For each
  one `now()` is the time at which it fell due. After each one it waits until the work that woke up has reached its next wait, also on the pools
  of `jumper::blocking` and `jumper::plain_handler`. So the next line of the test looks at the result, without a sleep and without a retry loop.
  - *What it does not wait for:* a thread of the user's own, and an answer from outside the program. The header says so.
  - *Work that was just started runs first.* `scope.start(task)` returns before the first step of the task. `advance` lets every such task reach
    its first wait before it moves the time, so `clock.advance(0s)` is the way to say "settle". The newcomer needed that and did not find it.
  - *A plain handler that waits counts as waiting.* A thread of the plain pool that sits in `EventLoops::wait` is not busy. In round 1 it
    counted as busy, and `advance` waited for it for ever while it waited for the clock (M5). The test's own thread must not sleep on the test
    clock, with `loops.wait(jumper::sleep_for(...))`: nobody is left to move the time.
  - *Code that asks another clock is not moved.* `std::this_thread::sleep_for`, a driver's own time limit and `std::chrono::steady_clock::now()`
    run on real time. Such a wait takes real time under a test clock, and `advance` waits for it when it runs in the application's work.
  - *From inside the application's work it throws,* with `JUMPER-BASE-0005`: there it would wait for itself. A negative time throws too.
- **The time of a stop is real time, also under a test clock.** That is `jumper.stop.timeout`, the limit of a stop function, and the `grace` of
  `TaskScope::stop`. *The reason:* a stop guards against work that hangs, and work hangs in real time. With a clock that stands still, a stop with a
  limit would never give up, and a test of a stuck stop would hang.
- **Both classes are in jumper-base.** D-47 left the module open: "in `jumper-base` or `jumper-async`". A domain-facing component that only needs
  the time of day should not include the async header, so the clock is in jumper-base. The timers behind it are in the library.
  - *The test clock sits beside it, and not in jumper-test.* The architecture listed "test clock" under jumper-test. The class needs the inside of
    the clock, and a user needs it in the first test that they write, before any HTTP test client. jumper-test can still name it in its own
    header. The owner agreed, and the architecture now lists it under jumper-base.
- **`Clock` is a closed class with one function.** It is no interface to derive from. *The reason:* a clock of the user's own could not drive the
  timers, and then `now()` and the waits would disagree. Two clocks exist, and the library builds both.
- **Wall time for people, a steady time line for waits.** `Clock::now()` returns `std::chrono::system_clock::time_point`. The waits of the real
  clock run on the steady clock, so a change of the system time does not cut a wait short. A test clock has one time line for both.
- **A time beyond the end of the clock is no time at all.** `sleep_for(std::chrono::nanoseconds::max())` waits until its work is asked to end,
  and `with_timeout` with such a limit sets none. In round 1 the sum overflowed, and the sleep returned at once.
- **There is no `sleep_until` and no repeating timer in stage 1.** `sleep_for` in a loop covers the examples. See D-54.

**What the trial shows** (`trials/async-stop/`, 2026-12-28): the test `test_clock` is the example `test-with-a-moved-clock.cpp`, running. After
four minutes nothing is saved. After the fifth, one order is saved before `advance` returns, although the save runs on the blocking pool. After
ten more, three are saved, each at its own time. A hundred waits of one hour take less than a second. `tests/faults.sh` plants an `advance` that
fires nothing, one that does not wait, timers that all see the end time, and a wait on the real clock. `test_clock` or `deadline` catches each.

**Codes:** `JUMPER-BASE-0005 test_clock_refused`, with the detail `by`.

- **The cost if we are wrong.**
  - "Quiet" is the library's own view. A component that hands work to a thread of its own makes `advance` return too early for that work, and
    the test needs its own wait there.
  - A test that calls `advance` while a task is inside a blocking call that never returns hangs in `advance`. The test's own time limit ends it.
  - `Clock` as a closed class refuses a user who wants a clock with a different source, such as a time server. They wrap it in a component of
    their own, and their waits still run on ours.
- **What would reopen it.** A test in the judge suite that cannot be written with `advance`. A user's component that needs to register its own
  work with "quiet": then one function on the clock is the addition.
- **The cost if the test clock in jumper-base is wrong:** one
  class in a production header that only tests use, about 25 lines.
- **Rows for the map:** a `Clock` that the program defines itself. It is in section 7 of `01-spring-map.md`.
- **Where it shows:** `libs/base/include/jumper/base/clock.hpp`, `examples/test-with-a-moved-clock.cpp`, sketch 15 in
  `examples/sketches/async.cpp`, and the trial's tests `test_clock`, `scope_rules` and `context_rules` with the faults
  `handler-that-waits-counts-as-busy`, `sleep-overflows` and `grace-on-the-test-clock`.
