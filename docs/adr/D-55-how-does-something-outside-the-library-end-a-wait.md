# D-55. How does something outside the library end a wait?

Proposed 2026-12-28 by the designer of issue #14, stage 1, round 2. Changed in round 3 the same day: the name, the copy, the recipe for a
C library and the promise about memory. Not closed: only the owner closes a decision.

Round 1 let a task wait for time, for a pool and for another task. The critic showed what that leaves out: the callback of a C library, a
thread of the user's own, a loop of sockets, and one task that tells another. Nothing outside the library could end a wait, so the pretend
server polled a flag every millisecond.

- **The proposal: `jumper::Completion<T = void>`, one value that comes once.** `complete(value)` hands it over, from any thread. `wait()`
  returns a `jumper::Task<T>` that ends with the value. `jumper::Completion<>` carries nothing: it is a signal. Round 2 called it
  `jumper::Arrival` with `give`. D-57 weighs the names.

      jumper::Task<Reply> fetch(Client* client, std::string url) {
          jumper::Completion<Reply> reply;
          client->get(url, [reply](Reply got) { reply.complete(std::move(got)); });
          co_return co_await reply.wait();
      }

- **It is a handle, and its copies share one value.** The value lives as long as any copy and any wait.
  - *The reason is the late callback.* The other form is an object in the frame of the task, which the callback points at. A callback that
    comes after a cancellation then writes into a frame that is gone. To prevent that, the task would have to take its callback back before it
    ends, and wait until the library promises that it will not run any more. Few C libraries can promise that from another thread, and after
    a cancellation the task cannot wait (D-51). With a shared value the callback owns a copy. It completes what nobody awaits, and the value
    goes when the last copy goes.
  - *What it costs:* a reference count, and an allocation for each completion. The header as written makes two: the shared value, and the
    library's part behind a pointer. A real library can fold them into one, behind the same public lines.
  - *Who may destroy it, and when:* any copy, at any time, on any thread. The task may end first, the scope, or the whole application.
    `complete` is safe after the application is gone, and the header says so: the trial completes one after its application is destroyed.
  - *A move is a copy (round 3).* The class declares its copy operations and no move. In round 2 a handle that was moved into a callback
    left an empty handle behind, and the next `wait` on it crashed (the critic, N2). Moving a handle into a callback is a habit, so the
    handle that is left must work. *The cost:* a move counts a reference up and down. *What was not chosen:* a moved-from handle that throws.
    It would be one more state to explain.
  - *Which threads (round 3).* Many threads may call `complete` and `wait` on one handle at the same time: both only read the handle.
    Assigning to a handle or destroying it is for one thread, like a `std::shared_ptr`. Round 2 said "one handle is used by one thread at a
    time", which forbade the header's own example of one signal for many connections (the critic, N4).
- **A C library that takes a `void*` (round 3).** Round 2 gave one recipe: `new jumper::Completion<T>(completion)`, deleted in the callback.
  The newcomer showed that it is right only when the library calls back exactly once. Twice is a double delete, and never is a leak.
  - *The header now says both.* Exactly once: the recipe. Twice or never: give the library a number, and keep the completions under their
    numbers in a table that lives as long as the library can call. The callback completes and erases what it finds, and so does the code
    that gives up. A second call finds nothing. Sketch 19 shows it in 40 lines, with a table that is never destroyed.
  - *Why no class for the table.* It is one map and one lock, and its lifetime is the foreign library's, which this module cannot know.
    Stage 2 may find that every driver writes the same 40 lines. Then it is an addition (D-54).
- **It carries a value.** Most callbacks hand something over: a reply, a status, a number of bytes. Without a value the user needs a shared
  variable beside the signal, and a lock for it, because `complete` comes from any thread.
- **It carries no failure.** A callback of another library reports a status and throws nothing, and `jumper::Result<T>` holds a status. A
  second function `fail` would be a second thing to forget, and with many waits one exception object would be thrown in several tasks at the
  same time. Adding `fail` later is one function (D-54).
