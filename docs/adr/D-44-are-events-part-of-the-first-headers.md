# D-44. Are events part of the first headers?

Proposed 2026-12-27 by the designer of issue #13, and changed on 2026-12-27 after the first and after the second review. Closed in part on 2026-12-28: only the points directly under the owner's answer. The rest is still a proposal, and only the owner closes it.

**The owner's answer, 2026-12-28:** "Ja vir al sewe, en ek teken" (yes to all seven, and I sign).

- Events belong in 0.1, with their own test. APP-07 is now a contract of 0.1.

APP-07 was not a contract of 0.1 when these headers were written. They held events all the same.

- **The proposal:** a component hears an event with `.listens<E>(&T::function)`, and publishes with `jumper::Events::publish(event)`. An event is any
  type that can be copied. The library publishes `jumper::ReadinessChanged` and `jumper::LivenessChanged`.
- **The reason:** the probe application, which the judge runs in 0.1, writes "ready" and "not ready" to its journal from a listener. So hearing an
  event is needed now, and publishing one is the same mechanism. A header with only the one half would change when the other half arrives.
- **So APP-07 is in 0.1.** A header that the owner signs promises this behaviour, and a promise without a judge is the thing the programme
  forbids. `docs/releases/0.1/programme.md` now lists it. Its test on the Spring original is issue #47.
- **The behaviour is APP-07:** every listener runs before `publish` returns, on the caller's thread, and a listener that throws fails the publisher.
  The listeners after it do not run.
- **The two events of the library.** `accepting_traffic` is published after every start function has returned, and a listener that throws fails the
  start. `refusing_traffic` is the first step of a stop, and `broken` follows a call of `Availability::broken`. There a listener that throws is
  logged, because nothing can be failed any more.
- **When a listener hears.** From the moment its component is built until the last stop function has ended. An event that a constructor publishes
  reaches only the components built before it. An event that a destructor publishes reaches nobody.
  *The reason:* a stop function may publish, and another thread may be inside a listener. After the last stop function nothing new is delivered,
  and the stop waits for the calls that are still inside a listener. So no component is destroyed while a call is inside it (D-43).
  The second design delivered until the component was destroyed. A thread that was left behind could then call into a destroyed listener.
- **One difference from Spring:** a listener for `E` hears events of exactly the type `E`. Spring also calls it for every class derived from `E`.
  *The reason:* the library tells types apart by one address for each type, and it has no list of base classes.
  *The cost if we are wrong:* a listener for "every order event" names each type. A port from Spring that listens to a base class must be changed,
  and the compiler does not say so.
- **The order of listeners** is the order in which their components were built: by their needs, then by class name, by tag and by the place in
  the source (D-40). No number sets it.
- **`Events` is a closed class.** A test cannot put its own in its place. It builds a small application with the class under test and a listener.
  *The cost if we are wrong:* a unit test of one class that publishes needs four lines more.
- **How `jumper-async` fits later:** a listener that returns a task is one more accepted form. An asynchronous publish is a new function.
- **What would reopen this:** the owner wants 0.1 to hold only what a contract of 0.1 names. Then `Events::publish` leaves the header, and
  `.listens` stays for the two availability events.
- **Still to change:** the comment at the top of `app.hpp` says that APP-07 is not judged in 0.1. The header is signed, so the owner sees that change first (D-09).
- **Rows for the map:** events for derived types. It is in section 7 of `01-spring-map.md`.
- **Where it shows:** `libs/app/include/jumper/app/app.hpp`, `examples/start-and-stop-in-order.cpp`.
