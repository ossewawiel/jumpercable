# D-81. What does a test get from jumper-test?

Proposed 2026-12-29 by the designer of issue #1, stage 2.
The facts behind it are in `docs/research/09-operations-and-test-facts.md`, cited here as 09 with the number of a row.
Not closed: only the owner closes a decision.

Contracts: TST-01, TST-02, TST-03, TST-04, and the reading half of OPS-02 and OPS-04.

## One class

- **The proposal.** `jumper::TestApplication` is a `jumper::Application`, built from the same list as the program. It adds four things: a
  free port, a client that calls the application's own server, exporters that send nothing, and a record of what was logged, traced
  and counted. `replace`, `provide`, `check`, `start`, `stop` and `component` are the application's (D-46).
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
  framework's words. A failure is a `jumper::Error`, which every framework shows with `what()`. Spring's test support is annotations
  for JUnit, with TestNG and Spock beside it (09, TE-21).
- **Values are texts.** `span.attribute("http.response.status_code") == "200"`. One type for every kind of value keeps the header small,
  and a comparison in a test is a comparison of texts anyway.

## What a test application changes, and what it does not

- **The port is free, always:** `server.port` is 0 whatever the settings say, as Spring's random port does it (09, TE-2).
- **Nothing leaves the process** unless the test's own settings say so: the exporters are `none`. Spring does the same (09, TE-17).
  Every trace is sampled, so that the test can read each span.
- **The client is the test's own.** The list needs no client starter, and the client of the program is not touched. It sends no
  `traceparent`: a test that wants one writes the header, as in Spring (09, TE-18). Every status is an answer (09, TE-12).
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

## Two applications, and a stand-in for a called service

Two test applications in one process share nothing (TST-03): each has its port, its components and its record. A service that the
program calls is a module with a route, in a test application of its own, and its address is a setting of the first. So there is no
second API for a fake server (D-66 asked for one).

## Reading what happened

- **Log lines** are kept before the call that wrote them returns, with the message as the code wrote it and the values by their names.
  Spring captures the text of the standard output (09, TE-15). A test of a text breaks when the format of the line changes.
- **Spans and sums** are read after a wait: until no request is in work, for 5 seconds of real time at most. Without the wait, a test
  would read the spans before the server has ended the span of the request that the test just got an answer for.
- **They can be read after `stop`,** so a test can look at what a stop wrote. The record lives in a base class that is built before the
  application and destroyed after it.
- **Without the telemetry starter,** `spans()` and `metric()` throw `JUMPER-TEST-0002`. An empty list would let a wrong test pass.

## What is not here

A database for a test, a fake of the database, a mock for a route with no port, and assertions. D-82 says what a user does today.

## The cost if we are wrong

- The wait of 5 seconds hides a request that hangs: the test then fails late, and on the wrong line.
- A user wants the application's own client to be the test's client, with its settings. Then `get` takes one more word.

## What would reopen it

The first newcomer who writes a test from the header alone. The thin slice.

## Rows for the map

| Spring | Verdict | Jumpercable |
|---|---|---|
| `@SpringBootTest` with a random port (09, TE-1, TE-2) | Change | `jumper::TestApplication`, a class and no annotation. The port is always free, also when the settings name one |
| The mock web environment without a server, the default (09, TE-1) | Drop | Not in 0.1. A test listens on a free port |
| `RestTestClient` with a path against the running server (09, TE-11) | Change | `app.get("/orders/7")` and `app.send(jumper::Request{...})`, which return a `jumper::Response`. No chain of expectations |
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
`examples/test-two-services-together.cpp`, `examples/test-what-was-traced-and-counted.cpp`, `examples/sketches/test.cpp`, and two files in
`examples/wrong/`.

## Codes

`JUMPER-TEST-0001`, `test_call_refused`: `asked`, `why`. `JUMPER-TEST-0002`, `nothing_recorded`: `asked`.
