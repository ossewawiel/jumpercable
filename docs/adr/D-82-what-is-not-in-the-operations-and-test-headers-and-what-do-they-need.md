# D-82. What is not in the operations and test headers, and what do they need?

Proposed 2026-12-29 by the designer of issue #1, stage 2.
The facts behind it are in `docs/research/09-operations-and-test-facts.md`, cited here as 09 with the number of a row.
Closed 2026-12-30.

**The owner's answer, 2026-12-30:** "Ja vir alles, ek teken" (yes to everything, I sign), to sixteen questions with a recommendation each, to the smaller choices
in D-75 to D-83, and to the signature of the headers in pull requests #15 and #16.

- A span for each SQL statement, and a test that makes a database of its own, wait until after 0.1.
- The seven sentences of section 1 are signed.

Where the text below says "proposal" or "recommended", that is what the owner decided. A claim with † is still from memory: check it before
somebody builds on it.

Stage 2 gives three headers: `<jumper/telemetry/telemetry.hpp>`, `<jumper/ops/ops.hpp>` and `<jumper/test/test.hpp>`. Each name in them has an
example, a sketch or a contract behind it. Section 1 is what a signed header needs. Section 2 is what is left out on purpose.

## 1. Sentences that a signed header needs

Each sentence below stands in its signed header, word for word, in a commit of its own, so that the owner could sign the exact text. The owner signed it on 2026-12-30.
Nothing else in those headers is changed. The table says why each is there: seven sentences.

| # | Header | The exact words | The reason | Without them |
|---|---|---|---|---|
| 1 | `sql.hpp`, at `jumper::starters::sql`, added | "With `jumper::starters::ops` in the list, this starter also adds the health check `db`: one round trip to the database over a connection of the pool, with no details. `management.health.db.enabled` as `false` leaves it out." | The first judge expects `/actuator/health` to answer 503 while the database is stopped (09, JU-1). jumper-ops is a tier below jumper-sql and cannot know the client, so jumper-sql gives the check (D-78) | The check is still there, and `ops.hpp` describes it. A reader of `sql.hpp` alone does not learn that the starter adds a component, or why a check of his own with the name `db` stops the start |
| 2 | `config.hpp`, at the sources, added | "A key in a file may be written whole, with its dots: `otel.traces.sampler.arg: 0.1` means the same as the nested form. A key that has a value and also keys below it can only be written whole." | OpenTelemetry has two names of that kind: `otel.traces.sampler` and `otel.traces.sampler.arg` (09, OT-12). Spring Boot reads a key with dots in a YAML file (09, R2-10 †) | `telemetry.hpp` tells the user to write both keys whole. If the reader of files refuses a key with dots, a sampler with a ratio can be set only in the environment, and that sentence of `telemetry.hpp` is untrue |
| 3 | `container.hpp` (two places) and `app.hpp` (one), the sentence of the compiler for a collected class with a hidden base. It replaces "jumper: derive from jumper::Middleware once, and as a public base class: class Login : public jumper::Middleware" | "jumper: derive from this class of the library once, and as a public base class, such as: class Login : public jumper::Middleware" | The sentence named only `jumper::Middleware`. `jumper::HealthCheck` is the second class of that kind. `examples/wrong/middleware_as_a_private_base.cpp` expects the sentence, and its first line changes with it | `class Folder : jumper::HealthCheck` gets a sentence about a middleware. The advice in it, a public base class, is still right |
| 4 | `web.hpp`, after "The trace is the one of the `traceparent` header, or a new one.", added | "With `jumper.telemetry.follow-caller` as `false` it is always a new one." | The new setting of D-77 makes the sentence before it untrue for a service that sets it | `web.hpp` promises a caller's trace that the service, by its own setting, does not follow |
| 5 | `log.hpp`. It replaces "`logging.level.root=off` makes it silent." | "`logging.level.root=off` makes it silent, but for the line that says that a level was changed over HTTP." | `ops.hpp` writes that line whatever the levels are, so that nobody switches the log off unseen (D-79). Both sentences cannot hold | The builder must break one of two signed promises. With "silent" kept, a caller who may change levels can hide that he did |
| 6 | `container.hpp`, the sentence of the compiler for an abstract class. It replaces "jumper: an abstract class cannot be built. Add the class that implements it, and then .as<TheInterface>()" | "jumper: an abstract class cannot be built. If it should be built, it still lacks an override of a function of its base class, such as name() of jumper::HealthCheck. If it is an interface, add the class that implements it, and then .as<TheInterface>()" | A health check without `name()` is abstract. A newcomer got "Add the class that implements it", which sent him the wrong way. `examples/wrong/abstract_component.cpp` expects the first sentence, which stays | The advice misleads for every class of the library with a function that must be overridden |
| 7 | `web.hpp`, in the block at the top. It replaces "A test of a route is eight lines: see `jumper::HttpServer::url()` in <jumper/http/http.hpp>." | "A test of a route is seven lines: see `jumper::TestApplication` in <jumper/test/test.hpp>." | Three newcomers of three learned the longer way from this sentence. It is older than `jumper::TestApplication` | Nothing is untrue. A reader who starts at `web.hpp` writes the longer test |

