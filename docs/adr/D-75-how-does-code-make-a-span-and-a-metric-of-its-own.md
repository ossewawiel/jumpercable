# D-75. How does code make a span and a metric of its own?

Proposed 2026-12-29 by the designer of issue #1, stage 2.
The facts behind it are in `docs/research/09-operations-and-test-facts.md`, cited here as 09 with the number of a row.
Closed 2026-12-30.

**The owner's answer, 2026-12-30:** "Ja vir alles, ek teken" (yes to everything, I sign), to sixteen questions with a recommendation each, to the smaller choices
in D-75 to D-83, and to the signature of the headers in pull requests #15 and #16.

- The record as it stands. No question was put about it on its own.

Where the text below says "proposal" or "recommended", that is what the owner decided. A claim with † is still from memory: check it before
somebody builds on it.

Contracts: OPS-02, OPS-04, and CN-20 with CTX-01 for the trace that the span belongs to.

## A span

- **The proposal.** A span is the scope of a piece of code. `telemetry.span("price order", [&] { ... })` runs plain code inside a new
  span and returns what the code returns. `co_await telemetry.span("reserve stock", task())` does the same for a task. There is no object
  that a user starts in one place and ends in another.
- **The reason.** The trace of the code that runs is a part of `jumper::Context` (D-51), and a context is put in use for a scope:
  `jumper::with(context, code)` and `jumper::with(context, task)`. A span is a new context for its code, so it has the same two forms.
  A guard object, as OpenTelemetry's own C++ library has it, lives in a local variable. In a coroutine that variable outlives a
  `co_await`, and the thread goes on with another task meanwhile. The guard would then put the span of one request around the work of
  another. Nothing at compile time can refuse a guard that is held across a `co_await`.
- **The options.**
  1. A guard object. One line shorter in plain code, and wrong in a coroutine, silently.
  2. The two function forms. *Recommended.*
  3. A mark on a function, as Spring's `@Observed`. C++ has no such thing without reflection (D-04).
- **The span that runs.** `jumper::Span::current()` gives it, for an attribute or a failure: `jumper::Span::current().set("shop.lines", 3)`.
  It is a handle for one line. `set` and `fail` work only on the temporary that `current()` returns, so a span that is kept in a
  variable does not compile: `auto here = jumper::Span::current(); co_await ...; here.set(...)` gets a sentence, and so does a
  span in a constant. A copy of the handle
  would be a pointer to a span that may have ended, and after a `co_await` it could be the span of other work. Without a span, and
  without the starter, the call does nothing. So a domain class can set an attribute and still run in a unit test with no application.
- **A failure.** An exception that leaves the code makes the span an error, and passes on. `error.type` is the code of a
  `jumper::Error`, and `_OTHER` for any other exception (09, SC-22). The text of the exception is never sent (D-76).
  `jumper::Span::current().fail("out_of_stock")` is for a failure that is no exception. Its word stays when an exception leaves the
  span afterwards.
- **How the span learns of the exception.** Both forms are `try { ... } catch (...) { mark; throw; }`. The first design asked
  `std::uncaught_exceptions()` in a destructor. A coroutine that is destroyed while another exception passes, and code that runs
  inside a `catch` block, give that count the wrong answer. Inside the `catch` the library reads the exception that is caught, and
  nothing else. A `jumper::Cancelled` marks nothing.
- **The bodies are in a header.** The form for a task is a template over the result of the task, so its body is in
  `telemetry/detail/parts.hpp`, as the bodies of jumper-async are in `async/detail/functions.hpp`. A library cannot hold it for a
  type of the user. A sketch awaits a span around a task whose result is a type in an unnamed namespace: Clang refuses that file
  when the body is missing.
- **A call that blocks.** `jumper::blocking(...)` is no task (`async.hpp`), so it cannot be the work of a span. The span goes inside it,
  around the plain code. The compiler says what `jumper::blocking` says everywhere. A lambda that returns `jumper::blocking(...)`
  is refused with a sentence of its own: the span would end before the work begins. The signed `jumper::with` has the same hole for
  such a lambda, and D-82 names it.
- **Limits.** A span keeps 128 attributes, which is OpenTelemetry's default (09, OT-17). A text is cut at 1024 bytes. OpenTelemetry
  has no limit there by default: the number is this library's, so that one span cannot carry a whole document to the collector.
- **The cost if we are wrong.** A span that begins in one function and ends in another cannot be written: a message that waits in a
  queue of the program's own, with the wait as a span. That needs a handle with an `end()`, which is an addition.
- **What would reopen it.** A messaging starter (tier 3), or a newcomer who needs such a span.

