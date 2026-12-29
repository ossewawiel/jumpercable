# D-45. How does code get a logger?

Proposed 2026-12-27 by the designer of issue #13, and changed on 2026-12-27 after each of three reviews. Closed in part on 2026-12-28: only the points directly under the owner's answer. The rest is still a proposal, and only the owner closes it.

**The owner's answer, 2026-12-28:** "Ja vir al sewe, en ek teken" (yes to all seven, and I sign).

- In 0.1, log lines go only to the standard output. For a guest this means the same.

The rest of this record is the proposal. Only the point above is decided. The owner was not asked about a call that returns the number of dropped lines.

- **The proposal:** a component takes a `jumper::Logger&` in its constructor and names `jumper::Logger` in `jumper::deps`. Each component gets a logger
  of its own. Its name is the name of the class with dots: `shop::Billing` logs as `shop.Billing`. There is no global logger and no macro.
- **The reason:** two applications in one process share nothing (TST-03), and a host keeps its own logging (P-11). A global logger breaks both.
  The name follows the habit of Spring programs, where the logger is named after the class, so `logging.level.shop=debug` works as a user expects.
- **The name is the same on every compiler.** An unnamed namespace and the arguments of a template are left out: a class `Billing` in an unnamed
  namespace inside `shop` logs as `shop.Billing`, and `Cache<Order>` logs as `Cache`.
- **A message is a string literal with placeholders.** `{}` stands for the next value. `{name}` does the same, and the value is also a field of the
  line. The compiler counts the placeholders against the values. It also refuses a number as a name (`{0}`), a name that is used twice, and the
  names that the line itself owns: `time`, `level`, `logger`, `message`, `thread`, `trace_id`, `span_id`.
  *The cost if we are wrong:* that list of seven is fixed before jumper-telemetry has decided the line. A name that telemetry adds later can clash
  with a field in somebody's message. `std::format` specifications such as `{:>8}` are not accepted.
- **A value** is a number, a bool, a text, a letter, a `std::chrono` duration or an exception. A duration prints as the settings read it, and an
  exception prints what it says. A `const char*` that is null prints `(null)`, and the word `nullptr` itself does not compile. Three fresh agents
  each converted a duration and an error by hand before this.
  **An exception adds no field to the line:** not its type, and not the code of a `jumper::Error`. The text of a `jumper::Error` holds its code. A
  line that needs the code as a field passes `error.code().text()` under a name. Two fresh agents asked. *The cost if we are wrong:* a field such as
  `error.code` for every logged `jumper::Error` is an addition, and jumper-telemetry decides the names of such fields.
- **A log call never throws and never waits for a slow output.** When the output cannot keep up, lines are dropped and counted (OPS-03).
  - *The cost:* a line waits in the library before it is written. A crash, a kill or `std::abort` loses the lines that still wait, and those are
    the last lines before the crash. A stop in order writes them all. After a stop that left a component behind, `jumper::run` gives them at
    most one second, and it writes its own report straight to the standard error output (D-43). A stop in order has no such limit yet: when
    nobody reads the output, the last lines can hold up the end of the program. D-47 lists that limit as later work.
  - **Where the count shows.** The foundation headers have no call that returns it. The log writes one line of its own when lines were dropped, with
    the number, as soon as the output keeps up again. The number as a metric belongs to jumper-telemetry, which OPS-03 is judged with.
    **This is a question for the owner:** is a call on `jumper::Logs` wanted in 0.1?
- **Levels:** `trace`, `debug`, `info`, `warn`, `error` and `off`, set by `logging.level.<name>` as in Spring. `jumper::Logs` is a component that
  reads and sets levels while the program runs. The management endpoint of OPS-05 calls it. It is a closed class, so it can grow (D-13).
- **Where the lines go.** To the standard output, one line each. That also holds for a guest in another program (D-31): in 0.1 a host cannot take
  the lines into its own log. It can make the guest silent with `logging.level.root=off`.
  *The cost if we are wrong:* a host whose standard output is a protocol, or is closed, cannot use a guest that logs. A way to hand over the output
  is an addition: one more object for `Application::provide`.
- **Code that is no component** takes a `jumper::Logs&` and asks for a logger by name, or takes a `Logger&` from its caller. A test that needs no
  output passes `jumper::Logger::none()`.
- **The trace identifier (OPS-04)** needs no code from the user: the logger asks for the current request when it writes a line. A first sketch of job
  #14 did that against a stand-in for the context header, and this header did not change.
- **What it costs if we are wrong:** every class that logs gets one more constructor parameter. C++ programmers expect a macro or a global, and an
  agent may look for one. The first sentence of the header says that there is none.
- **Rows for the map:** a static logger for each class. It is in section 7 of `01-spring-map.md`.
- **Where it shows:** `libs/log/include/jumper/log/log.hpp`, `examples/log-with-fields.cpp`, `examples/wrong/log_too_few_values.cpp`,
  `examples/wrong/log_placeholder_with_a_number.cpp`, `examples/wrong/log_a_null_pointer.cpp`.
