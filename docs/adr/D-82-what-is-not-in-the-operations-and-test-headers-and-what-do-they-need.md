# D-82. What is not in the operations and test headers, and what do they need?

Proposed 2026-12-29 by the designer of issue #1, stage 2.
The facts behind it are in `docs/research/09-operations-and-test-facts.md`, cited here as 09 with the number of a row.
Not closed: only the owner closes a decision.

Stage 2 gives three headers: `<jumper/telemetry/telemetry.hpp>`, `<jumper/ops/ops.hpp>` and `<jumper/test/test.hpp>`. Each name in them has an
example, a sketch or a contract behind it. What follows is left out on purpose. Each row says what a user does today and what it costs
to add the thing later. Every row is an addition, unless the row says otherwise.

## 1. Left out of the three headers

| Left out | What a user does today | What it costs to add later |
|---|---|---|
| A span and a duration for each SQL statement | The span of the request covers the statement. A span of the program's own goes around the call | Need S3 in section 3. Then nothing in `telemetry.hpp` |
| A span and a point for an answer that the server makes before any middleware runs | Nothing. Such a request is in no trace and in no duration | Need 7b in section 2 |
| A gauge, an up-down counter, an instrument with a callback | A histogram that records the value each time it changes | One function of `jumper::Telemetry` each |
| Bounds of a histogram, and a description of an instrument | The unit `s` for a duration, and the default bounds otherwise | One more argument each |
| A span that is started and ended by hand, a link between spans, an event of a span | A span is the scope of its code (D-75) | A handle with `end()` |
| `traceparent` and `tracestate` for a message that leaves by another way than HTTP | The 55 characters, written by hand from `jumper::Context::current().trace()`. `tracestate` cannot be reached | Two functions |
| A new trace at the edge of a network, which drops the caller's trace id | A proxy in front removes the header. `traceidratio` takes the caller's "sampled" flag away (D-77) | One setting |
| Log lines over OTLP | The standard output, which a collector reads | A third exporter |
| TLS, gRPC, JSON and compression for the exporter | A collector on the same host or in the same pod | More values of settings that exist. TLS waits for jumper-net |
| Baggage and B3 | Nothing | More values of `otel.propagators` |
| The query, the address of the caller, the user agent and headers as attributes | `jumper::Span::current().set(...)` in a middleware, for what the program may show | A setting each, off by default (D-76) |
| The numbers of the pool as metrics | The fault of an exhausted pool has them | Need S1. OpenTelemetry's names for them are still in development (09, SC-21) |
| The check `db` with no code | Six lines: `examples/sketches/ops.cpp`, sketch 4 | Need S2. Then nothing in `ops.hpp` |
| A port of its own for the management endpoints | The port of the application | Need 7a. The header already says what the port does |
| Details of health only for a caller who is logged in, and roles | `never`, or `always` on a port that only operators reach | With the login of 0.3 (SEC-07) |
| Health groups of the user's own, `/livez` and `/readyz` | The two groups, and the readiness list | Settings |
| A health check that awaits | A check that blocks, on the pool for such calls | A second base class |
| Information of the program's own, the facts of the build, and which migrations ran | Three settings under `info.app` | A class for information, and need S6 |
| The other endpoints of the Actuator: environment, settings, components, routes, dumps, shutdown, Prometheus | `--jumper-config`, `--jumper-graph` and `--jumper-schema` on the command line. A task dump and a crash report are in the map for later | An endpoint each. Each one that shows a setting needs the login first |
| Logger groups, and a level that outlives the process | One logger at a time. The level in the settings for good | A setting, and a store |
| A database of its own for each test | One test database, and work between `begin` and `rollback` on a kept connection: `examples/test-against-a-database.cpp`. Code that takes `jumper::SqlClient&` and commits leaves its rows, so the test removes them or uses new keys | Need S5, in one of its two forms |
| A fake of the database | A driver of the test's own (D-74, S8) | Functions in a header of jumper-test, and no change elsewhere |
| A call of a route with no port | A free port on this computer | A second way to build the server |
| Assertions, a helper that waits for a condition, a comparison of JSON | The words of the test framework, `jumper::TestClock`, `jumper::Json` | Not planned |
| A database or a broker in a container that the test starts | It is started outside the test | Tier 3 |

## 2. What the headers need from a signed header

No signed header is changed here. Each row says what is asked, who needs it, and what happens without it. The rows 4 to 7 ask for a
function of the library and for no new name in a header. They are here because the builder of the signed module must write it.

