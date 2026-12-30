# D-81. What does a test get from jumper-test?

Proposed 2026-12-29 by the designer of issue #1, stage 2.
The facts behind it are in `docs/research/09-operations-and-test-facts.md`, cited here as 09 with the number of a row.
Closed 2026-12-30.

**The owner's answer, 2026-12-30:** "Ja vir alles, ek teken" (yes to everything, I sign), to sixteen questions with a recommendation each, to the smaller choices
in D-75 to D-83, and to the signature of the headers in pull requests #15 and #16.

- The record as it stands. No question was put about it on its own.

Where the text below says "proposal" or "recommended", that is what the owner decided. A claim with † is still from memory: check it before
somebody builds on it.

Contracts: TST-01, TST-02, TST-03, TST-04, and the reading half of OPS-02 and OPS-04.

## One class

- **The proposal.** `jumper::TestApplication` is a `jumper::Application`, built from the same list as the program. It adds four things: a
  free port, a client that calls the application's own server, exporters that send nothing, and a record of what was logged, traced
  and counted. `replace`, `provide`, `check`, `stop` and `component` are the application's (D-46). `start` is its own, for one
  reason: see "A start that fails".
- **The reason.** TST-01 was already met without this module, in eight lines (`examples/test-a-route.cpp`). Three of the eight were
  plumbing: the port in the settings, the client starter in the list, and the address in front of every path. And two things could not
  be done at all: read a log line, and read a span. `jumper::TestApplication` takes the plumbing away and adds the reading. TST-01 is
  seven lines now, and the same seven with a look at the log.
- **The options.**
  1. A class that is an application. *Recommended.* Everything that a user knows about `jumper::Application` still holds.
  2. Free functions around a plain `jumper::Application`: `jumper::test::get(app, "/orders/7")`. They cannot change the settings before
     the application is built, so the port and the exporters stay the test's own work.
  3. A fixture with macros, for one test framework. Ruled out by the task: the header must work with any framework.
- **No test framework.** The header includes none and has no macro. A result is a value that the test compares with its own
  framework's words. A failure is a `jumper::Error`, and a framework prints its `what()`. Spring's test support is annotations
  for JUnit, with TestNG and Spock beside it (09, TE-21).
- **A start that fails.** `what()` of a `jumper::Error` is the first line of its report: the code and the reason (`error.hpp`). For
  a failed start that is "the application did not start", and the cause is in `faults()`. GoogleTest and Catch2 print `what()` and
  nothing else †, so the first design showed a test no cause. `TestApplication::start` hides the application's, and throws the same
  `jumper::StartupFailed` with the same faults and a longer reason, which names each fault with its code and its cause. The reason
  stays one line, so `what()` is still the first line of the report, as `error.hpp` says. The builder makes the error with the
  public constructor of `jumper::StartupFailed`. *The price:* `report()` of that error names each fault twice, and the line is long.
  *The option:* a sentence that tells the user to catch the error and to print `report()`. Every test then has four more lines,
  or a fixture that everybody writes again.
- **Values are texts.** `span.attribute("http.response.status_code") == "200"`. One type for every kind of value keeps the header small,
  and a comparison in a test is a comparison of texts anyway. A number is its shortest text that reads back the same: `2.5`, `200`.
  The value of a log line is a text too: `"7"`, never `7`.
- **It cannot be moved.** No function returns a started application. A fixture holds it as a member, below the fakes and the clock,
  and starts it in its constructor. A copy gets a sentence of the compiler that says so.

## What a test application changes, and what it does not

- **The port is free, always:** `server.port` is 0 whatever the settings say, as Spring's random port does it (09, TE-2).
- **Nothing leaves the process** unless the test's own settings say so: the exporters are `none`. Spring does the same (09, TE-17).
  Every trace is sampled, so that the test can read each span, unless the settings of the test name a sampler. A test of a sampler
  must see the sampler work.
- **The client is the test's own.** The list needs no client starter, and the client of the program is not touched. It sends no
  `traceparent`: a test that wants one writes the header, as in Spring (09, TE-18). Every status is an answer (09, TE-12).
