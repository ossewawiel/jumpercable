# D-49. Who owns work that nobody awaits?

Proposed 2026-12-28 by the designer of issue #14, stage 1. Changed in round 2 the same day: see the last section. Closed in part on 2026-12-28: only the points
directly under the owner's answer. The rest is still a proposal, and only the owner closes it.

**The owner's answer, 2026-12-28:** "Yes to all" (yes to the seven questions that came with pull request #50, and the signature).

- A scope that is destroyed while its tasks still run logs a warning and waits for them. The owner knows the cost: when somebody forgets the stop
  function and a task never ends, the program hangs until something ends it from outside.

The rest of this record is the proposal. Only the points above are decided.

- **The proposal.** Every task has an owner that outlives it (P-07, CTX-04). There are two owners and no third:
  1. **The function that awaits it.** `co_await task()`, `jumper::all(a(), b())` and `jumper::first(a(), b())` return only after every task that
     they started has ended. So those tasks may use what the awaiting function owns. An owner for a set of tasks that grows, a
     `jumper::TaskGroup`, was designed in round 2 and is not in 0.1 (D-56).
  2. **A `jumper::TaskScope`.** A component that has work of its own holds a scope as a member and calls `scope.start(task)`. No task outlives its scope.
     A scope belongs to plain code. Its destructor blocks its thread until the tasks have ended, so on an event loop it would wait for a task
     that this very loop must run. The constructor therefore throws `JUMPER-ASYNC-0001` on an event loop and `JUMPER-ASYNC-0002` inside
     `jumper::blocking`. Round 1 let an awaiting function hold a scope as a local, and the program hung.
- **There is no detached work.** `jumper::EventLoops` has no `execute` and no `submit`. Both names exist only as a sentence that points to the scope
  (AG-07): "jumper: work that nobody owns does not exist here. Give the class a jumper::TaskScope, and call scope.start(task)".
- **`jumper::EventLoops` is the component behind it all.** The async starter adds it. A class takes a `jumper::EventLoops&` for two things: to build its
  scope, and to call an awaiting function from plain code with `loops.wait(task)`. That one call is the only door from plain code (D-30).
- **A scope is a member, declared last.** `Restocker(Store& store, jumper::EventLoops& loops) : store_(store), work_(loops) {}`. Its destructor ends
  the tasks, and members are destroyed in reverse order. So the tasks have ended before the members that they use are gone.
  - *Why not a scope from the container*, such as `.runs(&Restocker::run)`? It would save three lines in the common case. It would also be a
    second way to start work (AG-02), and the container would have to learn about tasks, which D-47 kept out of the foundation. It can be added
    later without changing a line of a user. It is an open question below.
  - *Why not a scope with a body*, as trial 4 had (`co_await jumper::scope([&](Scope& s) { ... })`)? Trial 4 named the trap itself: a child that
    uses a local of the body. `jumper::all(a(), b())` is the safe form for "these together", and it needs no lambda. A component's scope covers
    the rest. So stage 1 has no third form.
- **A task of a scope starts with an empty context.** Nobody asks, no trace, no time limit. Its cancellation is the scope's.
  - *The reason:* the work belongs to the component and not to the request that happened to call `start`. A task that kept the caller's time limit
    would be cut off when that request ends. A task that kept the caller's cancellation would die with a client that went away.
  - To keep who asked and the trace, the caller says so: `scope.start(jumper::with(jumper::Context::current(), task()))`. `with` takes the
    identity, the trace and the name, and never the time limit or the cancellation (D-51).
- **A task of a scope that fails is logged, and the others go on.** Nobody awaits it, so nobody can catch. The log line is an error with
  `JUMPER-ASYNC-0004`, the text of the exception (`said`) and the name of the work (`work`). A cancellation is not logged.
- **No failure is lost, and no result (round 2).** Three rules hold for `all`, `first` and `with_timeout`:
  1. *A wait that has its result gives it.* When every task of `all` gave its result, `all` gives the results, also when the work was asked to
     end meanwhile. Round 1 threw `Cancelled` there, and the result of a call that had charged a card was gone. The next wait throws.
  2. *A failure beats a cancellation.* When a task fails after the work was asked to end, the wait throws that failure and not `Cancelled`.
  3. *A failure that is not thrown is logged,* with `JUMPER-ASYNC-0004`: the second failure in `all`, and the failure of a task that lost in
     `first`. Round 1 dropped both without a word.
- **`TaskScope::start` says whether the task started.** It returns `false` when `stop` has asked the tasks to end, or the scope is being destroyed.
  The task is then destroyed without a step. Round 1 ran such a task up to its first wait, so code ran after `stop` had returned.
  During the grace step of `stop` the scope still starts tasks, and waits for them (D-50).