## 2. Left out of the three headers

Each row says what a user does today and what it costs to add the thing later. Every row is an addition.

| Left out | What a user does today | What it costs to add later |
|---|---|---|
| A span and a duration for each SQL statement | The span of the request covers the statement. A span of the program's own goes around the call | Work in jumper-sql: a span of the kind CLIENT and a point in `db.client.operation.duration`, with the text and never a value (09, SC-15 to SC-20) |
| A span and a point for an answer that the server makes before any middleware runs | Nothing. Such a request is in no trace and in no duration. OPS-02 says "every request", so it does not hold for these | Work in jumper-web |
| The status of a request that its time limit, a stop or its client ended | The span and the point have no status | Work in jumper-web: the final status reaches the observer |
| A gauge, an up-down counter, an instrument with a callback | A histogram that records the value each time it changes | One function of `jumper::Telemetry` each |
| Bounds of a histogram, and a description of an instrument | The unit `s` for a duration, and the default bounds otherwise | One more argument each |
| A span that is started and ended by hand, a link between spans, an event of a span | A span is the scope of its code (D-75) | A handle with `end()` |
| `traceparent` and `tracestate` for a message that leaves by another way than HTTP | The 55 characters, written by hand from `jumper::Context::current().trace()`. `tracestate` cannot be reached | Two functions |
| Log lines over OTLP | The standard output, which a collector reads | A third exporter |
| TLS, gRPC, JSON and compression for the exporter | A collector on the same host or in the same pod | More values of settings that exist. TLS waits for jumper-net |
| Baggage and B3 | Nothing. The names in `otel.propagators` give one warning | More values of `otel.propagators` |
| The query, the address of the caller, the user agent and headers as attributes | `jumper::Span::current().set(...)` in a middleware, for what the program may show | A setting each, off by default (D-76) |
| The spans that wait when a stop was incomplete | They are lost with the process, and the header says so | A share of the last second of `jumper::run`, which `app.hpp` promises to the log alone (D-47) |
| The numbers of the pool as metrics, and as details of `db` | The fault of an exhausted pool has them | Work in jumper-sql. OpenTelemetry's names for them are still in development (09, SC-21) |
| A port of its own for the management endpoints | The port of the application. `management.server.port` and `management.server.address` stop the start | A design of its own, and a second server in jumper-web (D-79) |
| Details of health only for a caller who is logged in, and roles | `never`, or `always` where no stranger reaches the port | With the login of 0.3 (SEC-07) |
| Health groups of the user's own, `/livez` and `/readyz` | The two groups, and the readiness list | Settings |
| A health check that awaits | A check that blocks, on the plain pool | A second base class |
| Information of the program's own, the facts of the build, and which migrations ran | Three settings under `info.app` | A class for information, and work in jumper-migrate |
| The other endpoints of the Actuator: environment, settings, components, routes, dumps, shutdown, Prometheus | `--jumper-config`, `--jumper-graph` and `--jumper-schema` on the command line. A task dump and a crash report are in the map for later | An endpoint each. Each one that shows a setting needs the login first |
| Logger groups, and a level that outlives the process | One logger at a time. The level in the settings for good | A setting, and a store |
| A database of its own for each test, and a rollback around a whole test | One test database. The three rules at `jumper::TestApplication` (D-81) | Work in jumper-sql: a setting for the schema of every session, or a client that stays on one connection |
| A fake of the database | A driver of the test's own (D-74, S8) | Functions in a header of jumper-test, and no change elsewhere |
| A call of a route with no port | A free port on this computer | A second way to build the server |
| A check that a test lists the same modules as `main` | One module that calls the others, used by both | Not planned |
| Assertions, a helper that waits for a condition, a comparison of JSON | The words of the test framework, `jumper::TestClock`, `jumper::Json` | Not planned |
| A database or a broker in a container that the test starts | It is started outside the test | Tier 3 |