- **A request needs a whole address.** `jumper::Request{"POST", "/orders"}` throws JUMPER-HTTP-0004 by the signed `http.hpp`. The
  first design built such a request in `get`, in its examples and in two sentences of the compiler, so every HTTP test would have
  thrown. Now `app.get("/orders/7")` puts the application's own address in front, `app.request("POST", "/orders")` makes a
  request with it, and `app.send` takes a whole address: `app.send(app.request("POST", "/orders").with_json(order))`. `http.hpp`
  is not changed. The same `send` reaches another test application: `jumper::Request{"GET", warehouse.url() + "/stock/a-1"}`.
- **From any thread.** `get`, `request`, `send`, `url`, `log_lines`, `spans` and `metric` are safe from any thread. A test of two
  requests at once needs that, and so does a test of a time limit: `get` waits in real time on the thread that calls it, so that
  test sends from a second thread and moves the `jumper::TestClock` from its own.
- **The clock is not replaced.** A test that wants to move time replaces `jumper::Clock` with a `jumper::TestClock`, as before (D-52).
  A test application with a clock that stands still by default would hang in every wait, where a time limit should end it.
- **Everything else is production.** The same components, order and faults. Nothing is cached between tests: Spring keeps up to 32
  contexts alive to save start time (09, TE-19), and pays for it with tests that must not run side by side (09, TE-20).

## A slice is a shorter list

- **The proposal.** No name for a slice. A test lists fewer starters and modules, and gives what they need from the rest with
  `app.provide<...>(object)`. A need that nobody gives stops the start with `JUMPER-CTR-0001`, and the fault names it.
- **The reason.** Spring needs a slice annotation for each kind of test, 19 of them, because its application is found by a scan
  (09, TE-8). Here the list in `main` is the application (D-15), so a part of the list is a part of the application. TST-02 holds by
  construction: nothing starts that is not named.
- **The cost.** Spring's web slice starts no server and calls the controllers through a mock (09, TE-9). Here the slice listens on a
  free port of this computer. That is a few milliseconds, and it tests what a client sees.
- **What a newcomer could not see, and now reads at the class.** A starter in the list does its work: `jumper::starters::sql` opens
  connections also when the store is replaced, so it leaves the list with the modules that use it. The settings that the module
  of a replaced component registers are still read and checked. A slice of plain components needs no starter at all.

## Two applications, and a stand-in for a called service

Two test applications in one process share nothing (TST-03): each has its port, its components and its record. A service that the
program calls is a module with a route, in a test application of its own, and its address is a setting of the first. So there is no
second API for a fake server (D-66 asked for one).

## Reading what happened

- **Log lines** are kept before the call that wrote them returns, with the message as the code wrote it and the values by their names.
  Spring captures the text of the standard output (09, TE-15). A test of a text breaks when the format of the line changes.
- **Spans and sums** are read after a wait: until no request is in work, for 5 seconds of real time at most. Without the wait, a test
  would read the spans before the server has ended the span of the request that the test just got an answer for. When the 5
  seconds run out, the call throws `JUMPER-TEST-0003` and names a request that is still in work. A list that is short by one
  span would be a wrong result.
- **They can be read after `stop`,** so a test can look at what a stop wrote. The record is a state that the test application and
  the component of the test starter share (`std::shared_ptr`). The first design gave the application a reference to its own base
  class with `provide`. After an incomplete stop, `app.hpp` asks that such an object lives until the process ends, and a stuck
  function that logs would have written to freed memory.
- **Without the telemetry starter,** `spans()` and `metric()` throw `JUMPER-TEST-0002`. An empty list would let a wrong test pass.
- **A name that no instrument has** throws `JUMPER-TEST-0002` too, with the closest name. In the first design
  `app.metric("a typo").count()` was 0, so a test for "nothing was counted" passed with a wrong name. An instrument that exists and
  has counted nothing gives 0.

## A database

