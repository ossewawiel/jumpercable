# D-54. What is not in jumper-async yet, and how does a web server stand on it?

Proposed 2026-12-28 by the designer of issue #14, stage 1. Changed in rounds 2 and 3 the same day. Closed in part on 2026-12-28: only the points
directly under the owner's answer. The rest is still a proposal, and only the owner closes it.

**The owner's answer, 2026-12-28:** "Yes to all" (yes to the seven questions that came with pull request #50, and the signature).

- These wait until after 0.1: a group of tasks that grows, a limit on how many tasks run at once, a repeating task, and a function that makes a
  new trace.

The rest of this record is the proposal. Only the points above are decided.

Stage 1 gives the task, the scope, the waits, the pools, the context and the clock. Each name in the three headers has an example, a sketch or
a contract behind it. What follows is left out on purpose. Each row says what a user does today, and what it costs to add the thing later.
Every row is an addition. Round 2 said that a handle to a running task is not one. The critic showed that it is.

Five rows were missed by the newcomers of both rounds, who each wrote the thing by hand. They are marked **missed twice**, because the owner
will ask what it costs to leave them out.

| Left out | Why | What a user does today | What it costs to add later |
|---|---|---|---|
| A wait for a socket | jumper-net owns the sockets | The pretend server of the trial polls a flag with `sleep_for` | Nothing in this header. The library's own waits derive from `detail::own_wait`, and jumper-net returns tasks: `readable()`, `read()`, `closed()`, `accept()`. Each of them either takes nothing or is safe to cancel (D-56) |
| A failure in a `jumper::Completion` | A callback of another library hands over a status, and `jumper::Result<T>` holds one (D-55) | `jumper::Completion<jumper::Result<Reply>>` | One function, `fail(std::exception_ptr)`, and one branch in `wait`. No line of a user changes |
| **Missed twice.** A queue between tasks, and a signal that comes again | A completion is one value that comes once. No sketch of stage 1 needs a stream. The first newcomer asked for a channel. The second built a queue of work with a `std::mutex` and a `std::deque`, and an outbox that assigned a new signal for each round | A `std::deque` under a `std::mutex` that is never held over a wait, and a new `Completion<>` for each round to wake the reader. About 25 lines in each program that needs it, and a known trap: a loop that waits again for a completion that is complete spins (D-55) | A class `jumper::Queue<T>` of about 30 lines of header, with a wait of the library behind it. An addition. *The cost of leaving it out:* every program with a producer and a consumer writes those 25 lines, and some get the wake wrong |
| **Missed twice.** A limit on how many tasks run at once: slots, a semaphore | A server limits by its pools and its connections. The first newcomer asked for it for outgoing calls. The second started at most four workers by hand | A counter in the component, and a refusal or a wait when it is full | A class of about 25 lines of header, or a second constructor argument of `TaskScope`. An addition. *The cost of leaving it out:* a service that fans out to another service has no ready way to hold back, and the counter by hand is easy to get wrong across a cancellation |
| A shield: cleanup that waits after a cancellation, with a time limit | After `jumper::Cancelled` no wait of that work succeeds (D-51). A shield without a limit would undo APP-03, and one with a limit needs a rule for whose time it uses | Plain cleanup in a destructor or a `catch` that rethrows. Cleanup that must wait goes to a scope of a component that stops later | One function, `jumper::finish(limit, task)`, and one field in the state of a context. It also needs a line in APP-03, so the owner decides it. No line of a user changes |
| A handle to one running task, with `cancel()` | `jumper::first(end.wait(), work())` cancels one task from outside, with one completion for each task | That form. The server of sketch 18 uses it for a client that goes away | **It can come later.** `start` can return a small class that converts to `bool` and carries the handle. `if (work_.start(...))` and `bool started = work_.start(...)` still compile, and users rebuild. Round 2 said that it must be decided before the signature. The critic corrected that. What cannot come later: `[[nodiscard]]` on `start`, which would break builds that treat warnings as errors |
| `jumper::TaskGroup`: an owner inside an awaiting function for a set of tasks that grows | Its one named user is HTTP/2, which is outside 0.1. Round 2 designed and tried it, and round 3 took it out (D-56) | A component owns such tasks with a `jumper::TaskScope`. An awaiting function uses `jumper::all` with a vector | A class. No line of a user changes. D-56 keeps the design and nine things that the testers found in it |
| `with_timeout` for plain code | A plain handler gets its limit from the server, and reads it with `time_left()`. No sketch sets one itself | `loops.wait(jumper::with_timeout(limit, task()))` for the awaiting part | One more overload that takes a callable. The cancellation then shows at the next `check()` or wait |
| A stop, start or listener function that returns a task | `TaskScope::stop` and `EventLoops::wait` cover both cases (D-50) | `void load() { prices_ = loops_.wait(load_prices()); }` | One more accepted form in `container.hpp`, as D-47 names it. A signed header |
| `.runs(&T::run)`: a scope from the container | A second way to write one thing (D-49) | A member, a start function and a stop function | One more call on the result of `add`. A signed header |
| **Missed twice.** A repeating timer that does not drift, `sleep_until`, a schedule | `sleep_for` in a loop covers the examples, as the top of the header shows. Both newcomers missed "repeat every". `@Scheduled` is a later tier in the map | `sleep_for` in a loop. The time of the work adds to each round, so a job "every minute" drifts. To hold the beat, the loop asks the clock and subtracts by hand, about 5 lines | One function beside `sleep_for`, on the same clock, about 10 lines of header. An addition. *The cost of leaving it out:* every periodic job drifts by the time of its work unless its author thinks of it |
| A task dump | The map promises one in place of a thread dump. It is an operations feature | The log line of a blocked loop, and the warning of a scope that was not stopped, name the work | A function on `jumper::EventLoops`. The task already names who awaits it: `detail::task_base::continuation` is the name that debugger scripts look for (research 03, section 6) |
| The event `jumper::LoopBlocked` | Round 1 had it, and nothing used it (D-53) | The log line with `JUMPER-ASYNC-0003` | One struct and one line in the library |
| The reason for a cancellation | "Stop", "client gone" and "time over" look the same to the work, and `DeadlineExceeded` tells the caller of a limit | Nothing | A function on `Context` |
| **Missed twice.** A function that makes a new trace, and `tracestate` | jumper-telemetry owns the header of the wire and the choice of what is sampled (D-51) | A server starter fills the three values of `Trace` itself. Background work that wants a trace of its own fills 24 random bytes by hand: the second newcomer did that with `std::random_device`, and first forgot that it can throw | `static Trace Trace::make()` in `context.hpp`, one line of header, and a field with a default for `tracestate`. An addition to a header that the owner signs. *The cost of leaving it out:* background work logs without a trace until jumper-telemetry is there, or with identifiers of uneven quality |
| More on `Identity`: roles and claims | jumper-security designs them | The subject | Functions on `Identity`, whose state is shared and hidden |
| **Missed twice.** A logger for code that is no component | D-45 gives each component its logger, and there is no global logger (P-11, TST-03). The second newcomer proposed `Logger::current()`, the logger of the application whose work this thread runs | The code takes a `jumper::Logger&` as a parameter from the component that calls it. `log.hpp` says so since round 3. The second newcomer did not find that, and built a global behind a `std::shared_mutex` | `static Logger& Logger::current()`, one line of header and a pointer in the state of a context. An addition, and D-45's question: it is a global by another name, it answers `none` outside any work, and a test with two applications must keep them apart. *The cost of leaving it out:* one more parameter on helper functions |
| The transaction and the open child tasks | Trial 5 asked: must every child task end before the commit? `all` and `first` always join, so a transaction body that uses only those has no open child at its end. A scope is for a component, not for a request | Nothing to do | jumper-tx checks it in its own job |

