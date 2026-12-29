# D-77. What does telemetry do when nobody takes its data, and whose trace does it trust?

Proposed 2026-12-29 by the designer of issue #1, stage 2.
The facts behind it are in `docs/research/09-operations-and-test-facts.md`, cited here as 09 with the number of a row.
Not closed: only the owner closes a decision.

Contracts: OPS-03, CTX-05, the last step of APP-02. Cloud rules: CN-04, CN-20, CN-21.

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
- **The cost if we are wrong.** With 2048 places and a batch every five seconds, a service with more than about 400 sampled requests
  a second drops spans while the collector is healthy. The size is a setting, and the count shows it.
- **What would reopen it.** The thin slice under load.

## The stop

- **The proposal.** `jumper::Telemetry` stops in the phase `infrastructure`, last of all, so a span of a stop function still gets
  out. Its stop function sends what waits, once, with what is left of `jumper.stop.timeout` and at most the limit of one batch.
- **After a stop that was incomplete** the stop functions that had not run yet are never called (D-43), and that includes this one.
  What waits is then lost with the process. `jumper::run` gives the log one second at that moment (D-47), and D-47 leaves it to this
  record whether telemetry shares it. *Recommended:* it does. D-82 has the need, because jumper-app must call it.
- **The cost if we are wrong.** The spans of the last seconds before a hard stop are the ones that explain it, and they are the ones
  that are lost.

## No TLS

0.1 has no TLS (`http.hpp`, JUMPER-HTTP-0002). So an address with `https` stops the start, and `otel.exporter.otlp.headers`, which is a secret, crosses the
network in the clear. The header says both, and says where to send instead: to a collector on the same host or in the same pod.
*The price:* a vendor's endpoint on the internet cannot be reached from 0.1 without a collector between.

## A trace from outside

- **The proposal.** A request with a `traceparent` that can be read goes on with that trace, and a header that cannot be read starts
  a new one, never a fault (09, TC-1, TC-2; CN-20). `tracestate` travels with the trace: the library does not read it, keeps 512
  characters at most (09, TC-7), and sends it on unchanged (09, TC-9). Every outgoing call has a span id of its own (09, TC-9).
- **Where `tracestate` lives.** `jumper::Trace` in the signed `context.hpp` has no field for it (D-51 left that open). It needs none: the
  context keeps it out of sight, and no code of a user reads it in 0.1. `Context::with_trace` with another trace id drops it, because
  it belongs to the old trace. That sentence is a need for `context.hpp` (D-82).
- **Whose "sampled" flag counts.** By default the caller's: that is OpenTelemetry's default (09, OT-12, OT-21), and inside a
  cluster it is what makes a trace whole.
  - *The risk.* W3C warns that passing on the flag of public traffic lets a stranger make a service trace everything (09, TC-10).
  - *The options.* 1. Obey the caller by default, and say in the header what to set at an edge: `traceidratio`, which keeps the trace id
    and decides alone. *Recommended.* 2. Ignore the caller's flag by default. Then a trace inside a cluster falls apart unless every
    service is set the other way.
  - *The price of option 1.* A service of 0.1 that stands open on a network and has the default pays for every span that a stranger
    asks for. The programme already says that 0.1 is not fit for an open network.
- **A new trace at the edge,** which drops the caller's trace id too, is not in 0.1 (D-82).
- **What would reopen it.** The security review of 0.3.

## Rows for the map

A row with † is from the designer's memory of Spring, and no page was read for it.

| Spring | Verdict | Jumpercable |
|---|---|---|
| A span processor with a queue; what is dropped is not counted in a documented place † | Change | A counted drop, with a reason: `Telemetry::dropped_spans()` and `jumper.telemetry.span.dropped` |
| An exporter over TLS † | Drop | Not in 0.1. An address with `https` stops the start |
| W3C `traceparent` and `tracestate` are passed on (09, AC-43) | Keep | The same |

## Where it shows

"Sending", "The start and the stop" and "The trace of a request" at the top of `telemetry.hpp`. The last test of
`examples/test-what-was-traced-and-counted.cpp`, and `examples/test-two-services-together.cpp`.