- **What happens when.**

  | The event | What happens | Why |
  |---|---|---|
  | It comes before the wait | The completion stays complete. A wait that begins later ends at once | A callback that is faster than the `co_await` is the common race of such a type. Nothing is lost |
  | It comes after a cancellation | The wait has ended with `jumper::Cancelled`, at once and without the library. The late `complete` only keeps the value | The stop does not depend on a foreign library. To make that library give up, the task catches `jumper::Cancelled`, tells it, and rethrows (sketch 20) |
  | It comes in the same moment as a cancellation | The wait gives the value | A wait that has its result gives it (D-49). Round 3 has a test and a fault for it |
  | It comes twice | The first `complete` counts and returns `true`. A later one changes nothing and returns `false` | A value that changed under a task that already read it would be a race |
  | Storing the value throws | `complete` throws that, nothing is completed, and the next `complete` counts | The caller still holds the value. Round 3 has a test and a fault for it |
  | It never comes | The wait ends when its work is asked to end, and not before. `jumper::with_timeout` gives it a limit | The library cannot know that a callback is lost |
  | It comes from a thread of the user | `complete` is safe from any thread. The task that waits goes on on its own event loop and under its own context, never inside `complete` | CTX-01. `complete` runs no code of the task, so it cannot deadlock on a lock of its caller, and the caller's identity does not leak into the task |
  | Many tasks wait | Each gets the value, as a copy | One signal ends many waits: the stop of a server tells every idle connection (D-56) |

- **It comes once, and it cannot be reset.** The newcomer reused one signal as a repeating event: after the first `complete` the loop never
  waited again, and used up a processor. "It stays complete" read as a feature. The header now says under "Once": for the next event, make a
  new Completion, and a loop that waits again for one that is complete spins. A stream of values is a queue, which is left out (D-54).
- **A wait that has ended leaves nothing behind (round 3).** A server has one signal for its stop, and it lives as long as the server. Every
  request awaits it beside its work, and nearly every such wait ends because the work won. The critic planted "an ended wait stays in the
  completion", and no test saw it: a leak that grows with every request. The header promises it now. The test `completion` runs 100 waits
  that lose against one signal, and then reads from the engine that no wait is held. The fault `ended-wait-is-kept` is caught by it.
- **The value must be copyable.** That follows from "each wait gets the value". `jumper::Completion<std::unique_ptr<X>>` fails with: "jumper:
  every wait of a jumper::Completion gets the value, so the value is copied. Hold a std::shared_ptr for a value that cannot be copied".
  - *The other choice:* one wait only, and the value is moved out. It would serve the callback case with one copy less, and it would not
    serve the signal for many tasks, which then needs a second type. One type for both was preferred.

**What the trial shows** (`trials/async-stop/`, test `completion`): a value that comes before the wait, and twice. A signal from a thread of
the test under the identity bob, for a task of ann: the task goes on on its own loop as ann. One signal for five tasks. A handle that was
moved from. A value whose move throws. A value beside a cancellation. 100 waits that lose, and nothing held. A wait that never ends, under a
time limit. A wait that a stop ends, a `complete` after the application is destroyed, and a second application whose wait gets that value.
`tests/faults.sh` plants: a completion that is forgotten when it comes before the wait, a second `complete` that counts, a cancellation that
does not end the wait, a `complete` that wakes only one task, a `complete` that runs the waiting task on its own thread, an ended wait that
is kept, a value that is lost to a cancellation, a completion that counts before its value is stored, and a handle that is empty after a move.

- **The cost if we are wrong.**
  - A copy of the value for each wait. A big reply is held in a `std::shared_ptr`.
  - `Completion` is the first thing in the header that another thread may call. The engine takes a lock for each `complete` and each wait.
    A real library must keep that path short.
  - A user can build a wait that never ends, and only a stop or a limit ends it. The header says so under "Never".
  - A user who follows the recipe for "exactly once" with a library that calls twice gets a double delete. The header names the case.
- **What would reopen it.** A driver of jobs #15 to #18 that needs a stream of values, or a failure with an exception, in its first sketch. A
  measured cost of the allocation in a hot path.
- **Rows for the map:** none in stage 1. Spring MVC's `DeferredResult` is the nearest thing, and it belongs to the rows of jumper-web.
- **Where it shows:** `libs/async/include/jumper/async/async.hpp`, sketches 18 to 20 in `examples/sketches/async.cpp`,
  `examples/wrong/completion_of_a_value_that_cannot_be_copied.cpp`, the tests `completion` and `drain`.
