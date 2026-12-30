# D-77. What does telemetry do when nobody takes its data, and whose trace does it trust?

Proposed 2026-12-29 by the designer of issue #1, stage 2.
The facts behind it are in `docs/research/09-operations-and-test-facts.md`, cited here as 09 with the number of a row.
Closed 2026-12-30.

**The owner's answer, 2026-12-30:** "Ja vir alles, ek teken" (yes to everything, I sign), to sixteen questions with a recommendation each, to the smaller choices
in D-75 to D-83, and to the signature of the headers in pull requests #15 and #16.

- A service follows the trace of its caller by default. `jumper.telemetry.follow-caller: false` switches that off.

Where the text below says "proposal" or "recommended", that is what the owner decided. A claim with † is still from memory: check it before
somebody builds on it.

Contracts: OPS-03, CTX-01, the last step of APP-02. Cloud rules: CN-04, CN-20, CN-21.

## A collector that does not keep up

- **The proposal.** The end of a span is a few writes to memory. Spans wait in a queue with a fixed size, and a span that finds the
  queue full is dropped at once. One batch is on its way at a time. A batch that fails is tried again only as OTLP allows, within one
  time limit for the whole batch (09, OT-4, OT-8), and is then dropped. No request ever waits.
- **Every dropped span is counted,** in `Telemetry::dropped_spans()` and in a counter of the library with the reason. OpenTelemetry's
  own SDK page asks for no such count (09, OT-19). OPS-03 does.
- **The log says it once.** The first batch that fails writes one warning, and the first that arrives afterwards writes one line. A
  collector that is down for an hour does not fill the log.
- **Metrics lose nothing.** They are sums that the process keeps, sent whole each time (09, OT-27). A send that fails is made good by
  the next one.
- **Which clock.** The time limit of a batch is real time: it guards against a network. The delay between batches and the interval
  of the metrics run on the clock of the application, so a test moves them with a `jumper::TestClock`.
- **The cost if we are wrong.** A batch leaves when the delay is over, or as soon as 512 spans wait, and one batch is on its way at
  a time. So the limit is 512 spans for each round trip to the collector, and the queue of 2048 carries the peaks. A collector that
  takes 50 ms for a batch keeps up with about 10000 spans a second. A slower one drops spans while it is healthy. The sizes are
  settings, and the count shows it. The first text of this record said "about 400 requests a second": that was wrong, because it
  forgot the send at 512.
- **What would reopen it.** The thin slice under load.

## The stop

- **The proposal.** `jumper::Telemetry` stops in the phase `infrastructure`, last of all, so a span of a stop function still gets
  out. Its stop function sends the metrics once, and then the spans that wait, and tries nothing twice.
- **The metrics go first.** With an interval of 60 seconds, a stop would otherwise lose up to a minute of sums, and a short program
  would send none. OpenTelemetry's periodic reader sends at shutdown too (09, R2-4 †).
- **It keeps a reserve.** It has what is left of `jumper.stop.timeout` less a tenth of a second, and at most 2 seconds, in real
  time also under a `jumper::TestClock`. The second design said "less half a second". With a request that does not end, the server
  closes its last connections half a second before that time is over (`http.hpp`), and telemetry stops after it. Its share was
  then nothing, at exactly the stops whose last spans matter. A stop function that still runs at the limit is left behind, and the stop is incomplete: exit status 1
  (D-43). The first design took all that was left. A collector that accepts a connection and never answers would then have turned
  every clean deployment into a failed one. `jumper::HttpServer` and the pools keep such a reserve too.
- **After a stop that was incomplete** the stop functions that had not run yet are never called (D-43), and that includes this one.
  What waits is then lost with the process. `jumper::run` gives the log one second at that moment (D-47), and D-47 leaves it to this
  record whether telemetry shares it. *Recommended:* it does not. `app.hpp` promises that second to the log alone, so what waits is
  lost with the process, and the header says so. D-82 lists it among what is left out.
- **The cost if we are wrong.** The spans of the last seconds before a hard stop are the ones that explain it, and they are the ones
  that are lost.

