# D-76. Which names and settings does telemetry use, and what does it send?

Proposed 2026-12-29 by the designer of issue #1, stage 2.
The facts behind it are in `docs/research/09-operations-and-test-facts.md`, cited here as 09 with the number of a row.
Closed 2026-12-30.

**The owner's answer, 2026-12-30:** "Ja vir alles, ek teken" (yes to everything, I sign), to sixteen questions with a recommendation each, to the smaller choices
in D-75 to D-83, and to the signature of the headers in pull requests #15 and #16.

- Every trace is recorded by default, as OpenTelemetry does. Spring Boot records a tenth.
- The program does not start with a setting of telemetry that 0.1 cannot follow, such as `https` or gRPC. `otel.propagators` is the one exception, as described below.

Where the text below says "proposal" or "recommended", that is what the owner decided. A claim with † is still from memory: check it before
somebody builds on it.

Contracts: OPS-02, OPS-04. Cloud rules: CN-16, CN-17, CN-18, CN-20.

## The names of what is recorded

- **The proposal.** The names are those of OpenTelemetry's semantic conventions, version 1.46.0, and only what is stable there. Every
  batch carries that version as its schema URL (09, SC-1). The version is a constant of the library, and a newer one is a release.
- **A request** has a span of the kind SERVER, named by its route, and a point in `http.server.request.duration` (09, SC-2, SC-12).
  **A call of another service** has a span of the kind CLIENT and a point in `http.client.request.duration` (09, SC-11, SC-13).
- **The reason.** The map already says "OpenTelemetry names and types directly", and CN-17 asks for stable attributes only. Spring Boot
  itself offers these names since 4.2 (09, AC-33).
- **A method that nobody knows.** The server takes any token as a method and answers 405. The conventions know ten methods, and
  say that any other MUST be `_OTHER`, with a span name that begins with `HTTP` (09, SC-7). The header follows that, and does not
  record the method as sent. Otherwise 2000 invented methods fill the 2000 sets of `http.server.request.duration`, and a real route
  that is first seen later falls into the overflow set until a restart.
- **HEAD.** jumper-web gives a HEAD request the context name of its GET route. The span is `HEAD /orders/{id}`: the method as it
  came, and the route.
- **Where the span begins.** Before every middleware of the program, whatever `order()` says. A login with a lower order would
  otherwise answer 401 with no span, which breaks OPS-02.
- **A request that was ended.** When `server.request-timeout`, a stop or the client ends the work, the server sends its 503 after
  the work has ended (`http.hpp`). The span and the point of that request have no status. The header says so. The final status needs
  the observer of D-82. Ended by its time limit or by a stop, the request is an error, with `error.type` as `timeout` or `stopped`:
  its caller gets a 503, and "a failed request shows as failed" must hold. Ended by its client, it is none: nobody got an answer,
  and nothing of the service failed.
- **Who sends.** Every batch has `service.name`, `telemetry.sdk.name` as `jumpercable`, `telemetry.sdk.language` as `cpp` and
  `telemetry.sdk.version` (09, R2-1 †).
- **What is left out on purpose.** The conventions list more attributes than the header sends:
  - `url.query` is "required when there is one" (09, SC-4). It is not sent, and `url.full` of a client span ends before the `?`
    (09, SC-11). A query can hold a token or a search for a person. The conventions ask to scrub what can be recognised (09, SC-8), and
    this library cannot recognise it.
  - `client.address`, `user_agent.original` and the address of the peer are "recommended" (09, SC-5). They are not sent: an address is
    personal data in many places.
  - Headers, bodies and their sizes are "on request" or in development (09, SC-6). 0.1 has no setting for them.
- **The cost if we are wrong.** A dashboard that groups by the query, or by the caller, finds nothing. Each attribute is one setting
  to add, with a default of off.
- **The library's own metrics** have names of this library: `jumper.telemetry.span.dropped`, and `jumper.log.dropped` when jumper-log
  gives the number (D-82). OpenTelemetry's names for an SDK's own metrics are all in development (09, SC-29), and CN-17 keeps those out.
- **What would reopen it.** A stable version of the SDK metrics. A judge that reads an attribute which is left out.

## The settings

- **The proposal.** The settings are OpenTelemetry's environment variables, as keys in small letters with dots: `otel.exporter.otlp.endpoint`
  for `OTEL_EXPORTER_OTLP_ENDPOINT`. The rule of every setting (CFG-02) then reads the standard variable with no table and no second
  name. A bare number is milliseconds in both worlds (09, OT-8, OT-15).
- **The options.**
  1. OpenTelemetry's names as keys. *Recommended.* CN-18 holds by construction. One name for each thing, in a file and in the
     environment. OpenTelemetry's Java agent does the same (09, OT-28 †).
  2. Spring Boot's keys under `management.`. They changed between 4.0 and 4.2 (09, AC-41), and Spring Boot needs a table to map the
     standard variables onto them (09, AC-42). A name that Spring keeps moving is a poor promise (D-28).
  3. Keys of our own under `jumper.telemetry`, and a table. Two names for each thing, and a table to keep.
- **The defaults are OpenTelemetry's**, because the names are: the exporter is on, to `http://localhost:4318` (09, OT-6), and every trace
  is sampled unless the caller says no (09, OT-12). Spring Boot samples a tenth (09, AC-39). *The price:* a service that lists the starter
  and has no collector beside it tries to send, fails, counts, and writes one warning. A busy service sends ten times what the same
  service sends under Spring Boot, until somebody sets `otel.traces.sampler`.
