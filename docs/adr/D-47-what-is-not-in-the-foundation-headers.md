# D-47. What is not in the foundation headers, and how does it fit later?

Proposed 2026-12-27 by the designer of issue #13, and changed on 2026-12-27 after each of three reviews. Not closed: only the owner closes a decision.

- **One header for the foundation (AG-05).** `<jumper/jumper.hpp>` includes jumper-base, jumper-config, jumper-container, jumper-log and jumper-app.
  A starter has a header of its own, as it has a name of its own in `main` (D-15). So the umbrella does not grow with each starter, and a program
  never includes a starter that it does not link. The first text of this record said that no umbrella was needed. AG-05 asks for one.

The five headers of issue #13 leave these out on purpose. Each one fits later as a new header or a new accepted form, and no line of a user changes.

| Left out | Why | How it fits later |
|---|---|---|
| The request context: identity, trace, deadline, cancellation (CTX) | Its shape follows the task type of `jumper-async` (D-30), and the context trial's questions belong to job #14 | A new header `jumper/base/context.hpp`. The logger and the events read it from behind the headers |
| Time as a component (TST-04) | A test clock must also drive timers and waits, and those belong to `jumper-async` | An interface in `jumper-base` or `jumper-async`, designed in job #14. A component asks for it in `jumper::deps` |
| A factory dependency (CTR-09) | Not in 0.1 | One more kind of entry in `jumper::deps`, beside `tagged` and `All` |
| Decorators | No contract of 0.1 names them, and the decorator trial's questions belong to jobs #14 and #15 | A new header `jumper/container/decorator.hpp`, and one more call on the result of `add` |
| Live settings and mounted folders (CFG-08, CFG-09) | Not in 0.1 | A new type that a component asks for. `jumper::Config` stays a value that never changes |
| A start, stop or listener function that returns a task | `jumper-async` has no header yet | One more accepted form of `.on_start`, `.on_stop` and `.listens`. This one changes `container.hpp`, by an addition |
| A stop function that learns its deadline | A plain stop function needs none. A web server does, to cancel its requests before the limit (APP-03), and it belongs to job #14 | One more accepted form of `.on_stop`: a function that takes the deadline. The row of a stop function already carries an argument, so this is an addition (D-43) |
| A probe port that answers during the startup tasks | No header serves a probe yet. The starter of `jumper-ops` will | Work for jumper-ops: the probe port opens before the startup tasks, in a phase before `application` (D-43) |
| A stop request between two start functions | Today the request waits until the start has ended (D-43). No contract asks for more | The start looks for a request between two start functions and ends as a failed start does. No call of a user changes |
| A way for a component to ask for a stop | No contract and no sketch asks for it. `Availability::broken` asks the platform for a restart | One more function on a component that every application has, such as `jumper::Availability` |
| A limit for the last log lines when nobody reads the output | Only the incomplete stop has its second (D-45). A stop in order waits for the output | A setting beside `jumper.stop.timeout`, with the job that builds jumper-log |
| A check that each stop function of our own starters has a limit | D-43 makes it a rule for our starters, and nothing checks it yet | A test in the job of each starter, or one check over the rows of all starters |
| A place for telemetry in the last second of `jumper::run` | jumper-telemetry has no header yet | After an incomplete stop, `run` gives the log one second (D-43). The telemetry job decides whether its queue shares that second |
| A way for a host to take the log lines | No contract and no sketch asks for it yet (D-45) | One more object for `Application::provide` |
| Transactions and the cache | Jobs #14 and #15 | `jumper-tx` needs `jumper::deps` and `jumper::Error`, and both exist |
| The error pages of ERR-02 | A page is written with the code that throws the error | Each code is a constant with a comment in the header of its module. The comment lists the details of its faults. The page generator reads those |

- **Tried against the future.** Three first sketches of job #14 were written against these headers, in a folder outside the repository, with
  stand-ins for the headers of jumper-async, jumper-web and the request context: an awaiting component, the request context behind the logger,
  and a web handler that the web starter collects with `jumper::All<jumper::Routes>`. They type-check, and no foundation header changed for them.
  One form does not fit yet: a start function that returns a task. The header refuses it with a sentence, and the sketch did not need it.
- **What those sketches do not prove.** They type-check, and nothing in them runs.
  - They do not show that awaiting work stops cleanly. In the sketch, the stop function of the awaiting component asks its task to end and
    returns before the task has ended. The container would then destroy the component under a task that still runs. Job #14 must give a stop
    function a way to wait for its task, and must prove it with a test that runs.
  - The stand-in for jumper-web uses a name from `jumper::detail`. A real module may not. Job #14 must write `jumper::routes` with public names
    only, or ask for the one name that it needs to become public.
  - The logger asks for the current request when it writes a line. The context header must answer "none" for a line outside a request, on any
    thread and during start and stop. The stand-in assumed a request.
- **Job #14 will edit a signed file.** The stop function with a deadline and the function that returns a task are both new accepted forms of
  `.on_stop` in `container.hpp`. The owner signs that header (D-09), so each addition goes back to the owner.
- **What it costs if we are wrong:** if the task type needs something from the container that these headers do not offer, such as a start
  function that must be awaited before the next phase, the header gets one more overload. If it needed another signature for `add`, that would break
  every module.
