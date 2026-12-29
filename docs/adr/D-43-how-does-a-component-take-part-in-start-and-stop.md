# D-43. How does a component take part in start and stop?

Proposed 2026-12-27 by the designer of issue #13, and changed on 2026-12-27 after each of three reviews. Closed in part on 2026-12-28: only the points directly under the owner's answer. The rest is still a proposal, and only the owner closes it.

**The owner's answer, 2026-12-28:** "Ja vir al sewe, en ek teken" (yes to all seven, and I sign).

- A program has 8 seconds in total to stop, and each program can change that. The owner knows the cost: long requests are cut off, and when one
  component hangs, the ones after it may not be closed properly.
- When a component refuses to stop, a program that Jumpercable runs reports it and ends at once. Inside another program the component stays in memory.
  APP-03 has new wording, which follows from this.

The rest of this record is the proposal. Only the points above are decided.

- **The proposal:** no base class. The line that adds the component names the member functions:
  `app.add<Poller>(deps<Store>{}).phase(jumper::Phase::serving).on_start(&Poller::start).on_stop(&Poller::stop, std::chrono::seconds{2})`.
  A start function and a stop function take no parameter and return nothing.
- **The reason:** a domain class does not include the framework (P-02). With a base class `jumper::Lifecycle`, every class with a thread would.
- **Four phases with names, and one phase for each component:** `infrastructure`, `resources`, `application` (the default) and `serving`. Start runs
  them in this order, and stop runs them backwards. Inside a phase a component starts after the components that it needs.
  **A need is stronger than a phase:** a component never starts before a component that it needs, and never stops after it. When a component
  needs one of a later phase, the start of the needed component moves forward, into the phase of the one that needs it, and its stop moves
  back in the same way. A fresh agent asked. Spring gives each component
  a number. *The reason for names:* a number is only right beside every other number in the program, and a starter cannot see those.
  *The cost if we are wrong:* a program that needs a fifth step between two phases cannot say so. A phase between two others is an addition.
- **The order of a start (APP-01):** check everything, build the components, run the start functions phase by phase, turn readiness on, publish
  `ReadinessChanged`. A startup task is a start function in the phase `application`. So the program is ready only after the task has ended, as with
  Spring's runners. All of it runs on the thread that calls `start()`.
  **One difference from Spring:** there the web server is up while the runners run. Here no port is open before the phase `serving`, so a liveness
  probe gets no answer during a long startup task, and a platform may restart the program. *Work for jumper-ops:* the probe port must open before
  the startup tasks (D-64). The row for the runners in the map says "Change" for this reason.
- **The order of a stop (APP-02):** turn readiness off and publish; go on working for `jumper.stop.delay` (0 seconds); run the stop functions from
  `serving` back to `infrastructure`; destroy the components in reverse order of construction (CTR-06).
- **A stop function, not a destructor, ends work that matters.** The trials showed that a shutdown, a timeout or a destroyed task runs no `catch`.
- **One time limit for the whole stop:** `jumper.stop.timeout`, 8 seconds, for all stop functions together. With the delay at 0 the whole stop
  stays below 10 seconds (CN-06). One stop function can have a shorter limit of its own, in code. Spring has 30 seconds for each phase, so four phases
  could take two minutes, and a platform that waits 10 or 30 seconds would kill the program in the middle.
  *The cost if we are wrong:* a service with long requests sets the key. A port from Spring that set the old key must set the new one.
- **What the limit does not cover.** The listeners of `refusing_traffic` run before it, and the destructors run after it. Neither has a limit, so
  each returns quickly, and work that can take long belongs in a stop function. In a program of its own, a second stop request ends the process.
- **The stop, as one story.** Stop functions run on a thread of the library, so the stop can go on when one does not return.
  1. A stop function that is still running at its own limit, or when the time of the whole stop is over, is **left behind** on its thread.
     A stop function that throws has returned: the exception is logged.
  2. After the last stop function, `Events::publish` delivers nothing more. A call that is still inside a listener at that moment is waited for
     until the time is over. Then it counts as stuck too. *Example:* `Checkout::stop()` publishes, and the listener in `Receipts` hangs. Nobody
     needs `Receipts`, and still it may not be destroyed.
  3. The component of a stuck function is **kept**: it is not destroyed. Every component that it needs, directly or through others, is kept too and
     gets no stop call, because the stuck function may still use it.
  4. The stop functions that have not begun when the time is over are **not called**, and their components are kept in the same way.
  5. So a component is only ever destroyed after its own stop functions have returned, when no call is inside one of its listeners, and after
     everything that uses it is gone. A thread that was left behind reaches nothing that was destroyed: what its component needs is kept, and a
     `publish` from it delivers nothing. Every other component stops and is destroyed as usual.
  6. The outcome holds one fault `JUMPER-APP-0003` for each function that was stuck (`stuck`, and one `kept` for each component that stays alive
     for it), and one for each stop function that was not called (`not_called`).
  7. After an incomplete stop, also one inside a failed start, every later `stop()` throws the same error again, and `start()` throws
     `JUMPER-APP-0003`. `stop()` throws nothing but that `jumper::Error`.
  *The limit of this:* the library knows stop functions and listeners, and no other call. So point 5 holds for what a stuck function reaches
  through the needs of its component and through `publish`, and for nothing else. A host ends its own calls into components before it calls
  `stop()`, and a component ends the work of its own threads in its stop function. A pointer that one component hands to another while the
  program runs is invisible to the container, and the component that hands it out must take it back in its own stop function.