- **A scope keeps nothing of a task that has ended.** The task is destroyed at its end, with what it held. So a scope may start tasks for
  as long as the program runs: one for each connection of a server. The header promises it, the test `scope_rules` starts 100 tasks that
  hold one shared value and sees it free again while the scope lives, and the fault `scope-keeps-an-ended-task` is caught by it.
  - *The rule for what a scope is given.* The task runs after `start` has returned, and maybe long after. So it gets values, or what the
    component owns. The header says it at `start`. A call of `jumper::blocking` is refused by the compiler (D-48). A function in place of a
    task is refused with: "jumper: a scope starts a task, not a function that makes one. Call the awaiting function: scope.start(run())".
- **`jumper::all` ends on the first failure.** The other tasks are asked to end, `all` waits for them, and then it throws that first failure.
  A cancellation that a sibling answers with is not the failure.
- **`jumper::first` ends with the first task that ends, and says who won.** The others are asked to end, and `first` waits for them. This is
  how a client that goes away cancels its request: `co_await jumper::first(connection.closed(), answer(request))` (CTX-03). D-56 has the three
  forms of its result.
- **The event loops end when `jumper::EventLoops` is destroyed, and not in a stop function.** *The trial found this.* The first engine of trial 6 ended
  its loops in a stop function. All stop functions run before any component is destroyed (D-43). So a component without a stop function was
  destroyed after the loops had gone, and the destructor of its scope waited for a task that no loop could run: the stop hung. `jumper::EventLoops` is
  destroyed after every component that needs it, so its destructor is the right place. `tests/faults.sh` plants the old behaviour again, and the
  test `children` hangs.

**What the trial shows** (`trials/async-stop/`, 2026-12-28): the tests `children`, `stop_while_awaiting` and `server`.

- **The cost if we are wrong.**
  - Three lines for each component with background work: a member, a start function and a stop function. An agent that forgets the stop function
    still gets a correct program: the destructor ends the tasks, and a warning with `JUMPER-ASYNC-0005` names the fix.
  - The destructor of a scope waits without a time limit. A task that does not end, in a component without a stop function, hangs the stop for
    good, where a stop function would be reported after its limit (D-50). *The other choice* is to end the program there, as `std::thread` does.
    It was not taken, because the warning already points at the fix, and a hang in a test is easier to read than a crash in production. It is a
    question that the owner has answered: see the top.
  - A scope as the last member is a rule that the compiler does not check. A scope that is declared first is destroyed last, and its tasks can
    then use dead members. The header says it in the first sentence about `TaskScope`, and each example shows it.
- **What would reopen it.** A sketch of jobs #15 to #18 that needs work to outlive the function that started it, without a component to own it.
  A measured cost of the three lines in the readability test of AG-03.
- **A question that is still open.** May the container offer `.runs(&T::run)` later, as a short form for "one task for the life of the component"?
  *Recommended:* not in 0.1. *The cost of waiting:* three lines in each such component. *The cost of adding it now:* a second way to write one thing,
  and a change to a signed header that D-47 does not name.
- **Decided: a scope that is destroyed while its tasks still run waits, with the warning.** *The cost if we are wrong:* a program that hangs at
  its stop until the platform kills it, which Kubernetes does after its own grace period.
- **Rows for the map:** `@Async`, `TaskExecutor.execute` and `submit`, and the wait for running tasks at shutdown. They are in section 7 of
  `01-spring-map.md`.
- **Where it shows:** `libs/async/include/jumper/async/async.hpp`, `examples/do-work-in-the-background.cpp`, sketches 1, 3 to 5 and 16 in
  `examples/sketches/async.cpp`, `examples/wrong/loops_execute.cpp`, `examples/wrong/scope_task_with_a_value.cpp`,
  `examples/wrong/scope_start_with_a_function.cpp`, and the trial's tests `refusals`, `scope_rules` and `failures`.

## What round 2 changed here

| Finding | What changed | What proves it |
|---|---|---|
| M1: a scope as a local of an awaiting function hung the program | The constructor refuses it, with 0001 and 0002 | Test `refusals`, fault `scope-on-a-loop` |
| S2: a second failure in `all`, and a failure of the loser of `first`, were dropped | Logged with 0004 | Test `failures`, fault `other-failure-is-silent` |
| S2: a result or a failure that came after a cancellation was replaced by `Cancelled` | The three rules above | Test `failures`, fault `cancellation-hides-a-failure` |
| S12: the warning for a scope that nobody stopped named nothing | It has `tasks` and `work` | Test `scope_rules`, fault `unstopped-scope-names-nothing` |
| The newcomer: a task that is started after the stop ran its first step | `start` returns false, and the task runs no step | Test `scope_rules`, fault `start-after-the-stop` |
| The newcomer: `scope.start(lambda)` had no sentence | It has one | `examples/wrong/scope_start_with_a_function.cpp` |