- **A value that 0.1 cannot follow stops the start,** with `JUMPER-TELEMETRY-0001`. OpenTelemetry tells an SDK to log a warning and to go
  on (09, OT-18). Here a wrong value is a fault like any other wrong setting (CFG-04, CFG-05): a ratio that was mistyped must not turn
  into "send everything" in silence. `grpc`, an address with `https` and a wrong ratio stop the start. *The price:* a platform that
  sets `OTEL_EXPORTER_OTLP_PROTOCOL=grpc` for every pod stops this program, until the variable is set otherwise for it. *The option:*
  warn and go on, as OpenTelemetry says. Then the program sends Protobuf over HTTP to a port that expects gRPC, every batch fails,
  and one warning says so.
- **`otel.propagators` is the one exception.** `tracecontext,baggage` is OpenTelemetry's own default, and many platforms set it for
  every pod. A list that contains `tracecontext` is followed as far as 0.1 can: the other names are left out, and one log line at
  `warn` names them at the start. The trace still travels, and nothing that was promised to a caller is lost in silence. A list
  without `tracecontext` stops the start: the service would break every trace that passes through it.
- **A variable that has no setting here is passed over,** as every unknown variable of the environment is (CFG-04):
  `OTEL_LOGS_EXPORTER`, `OTEL_BSP_EXPORT_TIMEOUT`, `OTEL_EXPORTER_OTLP_TRACES_HEADERS`. The same key in a file stops the start, as
  every unknown key does. The first design said that a platform which sets the standard variables needs nothing more. That was
  untrue, and the sentence is gone: the header lists the settings that count.
- **An empty value counts as not set,** as OpenTelemetry says for its variables (09, OT-18).
- **The headers.** `otel.exporter.otlp.headers` is a list of `key=value`. A pair is split at its first `=`, so a Basic login that
  ends in `=` is whole. The value is decoded from `%XX`, as the W3C Baggage form that OpenTelemetry names for it says (09, R2-2 †).
- **An endpoint is never shown whole.** An address can hold a key in its path or in its query. A fault and a log line show the
  scheme, the host and the port. `--jumper-config` shows `******`: `app.hpp` knows only the value or `******` for that output, so
  the endpoint is a secret there. An address with a user in it stops the start, as `sql.hpp` refuses one. The headers are `******`
  everywhere.
- **What 0.1 cannot follow:** any protocol but `http/protobuf` (09, OT-9), compression, an address with `https` (0.1 has no TLS: JUMPER-HTTP-0002),
  log lines over OTLP, baggage and B3.
- **One key does not fit the rule of the settings.** `otel.traces.sampler` is a value, and `otel.traces.sampler.arg` lies below it. A
  field list binds a struct, where one name is either a value or a struct. In a YAML file the two cannot be nested either. The
  header tells the user to write both keys whole, each on a line of its own. `config.hpp` says now that a file may hold a
  key with dots (D-82, row 2). The builder reads the two keys by their whole names.
- **Which sampler is "one in ten".** A newcomer took `traceidratio`, and so cut the traces of his callers in pieces. The header now
  says what each name does, and that "one in ten of what begins here" is `parentbased_traceidratio` with 0.1.
- **The cost if we are wrong.** A Spring user looks for `management.tracing.sampling.probability` and finds nothing. The map has the rows.
- **What would reopen it.** OpenTelemetry's declarative configuration file (stable in part) becomes the usual way.

## Log lines

- **The proposal.** Nothing new. jumper-log writes `trace_id` and `span_id` into every line from the context (D-45), with the names and
  the form that OpenTelemetry gives for JSON logs (09, SC-26). With this starter the span id is that of the innermost span.
- **0.1 sends no log lines over OTLP.** They go where jumper-log writes them, and a collector reads that. `otel.logs.exporter` is no
  setting. OpenTelemetry's default for it is `otlp` (09, OT-14): this is a difference, and the header names it.

## Rows for the map

A row with † is from the designer's memory of Spring, and no page was read for it.

| Spring | Verdict | Jumpercable |
|---|---|---|
| `http.server.requests` as the metric of a request, and OpenTelemetry's names as an option since 4.2 (09, AC-33) | Change | `http.server.request.duration` and the other stable names, always |
| `management.tracing.sampling.probability`, a tenth by default (09, AC-39) | Change | `otel.traces.sampler` and `otel.traces.sampler.arg`. Everything is sampled unless the caller says no |
| `management.opentelemetry.*` and `management.otlp.*` (09, AC-41) | Change | OpenTelemetry's own names, as `otel.*` |
| A part of the `OTEL_` variables is mapped to Spring Boot's settings (09, AC-42) | Change | Each variable is the setting itself |
| A log line carries `traceId` and `spanId` (09, AC-40) | Change | `trace_id` and `span_id` (D-45; 09, SC-26) |
| B3 headers are read beside W3C (09, AC-43) | Drop | W3C only |
| Log lines over OTLP † | Drop | Not in 0.1 |
| Baggage † | Drop | Not in 0.1. `otel.propagators` with `baggage` beside `tracecontext` gives one warning at the start |
| A method that the server does not know is a tag as sent † | Change | `_OTHER`, and a span name that begins with `HTTP` (09, SC-7) |

## Where it shows

The starter in `libs/telemetry/include/jumper/telemetry/telemetry.hpp`, and `examples/test-what-was-traced-and-counted.cpp`.

## Codes

`JUMPER-TELEMETRY-0001`, `telemetry_setting_refused`. Details: `key`, `value` and `why`: `tls`, `address`, `protocol`,
`compression`, `exporter`, `sampler`, `ratio`, `propagator`, `pairs` or `batch`. `value` is `******` for the headers, and the
scheme, host and port of an endpoint.