## 3. For the builders: work inside a signed module, with no word in its header

Each line is a function of the library that a builder of these three modules calls. No user sees it.

- **jumper-web.** An observer that hears of every request: when it begins, before every middleware whatever `order()` says, and when
  it ends, with the route, the final status, and what ended it: its handler, its time limit, a stop or its client.
  jumper-telemetry needs it for the server span (OPS-02), and jumper-test for the wait
  before `spans()`.
- **jumper-http.** A place around every outgoing call, which may change the span id that is sent. Without it there is no client span,
  and the called service becomes a child of the server span.
- **jumper-log.** A second place where each line goes, as a value, for `log_lines()`. The names of every logger, for
  `GET /actuator/loggers`. A line that is written whatever the levels are, for the change of a level. The number of dropped lines.
- **jumper-base.** The context carries the state of the span that runs, and `tracestate`, out of sight. `Context::with_trace` with
  another trace id drops the `tracestate`, because it belongs to the old trace.
- **jumper-app.** A component of a starter can read the condition report, for `GET /actuator/conditions`. And the start tells
  jumper-ops which collected classes were built and never asked, as it tells jumper-web (D-61), for `JUMPER-OPS-0003`.
- **jumper-async.** A run on the plain pool that is refused at once when no thread is free, and never waits in the queue, for
  a health check (D-78).
- **jumper-sql.** The check `db` under the condition `jumper::starter("ops")`. The starter registers `management.health.db.enabled`
  with or without `ops` in the list, so that one file of settings serves both. This makes no other key under `management.`
  known: a program without `ops` still passes over the other keys, as it does today (CFG-04).
- **jumper-telemetry itself.** Its field list marks the three endpoint settings as `secret`, so that `--jumper-config` shows
  `******` for them.

## 4. Seen in signed headers, and not asked now

The newcomers and the reviewer met these. None is needed by the three headers. Each is for the next time that its header is
signed anyway.

- `http.hpp` sends the reader of a test to `jumper::HttpServer::url()`. Nothing there is untrue, and row 7 of section 1 shows the
  shorter way in `web.hpp`, where a reader starts.
- The login example of `web.hpp` leaves open only `GET /health`. The three probe names are in `ops.hpp`.
- `async.hpp` shows a store inside `jumper::blocking`. With `jumper::SqlClient` behind that store it compiles and throws when it runs.
- `jumper::with` takes a lambda that returns `jumper::blocking(...)`, and the context then ends before the work begins.
  `Telemetry::span` refuses that lambda.
- `log.hpp` does not state the level that holds without a setting. `jumper::Trace` has no text form.
- `app.hpp`: the sentence for a lambda with captures as a module does not say "captures nothing".
- `http.hpp`: the guesses `answer.json<T>()` and `http.post(url, body)` get only the compiler's own words.
- `log.hpp`: `log.info("stored " + id)` gets only the compiler's own words.
- `config.hpp` does not say whether a file may name a variable of the environment.

## 5. For 0.3

- **TX-08.** A statement through the pool while its request has a transaction open must fail, unless the call says that it runs
  outside. Nothing in these three headers sends a statement inside a request: a health check, an export and a test run with no
  request. So TX-08 asks nothing of them now. Two things for the builder of jumper-tx: the check `db` must count as "outside" when a
  probe arrives while a transaction is open elsewhere, which it does by having no request. And a client of jumper-test that undoes
  the work of a test holds one transaction for the whole test, so every statement of the application is "inside" it: that
  client and TX-08 must be designed together.
- **SEC-07.** With a login, every endpoint but `health` needs a caller who is known (D-79).

## 6. For the owner of the judges

`tests/acceptance/` is not touched here (BD-02). What the first run against a port will meet:

1. The answer for a logger or a metric carries `Content-Disposition` in the original (09, JU-6). This library does not send it (D-80).
2. The port needs `management.endpoint.loggers.access: unrestricted` (D-79), and must ask `jumper::Logs` for its loggers at the start (D-80).
3. The port needs no check of its own for the database: jumper-sql gives `db` (D-78).
4. The two counters of the port get no unit, so that their answers have no `baseUnit` (09, JU-9; D-80).
5. The reader for this library's condition report is `GET /actuator/conditions`, and `--jumper-conditions` before that is built.

- **The cost if we are wrong.** A row of section 2 is needed in 0.1 after all. Then it is added, and the header is signed or reviewed again.
- **What would reopen it.** The thin slice, the first judge run, or a newcomer who stops at one of these rows.