**Taken out of this list in round 2, because they are in the header now:** a wait for something from outside (`jumper::Completion`, D-55),
a signal between tasks (the same), `jumper::first` over tasks of different types and `jumper::all` over a mix with `Task<>` (D-56).

**Found by the testers of round 2, and left for later.** None needs a new line in a header now.

| What | Where it is recorded |
|---|---|
| A log line for work that `TaskScope::start` refused after the stop | `trials/async-stop/README.md`, "For the job that builds the library" |
| `sleep_for` with a duration that overflows before the call | The same list. The repair is a template over the duration type, which breaks no caller |
| A task that throws `jumper::Cancelled` itself, and one that swallows it in a loop | The same list |
| `JUMPER-ASYNC-0007` caught by a retry loop | The same list |
| When a time limit ends a retry, the caller gets `jumper::DeadlineExceeded`, and the last real failure is lost | Here. The newcomer's retry logs each failure. A retry helper belongs to a later module, and it can carry the last failure as a detail |
| A class for the table of completions that a C library needs | D-55. Sketch 19 has the 40 lines |
| One limit for all tasks of `jumper::all` that keeps the answers that came | Here. The header shows the form with one limit for each task. One shared limit that keeps partial answers needs a result of optional values, so it is a second function and an addition |

## How a web server stands on this