## Names

- **The proposal.** The name of a span, of an instrument, of a unit and of an attribute is a text in quotes. The compiler checks an
  instrument name and a unit against OpenTelemetry's rules (09, SC-27), and a text that is made while the program runs does not compile.
- **The reason.** A name with an order number in it makes a new time series for every order. OpenTelemetry calls it a mistake
  (09, OT-22), and a collector pays for it. A text in quotes cannot hold a number that changes. What changes is the value of an attribute
  of a span, and the header says so in the sentence of the compiler.
- **The value of an attribute** is a number, a `bool` or a text. A struct does not compile. For a counter and a histogram each
  different set of values is a sum of its own, and one instrument keeps 2000 sets (09, OT-26). The header says: never an id.
  The compiler cannot check that.
- **An attribute is written in the call.** It holds a view of its text and no copy. The header says so at the class.
- **The guesses that get a sentence.** A name of a counter, of a histogram or of an attribute that is made at run time,
  `span("name")` without work, `span(name, a, b)`, attributes without braces, `increment`, `timer`, `gauge`, `start_span`,
  `set_attribute` and `setAttribute`. One attribute in one pair of braces, `add(1, {"shop.channel", "web"})`, is the slip that a
  newcomer made first, so it compiles and means what it says.

## A counter and a histogram

- **The proposal.** `telemetry.counter("shop.orders.placed", "{order}")` and `telemetry.histogram("shop.pricing.duration", "s")` return a
  reference that is good until the application is destroyed. A component makes them once, in its constructor. `add` and `record`
  never wait and never throw.
- **A counter only grows.** `add` takes any whole number. A number below zero adds nothing: with an unsigned parameter, `add(-1)`
  would add about 1.8e19, and two of three compilers say nothing. A fraction does not compile. A histogram records no value
  below zero, no infinite one and none that is no number.
- **Two kinds, and no more in 0.1.** OpenTelemetry has seven (09, OT-24). A counter and a histogram carry the two contracts and the
  first judge, whose two metrics are counters. A gauge and an up-down counter are in D-82.
- **No `Timer`.** Micrometer's timer keeps a count, a total and a maximum. OpenTelemetry has no timer: a duration is a histogram in
  seconds (09, SC-12, SC-28). The map says "OpenTelemetry names and types directly", so the name here is `Histogram`. `record` takes a
  `std::chrono` duration and turns it into seconds. `telemetry.timer(...)` does not compile, and says what to write.
- **The bounds follow the unit.** A histogram with the unit `s` gets the bounds that the conventions advise for the duration of a
  request (09, SC-12). Any other gets OpenTelemetry's default bounds, which fit milliseconds and counts (09, OT-25). 0.1 has no way to
  set bounds. The header lists both sets of bounds at `histogram()`, so that a reader sees how coarse they are for a weight in kilograms.
- **The same name twice.** A second component that asks for the same name with the same kind and unit gets the same instrument. With
  another kind or unit, the call throws `JUMPER-TELEMETRY-0002`, in the constructor of the second component, so the start fails.
- **A class that is built by hand** takes `jumper::Telemetry::none()`, as it takes `jumper::Logger::none()` (D-45).
- **The cost if we are wrong.** The bounds of a histogram that is neither a duration nor a small count are poor: a size in bytes.
  Bounds as a third argument are an addition.
- **What would reopen it.** A judge or a newcomer who needs a gauge or bounds of their own.

## Rows for the map

A row with † is from the designer's memory of Spring, and no page was read for it.

| Spring | Verdict | Jumpercable |
|---|---|---|
| `Observation` and `@Observed` around a method † | Change | `telemetry.span("name", code)`, and the same with a task. No mark on a method |
| A span that is started and ended by hand † | Drop | Not in 0.1. A span is the scope of its code |
| Micrometer's `Timer` † | Change | `jumper::Histogram` with the unit `s`, and `record` with a duration (09, SC-12) |
| Micrometer's `Counter.increment()` † | Change | `counter.add()` |
| Micrometer's `Gauge` † | Drop | Not in 0.1 |
| A tag with any text as its key and value † | Change | The name of an attribute is a text in quotes, checked by the compiler |

## Where it shows

`libs/telemetry/include/jumper/telemetry/telemetry.hpp`, `examples/trace-and-measure-your-own-work.cpp`, `examples/sketches/telemetry.cpp`,
and fourteen files in `examples/wrong/`.

## Codes

`JUMPER-TELEMETRY-0002`, `instrument_differs`. Details: `name`, `kind`, `unit`, `first_kind`, `first_unit`.