## No TLS

0.1 has no TLS (`http.hpp`, JUMPER-HTTP-0002). So an address with `https` stops the start, and `otel.exporter.otlp.headers`, which is a secret, crosses the
network in the clear. The header says both, and says where to send instead: to a collector on the same host or in the same pod.
*The price:* a vendor's endpoint on the internet cannot be reached from 0.1 without a collector between.

## A trace from outside

- **The proposal.** A request with a `traceparent` that can be read goes on with that trace, and a header that cannot be read starts
  a new one, never a fault (09, TC-1, TC-2; CN-20). `tracestate` travels with the trace: the library does not read it and sends it on
  (09, TC-9). One of more than 512 characters (09, TC-7) loses whole members: first those of more than 128 characters, then from
  the end (09, R2-3 †). The first design said "at most 512 characters" and "unchanged", which cannot both hold. Every outgoing call
  has a span id of its own (09, TC-9).
- **Where `tracestate` lives.** `jumper::Trace` in the signed `context.hpp` has no field for it (D-51 left that open). It needs none: the
  context keeps it out of sight, and no code of a user reads it in 0.1. `Context::with_trace` with another trace id drops it, because
  it belongs to the old trace. That is work for the builder of jumper-base (D-82, section 3).
- **Whose trace counts.** By default the caller's: the trace id and the flag "sampled". That is OpenTelemetry's default
  (09, OT-12, OT-21) and Spring Boot's way, and inside a cluster it is what makes a trace whole.
  - *The risk.* W3C warns that passing on the flag of public traffic lets a stranger make a service trace everything (09, TC-10).
  - *The advice that was wrong.* The first design told an open service to set the sampler `traceidratio`, "which decides alone".
    It does not: a sampler by ratio decides from the trace id (09, R2-5 †), and the caller chose that id. A stranger who sends ids
    that fall below the ratio is still recorded every time. The advice is gone. Of the samplers only `always_on` and `always_off`
    take the choice from a stranger, and they take all or none.
  - *What 0.1 has now.* `jumper.telemetry.follow-caller`, true by default. With `false` the service reads neither `traceparent`
    nor `tracestate` of a request: each request begins a trace of its own, and the sampler decides alone. W3C names this for a gate
    into a safe network (09, TC-10). The calls that the service makes itself still send its own trace on.
  - *The options for the default.* 1. `true`: trust the caller. *Recommended.* It is what Spring Boot and OpenTelemetry do, and a
    trace inside a cluster is whole with no setting. 2. `false`: safe on an open network, and a trace inside a cluster falls apart
    until every service behind the first is set the other way.
  - *The price of option 1.* A service of 0.1 that stands open on a network and keeps the default pays for every span that a
    stranger asks for, and a stranger can also make it record nothing of what he does. The header says so at the setting, and says
    what to set. The programme already says that 0.1 is not fit for an open network.
  - **The owner decided on 2026-12-30:** option 1.
- **What would reopen it.** The security review of 0.3.

## Rows for the map

A row with † is from the designer's memory of Spring, and no page was read for it.

| Spring | Verdict | Jumpercable |
|---|---|---|
| A span processor with a queue; what is dropped is not counted in a documented place † | Change | A counted drop, with a reason: `Telemetry::dropped_spans()` and `jumper.telemetry.span.dropped` |
| An exporter over TLS † | Drop | Not in 0.1. An address with `https` stops the start |
| W3C `traceparent` and `tracestate` are passed on (09, AC-43) | Keep | The same |
| The trace of a caller is followed, with its flag "sampled" † | Keep | The same by default. `jumper.telemetry.follow-caller: false` starts a new trace for every request |
| `OTEL_PROPAGATORS` with names that the program does not have † | Change | A list with `tracecontext` is followed, with one warning that names the rest. A list without it stops the start |

## Where it shows

"The trace of a request", "The start and the stop" and the settings, at the starter in `telemetry.hpp`. The last test of
`examples/test-what-was-traced-and-counted.cpp`, and `examples/test-two-services-together.cpp`.
