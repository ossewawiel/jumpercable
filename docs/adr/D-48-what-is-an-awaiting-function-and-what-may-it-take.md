# D-48. What is an awaiting function, and what may it take?

Proposed 2026-12-28 by the designer of issue #14, stage 1. Changed in round 2 the same day, after a critic and a newcomer tested it: see the
last section. Closed in part on 2026-12-28: only the points
directly under the owner's answer. The rest is still a proposal, and only the owner closes it.

**The owner's answer, 2026-12-28:** "Yes to all" (yes to the seven questions that came with pull request #50, and the signature).

- The task type carries no extra marks for Clang. TL-11 has new wording, which follows from this.

The rest of this record is the proposal. Only the points above are decided.

- **The proposal.** An awaiting function returns a `jumper::Task<T>` and has `co_await` or `co_return` in it. Calling it runs nothing. It runs when
  another awaiting function awaits it, or when a `jumper::TaskScope` starts it (D-49). A task is awaited once and can be moved. This is TL-10: our own
  lazy task, and no library shows in the header.
- **One promise type for each awaiting function.** The header specialises `std::coroutine_traits<jumper::Task<T>, P...>`. `P` is what the function
  takes, and before it the object of a member function or of a lambda. So a check on the parameters fails where the function is written, on every
  compiler, and not only where Clang has an attribute for it.
- **A parameter arrives by value.** `Task<> ship(Order order)` compiles. `const Order&`, `Order&&`, `std::string_view`, `std::span`,
  `std::initializer_list`, `std::reference_wrapper<const T>` and a class template that holds one of them, such as
  `std::vector<std::string_view>` or `std::optional<std::span<int>>`, do not. The sentence: "jumper: an awaiting function takes its parameters by
  value, because a const reference, an rvalue reference, a view, a std::initializer_list or a list of views can outlive what it points at while
  the task waits. Write Order order, not const Order& order, and std::vector<std::string>, not std::vector<std::string_view>. For the same
  reason an awaiting member function is not const".
  - *The mechanism.* A lazy task copies its parameters into its frame when it is called, and runs later. A reference parameter is copied as a
    reference. `scope.start(ship(make_order()))` then starts a task whose order died at the semicolon.
  - *How the check sees inside a class template.* `detail::is_view<C<A...>>` is true when one of the type arguments is a view. So it looks
    through `vector`, `optional`, `pair`, `tuple`, `map`, `variant` and `std::array`, to any depth. It does not look inside a class of the user's own that has
    a view as a member, and it does not see `const char*`: a pointer compiles, see the next point.
  - *What still compiles: a non-const lvalue reference and a pointer.* `Task<> fill(Stock& stock)` cannot bind to a temporary, and a component
    arrives this way. The object of a non-const member function arrives the same way. A reference to a local that dies before the task ends still
    compiles: see the limits.
  - *An awaiting member function is not const.* The compiler shows the object of a const member function as `const T&`, which looks exactly like a
    const reference parameter. Telling the two apart is not possible, so both are refused. The cost is one missing `const` on a few functions.
- **An awaiting lambda captures nothing.** The sentence: "jumper: an awaiting lambda captures nothing, because its captures die with the lambda
  while the task still waits. Pass what it needs as parameters, or write a member function". A lambda without captures compiles.
  - *The mechanism.* A capture lives in the lambda object, and the frame holds only a reference to that object. `scope.start([order]() ->
    Task<> { ... }())` runs on a dead lambda. The C++ Core Guidelines name this CP.51, and clang-tidy has
    `cppcoreguidelines-avoid-capturing-lambda-coroutines` for it. The header refuses it without a tool.
  - *How the header knows a lambda.* The name of the type holds `<lambda` on GCC and Visual Studio and `(lambda` on Clang. `detail::type_name`
    already reads that name for the wiring report (D-40). A class template with a lambda among its arguments is no lambda: the check counts
    brackets. A class that is declared inside a lambda is no lambda either: the check reads only the last part of the name. GCC and Visual
    Studio name such a class `...<lambda()>::Local`, and round 1 refused its awaiting member functions by mistake (sketch 22).
- **A task that nobody awaits does not compile in a checked build.** `Task` is `[[nodiscard]]` with the sentence "jumper: a Task does nothing until
  it is awaited. Write co_await before it, or give it to a jumper::TaskScope". Our presets treat warnings as errors. A user's build without that sees
  a warning. A task that is dropped never ran, and destroying it is safe: that is why the task is lazy.