- **The cost of one limit for everything.** One stuck function without a limit of its own uses all 8 seconds. Then no later stop function is
  called: no pool is closed and no telemetry is sent by a stop function, though APP-02 names both. What is safe is safe by other means: nothing
  that a running thread may use is destroyed, and the log has its own second (below).
  - *Why no part of the time is kept for `infrastructure`:* a kept component gets no stop call, and what a stuck component needs is kept. So a
    reserved second would serve only the infrastructure that no kept component needs. It would also take a second from every stop that is
    merely slow. The limit of one function is the tool: `.on_stop(&T::stop, std::chrono::seconds{2})` ends the wait for that function after two
    seconds, and the stop goes on.
  - **A rule for our own starters:** each stop function of a Jumpercable starter has a limit of its own. Then only a user's function can use up
    the time. The owner accepted the cost that is left.
- **In a host program,** `Application::stop` then throws `JUMPER-APP-0003`. What was kept lives until the process ends, and so must the objects that
  the host gave with `provide`: the host lets go of them and never destroys them (D-46). The application object cannot start again.
  The host may still use those objects, with the care that it took while the application ran. A stuck thread may also use static objects, and a
  return from `main` destroys those, so a host that goes on ends its process with `std::_Exit`, as `jumper::run` does.
  *The cost if we are wrong:* memory and a thread that a host never gets back. The other choice is to destroy an object that a running thread uses.
- **In a program of its own,** `jumper::run` names each stuck component in a report that it writes straight to the standard error output. The log
  is a queue that never waits (D-45), so a report that went through it could be lost when the process ends. Then `run` gives the log at most one
  second to write what it still holds, and ends the process at once with status 1 (APP-03). It runs no destructor of a static object, because the
  stuck thread may still use them. With the delay at 0 that is 8 seconds and 1 second, below the 10 of CN-06.
- **A failed start takes down what it built (CTR-07).** A stop function runs for a component whose own start functions have all returned, or that has
  none. Then everything is destroyed in reverse order, and `start()` throws `jumper::StartupFailed`. So a failed start leaves nothing behind.
  **The one exception** is a stop function that does not return during that take-down. The same story holds: its component is left behind, the
  exception also carries the faults `JUMPER-APP-0003`, the application cannot start again, the given objects must live on, and `jumper::run` ends
  the process at once. The second design promised "nothing is left" without this exception.
- **Three cases at the edge.**
  - A stop request that arrives while the application starts waits: the start goes to its end, and the stop follows at once. *The reason:* the
    constructors and the start functions run on one thread, and nothing can interrupt them from outside. A second request still ends the process.
  - `stop()` from another thread while `start()` runs waits until the start has ended, and then stops the application.
  - `stop()` from inside the start or the stop itself, such as from a stop function, returns at once and changes nothing, because it cannot wait
    for itself.
- **A second stop request ends the process at once** with status 1 (CN-06). Only `jumper::run` hears signals. A host calls `stop()` itself.
- **APP-03 said that work at the deadline is "cancelled", and that "the process exits".** A plain function cannot be cancelled from outside.
  Awaiting work can, and that belongs to job #14. A host program does not exit. **APP-03 then said, until D-50 gave it a new first sentence on
  2026-12-28:** "Work still running at the stop deadline is cancelled where it can be and left behind where it cannot, and reported by name. A
  program that Jumpercable runs then ends, with a status that is not 0 when something was left behind."
- **In these first headers a stop function is not told how much time it has.** A web server needs that, to cancel its requests before the limit
  (APP-03). It fits later as a second accepted form of the same call, a stop function that takes its deadline. That is an addition: the row of a
  stop function already carries an argument. Job #14 added that form (D-50).
- **A component reports that the program is broken** with `jumper::Availability::broken("reason")`. Liveness turns to `broken` and stays so until
  the application has stopped. The state belongs to one run: the next `start()` begins as `correct`, because every component is built again.
  The starter of `jumper-ops` serves the probe that the platform asks. The first design had the state and no way to set it.
- **Two functions with one name.** `.on_start(&Menu::print)` and `.on_stop(&Menu::close)` take the function without a parameter when the class
  has two with that name, and that function is not const. Before, the compiler answered with an error of its own. `.listens` does not do this yet.
- **How `jumper-async` fits later:** a start or stop function that returns a task is one more accepted form of the same call. A first sketch of job
  #14 did not need it: an awaiting component starts with a plain function that hands its work to the runtime.
- **Rows for the map:** phase numbers, the time of a stop, runners, and the availability event. They are in section 7 of `01-spring-map.md`.
- **Where it shows:** `libs/container/include/jumper/container/container.hpp`, `libs/app/include/jumper/app/app.hpp`,
  `examples/start-and-stop-in-order.cpp`, `examples/run-inside-a-host.cpp`, `examples/wrong/start_function_with_a_parameter.cpp`.
