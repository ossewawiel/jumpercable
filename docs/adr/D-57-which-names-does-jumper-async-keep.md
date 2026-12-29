# D-57. Which names does jumper-async keep?

Proposed 2026-12-28 by the designer of issue #14, stage 1, round 2. Changed in round 3 the same day: `TaskScope` and `Completion` are in
the code. A name cannot change after the signature. Closed in part on 2026-12-28: only the points
directly under the owner's answer. The rest is still a proposal, and only the owner closes it.

**The owner's answer, 2026-12-28:** "Yes to all" (yes to the seven questions that came with pull request #50, and the signature).

- The names are `EventLoops`, `TaskScope`, `Completion` and `plain_handler`.

The rest of this record is the proposal. Only the points above are decided.

A critic and a newcomer used the header of round 1 without help. Both wrote `Task` where they meant `Tasks`, and both took `jumper::plain`
for a kind of `jumper::blocking`. One did not know what `first` gives. A second newcomer used the header of round 2, and listed seven names
that it mixed up. The table has a row for each.

| Round 1 | Now | The reason | What it costs |
|---|---|---|---|
| `jumper::Tasks` | **`jumper::EventLoops`** (changed) | One letter from `jumper::Task`, and it held no tasks. The new name says what the component is: the event loops of the application. `loops.wait(task)` reads as it works: the loops run the task, and this thread waits | It also holds the two pools, and the name does not say so. `Runtime` says nothing. `Executor` is Spring's name for something with `execute`, which this component refuses (D-28) |
| `jumper::plain` | **`jumper::plain_handler`** (changed) | It looked like a second `blocking`. The new name says what it runs and who needs it: a plain handler, in a server starter | Longer. An application never writes it |
| `jumper::blocking` | Kept | "Blocking" is the word that the field uses for this: Tokio's `spawn_blocking`, the "blocking call" of Reactor's documentation. `co_await jumper::blocking([&] { ... })` says what the code inside does | It names the code and not the pool |
| `jumper::Task` | Kept | The word of C++ for a coroutine that is awaited, and of C# and Python | None found |
| `jumper::first` | Kept | It pairs with `jumper::all`. Reactor names the same behaviour `firstWithSignal`. `race` is JavaScript's word for it, and it is also the word for a fault, which reads badly in a report. `any` means "the first that succeeds" in JavaScript, which is another behaviour. The result now says who won, and the comment begins with "until the first of them ends" | One tester had to read the comment |
| `jumper::all` | Kept | The critic noted that it is one capital away from `jumper::All<T>`, the constructor parameter for "every component that gives a T" (signed, in `container.hpp`). The two never stand in the same place: one is a type in a constructor, and the other a call after `co_await`. The compiler refuses each in the place of the other. `when_all` is the word of C++ papers, and `gather` Python's. Neither pairs with `first` | A reader meets two things with one word. An agent that writes the wrong one gets a compile error, and not a wrong program |
| `TaskScope::stop(grace)` and `.on_stop(function, limit)` | Kept | Both newcomers mixed up the two times. The second one found that the example with `limit - 500ms` made it clear. They differ on purpose: `limit` is the longest that the function may take, and `grace` is the part of it that the tasks get to finish by themselves. The header shows the subtraction where both meet | A rule to learn |
| `Context::check()` and `Application::check()` | Kept | Unrelated things with one verb. `Application::check` is signed. `Context::check()` could be `throw_if_cancelled()`, which is longer and says it. The designer keeps `check`: it reads well in a loop, and the two classes never meet in one function | The longer name says more. The owner signed the header with `check` |
| `jumper::Scope` | **`jumper::TaskScope`** (changed in round 3) | In Spring, "scope" is how long a component lives: singleton, request, session. The map has three rows with that meaning. A Spring name is a promise of the same behaviour (D-28), and a user of Spring reads `jumper::Scope` as that. `TaskScope` says what it owns. Java's `StructuredTaskScope` is the same idea under nearly the same name. The critic agreed. The second newcomer could not tell from `Scope` and `TaskGroup` which one belongs to a component: with the group gone from 0.1 (D-56), one owner is left | One sentence of a `static_assert` in `container.hpp` names it. That line came in commit `ceed142`, which the owner had not signed then, so no signed line changed |
| `jumper::Arrival`, `give` | **`jumper::Completion`, `complete`** (changed in round 3) | The table below weighs four names | |
| `jumper::with`, `jumper::with_timeout`, `Context::with_name` | Kept | The second newcomer noted that `with_timeout` and `jumper::with` run work, and `with_name` only returns a changed copy. The three `with_` functions of `Context` are members and return a `Context`. The two free functions take a task or a lambda. `with_timeout` is Kotlin's and Trio's word | A reader meets `with` in two roles. The types keep them apart: neither compiles in the place of the other |
| `jumper::first` | Kept, see above | The second newcomer first read it as "the first success". The comment now begins: "until the first of them ends, with a result or with a failure" | One reading of the comment |
| `jumper::plain_handler` | Kept | The second newcomer took it for a kind of handler to register. It runs one call of a plain handler on the plain pool, and its comment now says "It registers nothing" in the first lines. `run_plain_handler` says that, and is longer. Only the author of a server writes it | `run_plain_handler` says more. The owner chose `plain_handler` |
| `jumper::Cancelled` and `jumper::DeadlineExceeded` | Kept | The difference between inside and outside a limit took the second newcomer two readings. It found the comment correct. The two names are the field's: gRPC and Go use both words with these meanings | A rule to learn, stated at `with_timeout` |

**The name of the one value that comes once.** The second newcomer took `Arrival` for something of the network: a connection or an item of
a queue that arrives. It looked for "promise", "completion" or "event" first.

| Name | For it | Against it |
|---|---|---|
| `Arrival`, `give`, `wait` | No other meaning in C++ or in Spring. It reads with both verbs | A fresh reader thinks of the network, in a module that sits under a network library. Nobody searches for it |
| `Promise`, `set`, `wait` | The best-known word: `std::promise`, the promise of JavaScript | It is the coroutine's own word: every task has a `promise_type`, and `Task::promise()` is in this header. `std::promise` has a failure half, `set_exception`, and ours carries no failure (D-55). In JavaScript a promise is awaited directly and is made by the call. Three promises of behaviour that we would not keep |
| `Event`, `set`, `wait` | The word of Python's `asyncio.Event` and of Windows | `jumper::Events` is in jumper-app: what the application publishes (D-44). Two things named event in one program. An `asyncio.Event` can be cleared, and ours cannot be reset. It also carries no value in any library that has it |
| **`Completion`, `complete`, `wait`** | One of the three words that the newcomer searched for. Java's `CompletableFuture.complete(value)` has our rule exactly: the first call counts and returns true, a later call returns false, and many may read the value. .NET has `TaskCompletionSource`. The verb says what the caller does: it completes the wait of somebody else | `Completion<>` as a signal reads a little off: "the stop began" is no completion of anything. The member's name carries the meaning there: `stop_began_.complete()`. It is longer than `Arrival` by three letters |

The designer chose `Completion`. `Signal` and `Latch` were ruled out in round 2: a Unix signal and a Qt signal, and a `std::latch` counts.

- **The cost if we are wrong.** A name that misleads is paid in every program, and after the signature it stays. A rename before the
  signature costs one replacement.
- **What would reopen it.** Nothing after the signature. Before it: a second test with fresh agents that mix up two names again.
- **Where it shows:** `libs/async/include/jumper/async/async.hpp`, every example and sketch of the module.