- **An awaiting function awaits only what jumper gives.** `co_await` on another library's type fails with a sentence, and so does `co_await` on a
  `jumper::Task` inside another library's coroutine. *The reason:* a foreign wait would wake the task on a foreign thread, without its context
  and outside its event loop (CTX-01). The drivers of the data modules get their waits from inside the library (`detail::own_wait`). The
  callback of another library ends a wait through `jumper::Completion` (D-55).
- **A task is awaited once.** `co_await task` on a named task fails with "Write co_await std::move(task)". A second wait would read a result that
  was moved away. The compiler cannot see `co_await std::move(task)` twice, as a retry loop writes it. The second one throws `jumper::Error`
  with `JUMPER-ASYNC-0007`, and so does every other use of a task that was moved from. In round 1 it read a null pointer.
- **`jumper::blocking` gives a wait, and no task.** It returns `detail::pool_call<R>`, which only `co_await` accepts. Its lambda may capture
  locals by reference, and that is safe only while the awaiting function waits right there. A task could be returned, kept, or handed to a
  scope, and round 1 let `scope.start(jumper::blocking([&] { ... }))` compile. Now each of those fails with: "jumper: jumper::blocking is awaited
  where it is written: co_await jumper::blocking(...). It is no task that can be returned, kept, or given to a scope, to jumper::all or to
  jumper::with_timeout, because its lambda may use locals. Write an awaiting function that awaits it, and use the task of that function".
  - *The cost:* `jumper::all(jumper::blocking(a), jumper::blocking(b))` needs two small awaiting functions. Their parameters are then checked
    like any others, which is the point. The strict form can be relaxed later without breaking a user. The other direction would break them.
- **`Task<T&>` does not compile.** A task gives a value.
- **No Clang attribute on `Task` (TL-11 said the opposite until 2026-12-28).** The two faults behind the old rule are in
  `docs/research/03-cpp-toolchain.md`, section 6.2. Round 1 marked `Task` with `[[clang::coro_return_type]]` and `[[clang::coro_lifetimebound]]`.
  With the first mark, Clang refuses every function that returns a `Task` and is no coroutine. **Measured on 2026-12-28 with Clang 21.1.8, with
  libstdc++ 15 and with the library of Visual Studio 2022 (14.44):** that refusal reaches into the standard library. With the mark, none of these
  compile: a `std::function<jumper::Task<T>(...)>`, as a table of routes holds it, a call of one, a `std::bind_front` that makes a task,
  `std::invoke` of an awaiting function, and a lambda with captures that passes a task on. The error names a line inside `<functional>`. A table of
  plain function pointers compiles. Without the mark all of them compile, on all four compilers. A web module cannot be built without a table of
  handlers, so the marks are gone.
  - *What is lost.* (1) Clang no longer refuses a plain function that returns a task. Such a function is legal now on every compiler:
    `return find(id);`. Nothing checks its parameters, and the header says so in its rules. (2) Two warnings of the second mark, measured with
    the old header: a plain function that returns the task of a local (`Stock local; return fill(local);`), and a task of a temporary object
    that is kept in a local (`jumper::Task<> kept = Worker{}.run();`). The mark did **not** see the two cases that the critic found:
    `scope.start(Worker{}.run())` and `scope.start(fill(local))`. `docs/research/checks/coro/marks.cpp` holds the eleven cases with a small
    task type of its own, and `marks.sh` runs them with the marks and without.
  - *A better way that was looked for.* The second mark alone does nothing: Clang wants both on the type. A mark on our own wrappers only helps
    our own wrappers. So the header has no compiler-specific attribute, and one behaviour on all four compilers.

**Measured on 2026-12-28**, with GCC 14, GCC 15, Clang 21.1.8 and Visual Studio 2026 (MSVC 14.52):

- The 24 wrong uses of this module in `examples/wrong/` are refused with their sentence on all four, and the three examples and 23 sketches
  type-check on all four.
- GCC names the line of the first `co_await` or `co_return` of the function for the parameter check, and the closing brace of a lambda for the
  capture check. Clang and Visual Studio name the function. So AG-06 holds for the function, and for the exact line only when the function is short.
  The wrong-use files for these two sentences are written on one line for that reason.

**The limits, which no compiler closes:**

- A non-const reference or a pointer to a local, in a task that a scope starts: `scope.start(fill(local_stock))`. The task can outlive the
  local. `co_await fill(local_stock)` and `jumper::all(fill(local_stock), ...)` are safe, because the caller waits. No compiler can tell a
  component from a local, and a component must arrive by reference. The header says it at `TaskScope::start` and in its rules.
- An awaiting member function of a temporary object, in a task that a scope starts: `scope.start(Worker{}.run())`. The object dies at the
  semicolon. The header says it at `TaskScope::start`.
