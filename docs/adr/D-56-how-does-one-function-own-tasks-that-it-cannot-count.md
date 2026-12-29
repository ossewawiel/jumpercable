# D-56. How does one awaiting function own tasks that it cannot count, and who won?

Proposed 2026-12-28 by the designer of issue #14, stage 1, round 2. Changed in round 3 the same day: the group is not in 0.1. Closed in part on
2026-12-28: only the points directly under the owner's answer. The rest is still a proposal, and only the owner closes it.

**The owner's answer, 2026-12-28:** "Yes to all" (yes to the seven questions that came with pull request #50, and the signature).

- `jumper::TaskGroup` waits until after 0.1.
- When several tasks of `jumper::first` could win, the first in the list wins a tie, as the header says it. The result of a loser is thrown away.

The rest of this record is the proposal. Only the points above are decided.

Round 2 answered four needs of a web server with two additions: a `jumper::first` that says who won, and a `jumper::TaskGroup` for the
requests of one HTTP/2 connection. Round 3 keeps the first and takes the second out.

## Not in 0.1: `jumper::TaskGroup`

- **Decided: 0.1 has no owner for a set of tasks that grows inside an awaiting function.**
  - *The reason.* Its one named user is HTTP/2, and `docs/releases/0.1/programme.md` puts the HTTP/2 half of WEB-08 outside 0.1: "No proof
    needs them yet". A class that no proof uses is a guess with a signature.
  - *It is a pure addition later.* A new class in the header. No line of a user changes, and no signed line changes.
  - *What it removes now.* About 45 lines of header, one test, three planted faults, sketch 19, and two faults that the testers found: a
    second `join` that cancelled the group without a word, and a group that runs nothing when `join` is forgotten.
- **What a user does in 0.1.** A component owns tasks that it cannot count with a `jumper::TaskScope`: one task for each connection. An
  awaiting function owns a set that it knows when it starts: `jumper::all(std::vector<jumper::Task<>>)`. HTTP/1.1 needs no more: one
  connection has one request at a time.
- **The design of round 2, in short,** so that nobody starts from zero. The whole of it is in commit `f585b70`: the class in `async.hpp`,
  `grow_wait` in the trial's engine, the test `task_group`, and sketch 19.

      jumper::Task<> serve(Connection* connection) {
          jumper::TaskGroup streams;                    // a local of an awaiting function
          streams.start(read(connection, &streams));   // `read` calls streams->start(answer(...)) for each request
          co_await streams.join();                      // every task has ended here
      }

  - `bool start(Task<>)`, `void cancel()`, `Task<> join()`. Only tasks that give nothing.
  - Before `join`, `start` only keeps the task: the owner waits in `join`, and a task needs an owner that waits.
  - The tasks run on the event loop of the awaiting function, under its context, one step at a time. So they share the state of the
    connection without a lock. It is not safe from another thread.
  - A failure cancels the others, and `join` throws it, like `jumper::all`. `cancel()` is no failure: `join` returns normally.
  - After the end, `start` returns false, and the task runs no step.
  - *Why not a scope there.* A scope ends its tasks in its destructor, by blocking its thread. On an event loop that is the thread which the
    tasks need. So the constructor of `jumper::TaskScope` refuses on a loop (D-49).
- **What we learned. Each point needs an answer on the day it returns.**

  | What happened | Who found it | What to decide |
  |---|---|---|
  | A second `join`, from a task of the group, cancelled the whole group. `join` returned without a failure, and the work was never done | The critic, N1, ran | Refuse it with `JUMPER-ASYNC-0007`. The critic tried that in one line of the engine |
  | A group that is never joined runs nothing. `start` returned true, and nothing was logged | The newcomer, mistake 8, and the designer's own doubt | The destructor logs tasks that never ran. Or the group starts its tasks at once, and exists only inside one awaited call, so that it cannot be left unjoined |
  | Waiting for a task of the group before `join` hangs: `g.start(gives(ready)); co_await ready.wait(); co_await g.join();` | The critic, ran | The same choice. A lazy start is the cause of both |
  | One task cannot end alone, and cannot fail alone. The newcomer kept one signal for each request in a map, raced it against the work, and caught everything in each request | The newcomer, program 8 | A start that takes a signal and logs a failure: `bool start_alone(Task<> task, Completion<> end)` was the newcomer's proposal |
  | Does a group free a task when it ends, or at `join`? The header did not say. The critic's fault "ended frames are kept until the group ends" stayed green | Both | Promise it as `jumper::TaskScope` does now, with a test and a named fault. A connection with a million requests depends on it |
  | Four faults that no test saw: a group loses the identity and the name of its owner, a second failure is silent, a group starts a task after `cancel` and before `join` returned, and a context kept from a group lives on | The critic, section 5 | A test and a named fault for each, before the class is signed |
  | A reset for a request that had ended made a new entry in the table of open requests, so the drain waited out its whole grace | The critic, sketch 19 line 352, read | The sketch was easy to get wrong. A handle to one task of the group would remove the table |
  | Nothing orders the writes of many tasks on one connection. The newcomer built an outbox, and assigned a new signal for each round | The newcomer, program 8 | The group needs a queue beside it (D-54), or jumper-net orders the writes |
  | `TaskGroup::start(lambda)` gave the compiler's "no matching function", and not a sentence of ours | The critic | The refusing overload that `TaskScope::start` has |