| # | Asked | Who needs it | Without the change |
|---|---|---|---|
| 1 | `context.hpp`: one sentence at `Context::with_trace`. The context carries `tracestate` out of sight, and a new trace id drops it | jumper-telemetry (CN-20) | The rule stands only in `telemetry.hpp`. Nothing breaks |
| 2 | `config.hpp`: a key that is a value and has a key below it. `otel.traces.sampler` and `otel.traces.sampler.arg` are OpenTelemetry's two names (09, OT-12) | jumper-telemetry (CN-18) | The builder of telemetry reads the two keys by their whole names. If the binder cannot, a sampler by ratio stops the start, and never samples everything in silence |
| 3 | `container.hpp` and `app.hpp`: the sentence of the compiler for a collected class with a hidden base names only `jumper::Middleware`. And the start must tell a second module which of its classes was built and never asked, as it tells jumper-web (D-61) | jumper-ops, for `jumper::HealthCheck` | A wrong health check gets a sentence about a middleware. A forgotten `.as<jumper::HealthCheck>()` is not found, and the check is never asked |
| 4a | jumper-app: after a stop that was incomplete, telemetry gets a share of the last second of `jumper::run`, as the log does (D-47) | jumper-telemetry (APP-02) | The spans that wait are lost with the process, uncounted |
| 4b | jumper-app: a component of a starter can read the condition report of its application | jumper-ops, for `GET /actuator/conditions` | That endpoint is not served. `--jumper-conditions` still prints the report |
| 5a | jumper-log: the number of dropped lines, readable by another module (D-45) | jumper-telemetry, for `jumper.log.dropped` | No such metric |
| 5b | jumper-log: the names of every logger | jumper-ops, for `GET /actuator/loggers` | The list is not served. One logger by its name is, through `jumper::Logs::levels` |
| 5c | jumper-log: a second place where each line goes, as a value | jumper-test, for `log_lines()` | The test reads the standard output as text |
| 6 | jumper-http: a place around every outgoing call, which may change the span id that is sent | jumper-telemetry (OPS-02, CTX-05) | No client span and no `http.client.request.duration`. The called service becomes a child of the server span |
| 7a | jumper-web: routes of a starter on a second server, in an earlier phase, without the application's middleware (D-64 named it) | jumper-ops (CN-03) | No port of its own in 0.1. `management.server.port` stops the start |
| 7b | jumper-web: the server tells an observer about an answer that it made itself, before any middleware | jumper-telemetry (OPS-02 says "every request") | Those requests have no span and no point. The header says so |
| 7c | jumper-web: the number of requests in work | jumper-test, for the wait before `spans()` | The test waits a fixed time |

## 3. What the headers need from the headers of stage 1

Stage 1 is not signed yet, and its headers are not changed here. D-74, section 3, named these needs. This is what stage 2 found.

| # | Asked | Who needs it | Without the change |
|---|---|---|---|
| S1 | The numbers of the pool: open, in use, waiting, the limit | jumper-ops, as details of `db` | No details |
| S2 | The starter of jumper-sql adds a `jumper::HealthCheck` with the name `db` when the starter `ops` is in the list. jumper-ops is a tier below and cannot know the client (D-78). `jumper::HealthCheck` needs one include and nothing to link | jumper-ops (the first judge: 09, JU-1) | A program writes the check: six lines |
| S3 | A span of the kind CLIENT and a point in `db.client.operation.duration` for each statement, with the text and never a value (09, SC-15 to SC-20) | jumper-telemetry (OPS-02) | A statement is inside the span of its request, and has none of its own |
| S5 | A database for a test, in one of two forms. A setting for the schema of every session, which the PostgreSQL address has no parameter for today. Or a client that gives every statement the same connection | jumper-test | The row "A database of its own" in section 1 |
| S6 | Which migrations ran | jumper-ops, for `info` | `info` does not show them |
| S7 | A log line for a slow statement | Operations | None |

## 4. For 0.3

- **TX-08.** A statement through the pool while its request has a transaction open must fail, unless the call says that it runs
  outside. Nothing in these three headers sends a statement inside a request: a health check, an export and a test run with no
  request. So TX-08 asks nothing of them now. Two things for the builder of jumper-tx: the check `db` must count as "outside" when a
  probe arrives while a transaction is open elsewhere, which it does by having no request. And a client of jumper-test that undoes
  the work of a test (S5) holds one transaction for the whole test, so every statement of the application is "inside" it: that
  client and TX-08 must be designed together.
- **SEC-07.** With a login, every endpoint but `health` needs a caller who is known (D-79).

## 5. For the owner of the judges

`tests/acceptance/` is not touched here (BD-02). Four things that the first run against a port will meet:

1. The answer for a logger or a metric carries `Content-Disposition` in the original (09, JU-6). This library does not send it (D-80).
2. The port needs `management.endpoint.loggers.access: unrestricted` (D-79), and must ask `jumper::Logs` for its loggers at the start (D-80).
3. The port needs a check `db` of its own until S2 is met (D-78).
4. The reader for this library's condition report can be `GET /actuator/conditions` once need 4b is met, and `--jumper-conditions` before.

- **The cost if we are wrong.** A row here is needed in 0.1 after all. Then it is added, and the header is signed or reviewed again.
- **What would reopen it.** The thin slice, the first judge run, or a newcomer who stops at one of these rows.