- A plain function that passes a task on, and whose own locals the task uses. See the Clang point above.
- A class of the user's own that holds a view, and `const char*`, as parameters.
- A free awaiting function whose first parameter is `const Lambda&` passes the parameter check, because that is how the object of a lambda looks.
- A `std::mutex` held over a `co_await`. See D-53.
- `catch (...)` without `throw;` swallows a cancellation. See D-51.

- **The cost if we are wrong.** Every awaiting function copies its arguments. For a request body of a megabyte that is a copy that a const reference
  would save, and the user moves instead: `ship(std::move(order))`. If the copies show in the measurements of step 5, the fix is an addition: a
  wrapper type that says "I promise this outlives the task", accepted by the check. Relaxing a check later breaks nobody. Adding one later would.
- **TL-11 now says:** "The task type carries no attribute of one compiler. The header checks the parameters of an awaiting function on every
  compiler (D-48)." *The cost if we are wrong:* Clang no longer refuses a plain function that
  returns a task, and two of its warnings are gone: a wrapper that returns the task of a local, and the task of a temporary that is kept.
- **What would reopen it.** A compiler in the support window that stops showing the parameter types to `std::coroutine_traits`, or changes how it
  names a lambda. Both are checked by `examples/wrong/` in every lane. A measured cost of the copies above the targets of `04-quality-targets.md`.
- **Rows for the map:** none. Spring has no awaiting functions. D-30 holds the choice between plain and awaiting code.
- **Where it shows:** `libs/async/include/jumper/async/async.hpp`, `examples/await-with-a-time-limit.cpp`,
  `examples/wrong/awaiting_function_with_a_reference.cpp`, `awaiting_function_with_a_view.cpp`, `awaiting_member_function_that_is_const.cpp`,
  `awaiting_lambda_with_a_capture.cpp`, `task_not_awaited.cpp`, `task_awaited_twice.cpp`, `await_something_else.cpp`,
  `task_in_another_coroutine.cpp`, `task_of_a_reference.cpp`, `awaiting_function_with_a_list.cpp`, `awaiting_function_with_views_in_a_list.cpp`,
  `scope_start_with_a_blocking_call.cpp`, `blocking_call_returned_as_a_task.cpp`, sketches 21 and 22, and the trial's test `refusals`.

## What round 2 changed here

| Finding | What changed | What proves it |
|---|---|---|
| M2: `co_await std::move(task)` twice crashed | It throws `JUMPER-ASYNC-0007` | Test `refusals`, fault `task-used-twice` |
| M3: the parameter check missed a list, nested views, `reference_wrapper<const T>` | `detail::is_view` looks inside class templates | Two files in `examples/wrong/`. Both compiled with the old header |
| M3: `const char*` | Not closed: a pointer must compile, and the check cannot tell a text from a component | A limit above |
| M4: `scope.start(jumper::blocking([&] ...))` compiled | `blocking` gives no task | Two files in `examples/wrong/`. The first compiled with the old header |
| M4: `scope.start(Worker{}.run())`, `scope.start(fill(local))` | Not closed by a compiler. Two sentences at `TaskScope::start` | A limit above |
| S7: a class inside a lambda was taken for a lambda | The check reads the last part of the name | Sketch 22, which GCC and Visual Studio refused before |
| S8: a plain function that returns a task was a fault with Clang only | It is legal on every compiler, and the rules say what it may not do | Sketch 21 |

## What round 3 changed here

| Finding | What changed | What proves it |
|---|---|---|
| The newcomer, mistake 4: `with_timeout(2s, jumper::blocking(...))` failed with the compiler's "no matching function", although the sentence of `blocking` names `with_timeout` and `all` | `with_timeout`, `with`, `all` and `first` each have an overload that takes a call for a pool, and that fails with the sentence of `blocking`. The right calls choose the old overloads | Four files, `examples/wrong/blocking_call_given_to_*.cpp`. Each gave the compiler's own message before |
| The critic, N3: `auto load() { return jumper::blocking([&key] { ... }); }` returns the call itself, with a reference to a dead local | Not closed by a compiler: no type can stop `auto`. The comment of `blocking` no longer says "it cannot be returned", and says "do not return it with `auto`" | A limit |
| The newcomer: about 180 lines of `detail` between the rules and the first class | `async.hpp` holds what a program names, in 516 lines. What only the library needs is in `detail/task.hpp` and `detail/functions.hpp`. `async.hpp` includes both, the second at its end, because the bodies need `jumper::Task` | The three headers each compile alone, and `scripts/check_headers.py` checks their includes |
