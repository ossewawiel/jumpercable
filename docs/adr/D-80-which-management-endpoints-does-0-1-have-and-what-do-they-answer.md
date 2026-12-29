# D-80. Which management endpoints does 0.1 have, and what do they answer?

Proposed 2026-12-29 by the designer of issue #1, stage 2.
The facts behind it are in `docs/research/09-operations-and-test-facts.md`, cited here as 09 with the number of a row.
Not closed: only the owner closes a decision.

Contracts: OPS-01, OPS-05, the endpoint half of OPS-02. Cloud rule: CN-23.

## The endpoints

- **The proposal.** Five: `health`, `info`, `loggers`, `metrics` and `conditions`, at Spring Boot's paths under `/actuator`, with Spring
  Boot's JSON. The header has the table.
- **The reason.** The map says "Keep" for the Actuator, CN-23 calls its health body the sensible default, and the first judge compares
  the answers byte for byte as JSON (09, JU-1 to JU-5). A probe, a dashboard or a script that knows the one then works with the other.
- **Every answer is `application/json`.** Spring Boot has a media type of its own, with the word "spring" in it (09, AC-7), and
  answers `application/json` to a caller who asks for that, as the judge does.
- **Every refusal is a problem document,** as every refusal of jumper-web is (D-60). Spring Boot answers a 404 of the Actuator with an
  empty body. The first judge lists those cases among the ones where a port must be stricter than Spring, and wants the problem
  document there.
- **The cost if we are wrong.** The shapes are Spring's, so a change of Spring's shapes is a question each time: follow, or stay.

## Loggers

- **The proposal.** The names and the levels are those of `jumper::Logs` (D-45). A GET answers for a logger that code has asked for or
  that has a level of its own, and any other name is 404. A POST sets or clears a level, also for a name that nobody has asked for yet.
  Both are what Spring Boot does with Logback (09, AC-25, AC-26, AC-28; JU-4).
- **The levels** are the six of `jumper::Level`, read in any case (09, AC-27). `FATAL` is 400: jumper-log has no such level, and Logback
  turns it into ERROR in silence. The top logger is `root` in jumper-log, and `ROOT` names it too (09, AC-28).
- **Each change writes a log line,** with the logger, the old level and the new one. An action that anybody on the port can take
  should leave a trace.
- **A change lasts as long as the process.** Nothing writes it to a file.

## Metrics

- **The proposal.** What `jumper::Telemetry` holds, in the Actuator's JSON: `name`, `baseUnit`, `measurements` and `availableTags`, with
  the `tag=name:value` filter (09, AC-29, AC-30; JU-5). An attribute that a filter names is left out of `availableTags`, as in the
  original. A counter is one `COUNT`. A histogram is `COUNT` and `TOTAL`, or `TOTAL_TIME`
  when its unit is `s`.
- **The names are OpenTelemetry's** (D-76): `http.server.request.duration`. Spring Boot's default name is `http.server.requests`, and
  since 4.2 it has the OpenTelemetry names as an option (09, AC-33).
- **No `MAX`.** Micrometer's timer keeps a maximum that decays. An OpenTelemetry histogram has a maximum for each interval of export, which
  is another number. One that looks the same and means something else is worse than none.
- **It needs the telemetry starter.** With `metrics` in the list and no `jumper::starters::telemetry`, the start stops.
- **No Prometheus format.** OTLP is the way out (CN-18).

## Info

- **The proposal.** Three settings, each shown when it is set: `info.app.name`, `info.app.version`, `info.app.description`.
- **The reason.** Spring Boot shows every setting below `info.`, when a second setting switches that on (09, AC-34), and the facts of the
  build from two files that its build tools write. A field list binds named fields, and this library has no build tool. Three names
  cover what a `curl` of `/actuator/info` is for: which version runs here.
- **The cost if we are wrong.** A program wants a fact of its own in `info`: the commit. That needs a class as `HealthCheck` is one, for
  information. An addition.

## Conditions

- **The proposal.** `GET /actuator/conditions` returns the report of `jumper::Application::conditions()`, in this library's own JSON (P-09).
- **The reason.** The probe judge reads Spring Boot's report at that path, and still needs a reader for this library's report. Over
  HTTP it asks a running program, and needs no second start with `--jumper-conditions`.
- **The path is Spring's and the body is not.** The map gets a row.

## What the first judge will find

- **`Content-Disposition`.** Spring MVC adds `inline;filename=f.txt` to an answer whose path ends in a part with a dot, such as the
  name of a logger (09, JU-6). The judge compares headers, so it will blame OPS-05 for a missing one. This library does not send it:
  it is a side effect of Spring MVC, and no client needs it. *A question for the owner of the judge:* leave that header out of the
  comparison. `tests/acceptance/` is not touched here (BD-02).
- **The logger must exist.** The judge reads a logger before anything was logged with it. The port of timewarp asks `jumper::Logs` for
  its loggers at the start.

## What would reopen it

The first judge run against the port. A dashboard that a user points at these endpoints.

## Rows for the map

A row with † is from the designer's memory of Spring, and no page was read for it.

| Spring | Verdict | Jumpercable |
|---|---|---|
| The Actuator's media type (09, AC-7) | Change | `application/json` |
| An unknown part of health, an unknown logger and an unknown metric answer 404 with no body (09, JU-3) | Change | A problem document (D-60) |
| `loggers`: read, set and clear a level (09, AC-25, AC-26, AC-28) | Keep | The same paths, bodies and codes |
| The level `FATAL` (09, AC-27) | Drop | 400. jumper-log has six levels |
| Logger groups (09, AC-25) | Drop | Not in 0.1. `groups` is left out of the answer |
| The top logger is `ROOT` (09, AC-28) | Change | `root`, and `ROOT` names it too |
| `metrics`: names, one metric, the `tag` filter (09, AC-29, AC-30) | Keep | The same JSON, with OpenTelemetry's names |
| The statistic `MAX` of a timer (09, AC-32) | Drop | A histogram has `COUNT` and `TOTAL`, or `TOTAL_TIME` |
| `info` shows every setting below `info.` when `management.info.env.enabled` is true, and the build and git facts (09, AC-34) | Change | Three settings under `info.app`, shown when set |
| `conditions`: the report of the auto-configuration † | Change | The same path, with the report of `jumper::Application::conditions()` |
| `env`, `configprops`, `beans`, `mappings`, `threaddump`, `heapdump`, `shutdown`, `prometheus`, the page at `/actuator` (09, AC-2, AC-35) | Drop | Not in 0.1. The command line has `--jumper-config`, `--jumper-graph` and `--jumper-schema` |
| `Content-Disposition` on an answer whose path ends in a part with a dot (09, JU-6) | Drop | Not sent |

## Where it shows

The table and the sections "Loggers", "Metrics" and "Info" at the top of `libs/ops/include/jumper/ops/ops.hpp`.
`examples/change-a-log-level-while-running.cpp`.