0.1 makes no database for a test (D-82). The first header said only that. A newcomer then had to work out from `sql.hpp`
and `postgres.hpp` how a test keeps itself apart. The second header gave three rules at the class, and two of them did not fit
together: "keys of its own" and "never side by side". Now the class has one line, and `examples/test-against-a-database.cpp`
has the three ways, with what each is for:

1. A test works over one `jumper::SqlConnection`, between `begin` and `rollback`. Nobody else sees its rows. Such tests run at
   the same time on one database.
2. Code that takes a `jumper::SqlClient&` commits, and its rows stay. Tests of such code run at the same time only with a
   database each. The test runner makes the databases before the tests start, and gives each test process the name of its own.
   The example takes it as its first argument.
3. On one database, tests of code that commits run one after the other. Each uses keys of its own, and deletes at its
   beginning what must be gone. Never at its end: a test that fails deletes nothing.

What a user cannot do today: make a database from inside a test. SQL is a text in quotes, so the name of a database cannot be
made at run time, and nothing in 0.1 creates one.

*The price:* this is weaker than Spring's test that rolls back (09, TE-10, TE-13). A rollback around a whole test needs a
`jumper::SqlClient` that stays on one connection, which is a design for jumper-sql.

## What is not here

A database for a test, a fake of the database, a mock for a route with no port, and assertions. D-82 says what a user does today.
Nothing checks that a test lists the same modules as `main`: the list is written twice. A program keeps it in one place by
giving `main` and the tests one module that calls the others.

## The cost if we are wrong

- The wait of 5 seconds makes a test with a request that hangs slow. It fails with a fault that names the request.
- A user wants the application's own client to be the test's client, with its settings. Then `get` takes one more word.

## What would reopen it

The first newcomer who writes a test from the header alone. The thin slice.

## Rows for the map

| Spring | Verdict | Jumpercable |
|---|---|---|
| `@SpringBootTest` with a random port (09, TE-1, TE-2) | Change | `jumper::TestApplication`, a class and no annotation. The port is always free, also when the settings name one |
| The mock web environment without a server, the default (09, TE-1) | Drop | Not in 0.1. A test listens on a free port |
| `RestTestClient` with a path against the running server (09, TE-11) | Change | `app.get("/orders/7")` and `app.send(app.request("POST", "/orders"))`, which return a `jumper::Response`. No chain of expectations |
| `@MockitoBean` replaces a component by its type (09, TE-5) | Change | `app.replace<Store>(fake)`, with an object that the test wrote. No mock library |
| A test slice for each kind of test (09, TE-8) | Change | A shorter list of modules, and `app.provide<...>(...)` |
| The context cache keeps applications alive between tests (09, TE-19) | Drop | One test, one application |
| The capture of the standard output (09, TE-15) | Change | `app.log_lines()`: each line with its level, logger, message and values |
| Metrics in memory, and no trace sent, in a test (09, TE-17) | Keep | The same, and `app.spans()` and `app.metric(...)` read them |
| Annotations for JUnit (09, TE-21) | Change | No test framework. Values and exceptions |
| `@ServiceConnection` and Testcontainers (09, TE-14) | Drop | Not in 0.1 (D-82) |
| A transactional test that rolls back (09, TE-10, TE-13) | Drop | Not in 0.1 (D-82) |

## Where it shows

`libs/test/include/jumper/test/test.hpp`. `examples/test-a-service-in-ten-lines.cpp`, `examples/test-a-slice.cpp`,
`examples/test-two-services-together.cpp`, `examples/test-what-was-traced-and-counted.cpp`, `examples/sketches/test.cpp`, and four files in
`examples/wrong/`.

## Codes

`JUMPER-TEST-0001`, `test_call_refused`: `asked`, `why`. `JUMPER-TEST-0002`, `nothing_recorded`: `asked`, and `why`:
`no_telemetry` or `no_metric`, then with `name` and `closest`. `JUMPER-TEST-0003`, `request_still_in_work`: `asked`, `route`.