## In 0.1: `jumper::first` says who won

- **`jumper::first` gives one of three things.**
  - Tasks that all give nothing: the place of the winner, a `std::size_t` from 0.
  - Tasks that all give the same type: the value of the winner. That is the request that is sent to two servers.
  - Any other mix: a `std::variant` with one place for each task, and `std::monostate` for a task that gives nothing. `index()` is the winner.
  - *Why three and not always a variant.* The first two are the common uses, and a variant there costs a `std::get` in every line. *The cost:*
    three rules, and a result type that follows from the types of the tasks. With two tasks of one type nobody learns who won. This cannot
    change after the signature.
  - The winner's failure is thrown. A failure of a loser is logged (D-49).
- **`jumper::all` takes a mix too.** A task that gives nothing has a `std::monostate` in its place of the tuple.
- **Who wins when several could (round 3).** The newcomer asked, and the header did not say.
  - *The rule.* The tasks start in the order of the list, one after the other. A task that awaits nothing, or only a `jumper::Completion`
    that is complete, ends before the next one starts. So of such tasks the first in the list wins, and the tasks after it never start.
    In every other case the task that ends first wins. A task that awaits many others in a row takes turns with the rest of the list, also
    when none of them waits. "Put first what should win a tie."
  - *Narrowed after the review of round 3.* The rule first said "a task that can end without waiting". The critic ran a task that awaits
    31 tasks that never wait, listed first: it lost, because the loop lets a long chain take its turn in the queue, as the rules of the
    header ask. It also said "the one whose wait ends first wins": a task that sleeps 1 ms and then 300 ms lost to one that sleeps 40 ms.
  - *Why this rule and not "any of them".* The engine already works so: it starts the tasks on one event loop, in order. A promise costs
    nothing, and it lets a user decide a tie by the order of the list. A real library must keep the order, which rules out starting the
    tasks of `first` on several threads at once. `first` never did that: the tasks share what the awaiting function owns.
- **What becomes of a loser's value (round 3).** A loser usually ends with `jumper::Cancelled`. A loser that already had its result ends
  with it, and that value is destroyed without a log line: it is no failure. That happens with a call inside `jumper::blocking` that nothing
  can interrupt, and with a wait whose result came in the same moment as the cancellation.
  - *So a task that takes something must not lose.* A read takes bytes off a connection, an accept takes a connection, a pop takes an
    item. If such a task loses with its result, what it took is gone. The example of round 2, `first(connection->read(), draining_.wait())`,
    could lose a request that was just read. The newcomer saw it and wrote a `readable()` that takes nothing.
  - *The form now:* race a task that only says that something is there, and take it after the race.

        if (co_await jumper::first(stop_began_.wait(), connection->readable()) == 0) co_return;
        Request request = co_await connection->read();          // no race can lose this request

  - *Why not keep a loser's value and hand it over.* The result of `first` would become a list of optional values, for every use. The common
    uses want one answer. The rule above costs one function in jumper-net and nothing in this header.
- **What stage 2 must build on this.**
  - Every wait of jumper-net that can stand in `jumper::first` takes nothing: `readable()`, `closed()`, and a wait for "a connection can be
    accepted" if accept is ever raced.
  - A wait that takes is safe to cancel: what it took before the cancellation stays in the object, and the next call gives it. A `read()`
    that is cut off by a time limit must not lose half a request, and an `accept()` that is cancelled must not leak a connection.
  - The stop is first in the list. Then a connection ends between two requests as soon as the stop began, also when its client sends
    without a pause. With the request first, such a connection would go on until the grace is over.

| The need | How it is written |
|---|---|
| An idle connection ends at the stop | `if (co_await jumper::first(stop_began_.wait(), connection->readable()) == 0) co_return;` |
| The stop tells them all, then lets requests finish | `stop_began_.complete(); connections_.stop(limit - reserve);` |
| A client that goes away cancels its request | `if (co_await jumper::first(connection->closed(), answer(...)) == 0) co_return;` |

**What the trial shows.** `children`: of two tasks that do not wait the first listed wins and the second never starts, a task that does not
wait wins over one that does, and a loser that ends with a value after the winner changes nothing and logs nothing. `drain`: three idle
connections and one request of 150 ms, under a stop function with 2 seconds. The stop returns in under a second, after the request is
answered. `tests/faults.sh` plants: a `first` that starts its tasks from the end of the list, a loser that starts after the winner has
ended, a late value that replaces the winner's, and a `complete` that wakes only one of the waiting connections.

- **The cost if we are wrong.**
  - HTTP/2 in a later release needs the group, and then pays for a design round. The table above is where that round starts.
  - A user who races a `read()` loses a request now and then, and no compiler says so. The sentence stands at `first`, and every example
    races a wait that takes nothing.
  - A stop function that forgets `stop_began_.complete()` waits the whole grace. The comment of `TaskScope::stop` points to the completion.
  - Three result types of `first` are three things to explain.
- **What would reopen it.** A proof of 0.1 that needs many requests on one connection. A sketch of jumper-net whose waits cannot be split
  into "says that something is there" and "takes it".
- **Rows for the map:** none. Spring has no such owner: its requests run on threads of a pool.
- **Where it shows:** `libs/async/include/jumper/async/async.hpp`, sketches 5, 18 and 23 in `examples/sketches/async.cpp`, the tests
  `children`, `drain` and `failures`.