Sketch 18 in `examples/sketches/async.cpp` is that server with stand-ins for the wire, and the trial's test `server` runs it. Everything it uses is
a public name (AG-08).

- **Accept.** The server component holds one `jumper::TaskScope`. Its start function starts one task that awaits `listener.accept()` in a loop.
- **One task for each connection (CTX-04).** The accept task calls `connections_.start(serve(connection))`. That task reads request after
  request. For each one it makes a context: `jumper::Context{}.with_trace(...).with_name(route)`, and the identity after the login.
- **A connection that is kept alive, and the stop.** Between two requests the task waits for the stop or for the next request:
  `if (co_await jumper::first(stop_began_.wait(), connection->readable()) == 0) co_return;`, and then it reads. `stop_began_` is one
  `jumper::Completion<>` of the server. So a connection that only waits ends at the stop at once, and a request in flight finishes.
  `readable()` takes nothing off the connection, so no request is lost when it loses the race, and the stop is first, so it wins a tie (D-56).
- **A client that goes away (CTX-03).** `co_await jumper::first(connection->closed(), jumper::with(context, answer(...)))`. Whichever ends first
  wins, and the other is cancelled. `first` gives the place of the winner, so the task knows whether to go on. A handler that waits ends at
  once. A handler inside a blocking call ends when the call returns.
- **A time limit (CTX-05).** `co_await jumper::with_timeout(limit, handler)`. The handler and every call below it read `time_left()`. The server
  catches `jumper::DeadlineExceeded` and answers 503 or 504.
- **A plain handler (D-30).** `co_await jumper::plain_handler([&] { return handler(request); })` runs it on a thread of the plain pool, under the
  request's context. A full pool throws `JUMPER-ASYNC-0006`, and the server answers 503.
- **A table of handlers.** A `std::function<jumper::Task<Reply>(Request)>` holds an awaiting handler, and a plain lambda with captures may pass
  a task on. With the Clang marks of round 1 neither compiled (D-48). Sketch 21.
- **The stop (APP-02, APP-03).** The stop function takes its time, and names its limit: `.on_stop(&Server::stop, std::chrono::seconds{5})`. It
  closes the listener, so the accept task ends. It completes `stop_began_`. Then `connections_.stop(limit - reserve)` lets the requests in flight
  finish, cuts off the rest, and waits for them. The server is in `Phase::serving`, so it stops first, and the pools and the event loops are
  still there.
- **The child tasks of a request (CTX-04).** A handler starts children with `jumper::all` and `jumper::first`. Both join. So the request's task
  ends after its children, and the scope ends after the request's task.
- **Many requests on one connection: HTTP/2.** Not in 0.1. The owner for it, `jumper::TaskGroup`, was designed and taken out again (D-56).
- **A callback of a driver (sketches 19 and 20).** A client with callbacks hands its reply to a `jumper::Completion<Reply>`, from its own
  thread. The callback holds a copy, so it may come after the request is gone. A C library that may call twice or never gets a number.

## What stage 2 must take from this

Stage 2 is jumper-net, jumper-json, jumper-http and jumper-web. These are rules for their headers, and each follows from a line of stage 1.

- **jumper-net: a wait either takes nothing, or it is safe to cancel.** `readable()`, `closed()` and a wait for a connection to accept take
  nothing, so they may stand in `jumper::first`. `read()`, `write()` and `accept()` take or give something. When a time limit or a stop cuts
  one off, what it took stays in the object and the next call goes on from there. A `write` that was cut off says how far it came, or the
  connection is closed (D-56).
