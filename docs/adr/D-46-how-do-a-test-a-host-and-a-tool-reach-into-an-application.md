# D-46. How do a test, a host and a tool reach into an application?

Proposed 2026-12-27 by the designer of issue #13, and changed on 2026-12-27 after each of three reviews. Not closed: only the owner closes a decision.

- **The proposal:** `jumper::Application` is an object. A test or a host builds it from settings and from the same modules as `main`. It takes no
  signal, keeps no global state and never ends the process (P-11, D-31). `jumper::run(argc, argv, ...)` is the whole of `main` for a program that the
  framework runs, and it is written with `Application`.
- **Three ways in, and only for a test and a host:**
  - `provide<I>(object)` adds an object that the caller owns: a connection that the host already has.
  - `replace<I>(object)` does the same, and the object takes the place of the components that give an `I`. A test replaces a store with a fake,
    and looks at the fake afterwards. The graph and the condition report say what was replaced (P-03).
  - `component<T>()` returns one component of the running application.
- **The type in the brackets is what other components ask for.** `app.replace(fake)` without it does not compile. In the first design it compiled,
  took the fake's own class, replaced nothing, and the test ran against the real component.
- **What a replacement leaves out.** `replace<Store>(fake)` leaves out every component that gives a `Store` without a tag.
  `replace<jumper::tagged<Archive, Store>>(fake)` leaves out those with that tag, and the object carries the tag. A component that is left out is not
  built at all. When it also gave another interface, that one is gone too, and whoever needs it gets a fault that names the replacement.
  When no listed component gives an `I`, the start fails with `JUMPER-APP-0006`: a replacement that replaces nothing is a mistake in the test.
  A listed component whose condition does not hold still counts as listed: it was left out already, the object is given, and there is no fault.
- **A given object beats a starter's default.** The default for `I` steps aside for `provide<I>(object)`, as it does for a component that a module adds.
- **A temporary does not compile** in `provide` and `replace`, because the application keeps a reference.
- **The questions of a tool are functions that return JSON:** `check()`, `graph()`, `conditions()`, `schema()` and `config()` (P-09, CLI-02, CTR-10,
  APP-06, CFG-10). None of them builds a component or opens a port. `config()` is P-09's "jumper config": every value with its source, and secrets
  as `******`. It is here and not in `jumper::Config`, because only an application knows the field lists.
- **`jumper::run` answers the same questions from the command line,** with an option as the first argument: `--jumper-check`, `--jumper-graph`,
  `--jumper-conditions`, `--jumper-schema`, `--jumper-config`. *The reason:* only the linked program knows its modules, so the `jumper` command
  must ask the program. The first design used the bare words `check` and `graph`. A program with an argument of its own could clash with those.
  An option with our first word cannot, and it is no setting, because a setting has the form `--key=value`.
- **Threads.** `stop()`, `running()` and `component()` are safe from any thread. Every other call comes from one thread at a time. `stop()` returns
  at once when nothing runs, and a second caller waits for the first and gets the same outcome.
- **A failed start:** `Application::start` throws `jumper::StartupFailed` with every fault. `jumper::run` prints the report and returns 1 (APP-04).
- **What a host does when a stop was incomplete.** `stop()` throws, or `start()` throws with a fault `JUMPER-APP-0003` inside. A thread of the
  application may then still use what the host gave. The host lets go of those objects and never destroys them: `legacy.release()` on a
  `std::unique_ptr`. `examples/run-inside-a-host.cpp` shows both places. Two fresh agents guessed here: one destroyed the object, and the other
  ended the process. A host that lets the destructor of the application do the stop never learns the outcome, so a host with given objects
  calls `stop()` itself.
  - The host may still use the objects, with the care that it took while the application ran: a stuck function may call them at the same moment.
  - A stuck thread may also use static objects, and a return from `main` destroys those. So a host that goes on ends its process with
    `std::_Exit`, which runs no destructor. The example does that.
  - `stop()` throws nothing but `jumper::Error`, and after an incomplete stop every later `stop()` throws the same error again.
  - The library knows stop functions and listeners, and no other call. The host ends its own calls into components before it calls `stop()`.
- **It rules out** a static "current application", a test base class and a test annotation.
- **Where it shows:** `libs/app/include/jumper/app/app.hpp`, `examples/test-with-a-replaced-component.cpp`, `examples/run-inside-a-host.cpp`,
  `examples/wrong/replace_with_a_temporary.cpp`, `examples/wrong/replace_without_a_type.cpp`.