- **jumper-net: `readable()` ends whenever `read()` would not wait for the first byte.** That is new bytes, bytes that an earlier `read()`
  left in the buffer of the object, and the end of the connection. `read()` gives "closed" as a value and not as a failure. A `readable()`
  that asks only the socket hangs on a second request that came with the first. A `read()` that has half a request holds the stop for the
  whole grace, so it needs a limit of its own. The critic of round 3 ran sketch 18 without the first two points: the connection hung, or
  every normal close logged an error. The buffer point and the half-request point are by reasoning, and nobody ran them.
- **jumper-net: `closed()` ends when the client is gone, and that includes the end of what it sends.** Corrected in stage 2 (D-64). This
  point said that a client that only closes its sending half still waits for its answer, and that `closed()` must not end there. But
  CTX-03 says that a client disconnect cancels the request's tasks, an ordinary close gives the same signal as a closed sending half, and
  a contract binds where this proposal does not. So `closed()` ends at a reset, at a failed write, and at the end of what the client
  sends, when the server has read up to it. `first(closed(), answer())` then drops the request of a client that closes its sending half
  first. That is the cost, and the owner accepted it on 2026-12-29 (D-64).
- **jumper-net: every wait ends with `jumper::Cancelled` when its work is asked to end,** at once. A wait in the kernel that cannot be
  taken back is the net library's to hide: the task goes on, and the result of the late operation is dropped or kept in the object.
- **jumper-net: its waits derive from the library's own waits,** and return `jumper::Task`. Nothing else can be awaited in an awaiting
  function, by the rule of `await_transform`. Today the door is `detail::own_wait`. Whether jumper-net may use a detail name of another
  module, or gets a public one, is a line for the header of stage 2, and the owner signs it.
- **jumper-http: one task for each connection, in one `jumper::TaskScope` of the server component.** A scope frees a task when it ends,
  so the scope may live as long as the server. The limit on connections is the server's own counter.
- **jumper-http: the drain.** One `jumper::Completion<>` of the server, completed first in the stop function. Each connection races it,
  listed first, against `readable()`. The last answer of a connection in a drain says that the connection closes.
- **jumper-http: catch in the task of each request.** A handler that throws ends its request with 500, and not its connection.
  `jumper::DeadlineExceeded` becomes 503 or 504, and `JUMPER-ASYNC-0006` becomes 503. `jumper::Cancelled` passes.
- **jumper-web: a route table holds `std::function<jumper::Task<Reply>(Request)>`.** No compiler checks what such a function captures
  (D-48). The web header must say that a handler is a member function of a component, or a lambda that captures nothing.
- **jumper-web: a plain handler runs through `jumper::plain_handler`,** inside a small awaiting function, because a call for a pool is no
  task. The limit of a request is `jumper::with_timeout` around that function. Around a plain handler the limit is no promise about time:
  the handler reads `time_left()` and gives up itself.
- **jumper-web: the context of a request** is `jumper::Context{}.with_trace(...).with_name(route)`, and the identity after the login,
  through `jumper::with`. A `catch` that logs must stand inside that `with`, or its line has no trace.
- **jumper-json has nothing to take.** It is plain code. A large body that is parsed on an event loop holds that loop up, and the log line
  of CTX-06 names it. Whether parsing moves to the blocking pool above a size is stage 2's choice.

**What this does not show.** The wire is a pretence: `accept` and `closed` poll a flag every millisecond in the trial, and the sketches only
declare them. Real sockets, back-pressure, flow control, HTTP parsing, the order of writes on one connection and the limit on connections are
stage 2. The cost of one task and one context for each request is not measured here.

- **The cost if we are wrong.** A row above that turns out to be needed in stage 2 is an addition to a header that the owner has signed by then,
  and needs a second signature.
- **What would reopen it.** A sketch of stage 2 that cannot be written with the public names of stage 1.
- **Where it shows:** sketches 18 to 21 in `examples/sketches/async.cpp`, and the tests `server`, `drain`, `children` and `completion` in
  `trials/async-stop/tests/works.cpp`.
