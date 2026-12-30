# D-79. What is open on the management endpoints, and who may call them?

Proposed 2026-12-29 by the designer of issue #1, stage 2.
The facts behind it are in `docs/research/09-operations-and-test-facts.md`, cited here as 09 with the number of a row.
Closed 2026-12-30.

**The owner's answer, 2026-12-30:** "Ja vir alles, ek teken" (yes to everything, I sign), to sixteen questions with a recommendation each, to the smaller choices
in D-75 to D-83, and to the signature of the headers in pull requests #15 and #16.

- Only `health` is open by default, every other endpoint is named one by one, and `*` is refused.
- The level of a logger is read-only until a setting allows the change.
- One port is enough for 0.1, so the probes have no port of their own (CN-03).
- The owner signs `ops.hpp` and `telemetry.hpp`, and signed them the same day.

Where the text below says "proposal" or "recommended", that is what the owner decided. A claim with † is still from memory: check it before
somebody builds on it.

Contracts: OPS-01, OPS-05, SEC-07 (0.3). Principle P-10. Cloud rules: CN-02, CN-03.

## What is new here

The management endpoints take requests from outside for a purpose that is not the program's own. One of them is an action: it changes
the level of a logger. 0.1 has no login of its own (SEC-07 comes with 0.3). So in 0.1 three things decide who may call: what the
settings switch on, the network in front of the port, and a middleware of the program. The endpoints are routes, so they pass a
middleware as every route does, and a program can ask for a token there. The header says the three in one place, at its top.

What a stranger could want from these endpoints:

| Wanted | Through | What stops it |
|---|---|---|
| Learn how the service is built | `loggers`, `conditions`, `metrics` | None is served unless the settings name it |
| Read a secret or a setting | An endpoint for the environment or the settings | 0.1 has none |
| Read data of a customer | The text of a fault in a health answer. A value in a metric | A failed check shows a code, never a text. An attribute is what the program chose to record |
| Make the service log everything | A POST to a logger | Off until a second setting allows it |
| Hide what he does next | A POST that sets `root`, or `jumper.ops`, to `OFF` | The same setting. And each change writes its line whatever the levels are |
| Fill the memory | A POST for each of a million names of loggers | The service keeps 1000 names that no code asked for. One more is 400 |
| Use the browser of an operator | A page of another site that sends the POST | 415 without `content-type: application/json`, so the browser asks first, and nothing here says yes. DNS rebinding stays open: see below |
| Wear the service out | Many calls of `health`, each of which asks the database | One run of a check at a time, and once a second at most (D-78) |
| Restart the pod, or take it out of traffic, by load | Fill the pool that the probes need | Liveness and plain readiness wait for no pool. A check keeps its last answer for 30 s (D-78) |
| Take the service out of traffic | Nothing: no endpoint changes readiness | |

## The decision

1. **Only `health` is served by default.** `management.endpoints.web.exposure.include` names the others. That is Spring Boot's default
   (09, AC-1). An endpoint that is not named has no route: 404 (09, AC-5; JU-3). That holds for `health` too: a list that leaves
   it out takes the three probes away, and the platform then restarts the pod. The header says so at the setting. The second
   design said "always served" in one place and "no route" in another.
2. **`*` is refused.** In Spring Boot it serves everything (09, AC-1). Here it stops the start with `JUMPER-OPS-0001`. With no login, "all"
   should be a list that somebody wrote.
3. **`health` shows a status and nothing else** unless `show-details` is `always`. Spring Boot's default (09, AC-13).
4. **The one action is off by default.** `management.endpoint.loggers.access` is `read-only` unless the settings say `unrestricted`.
   Spring Boot's default is `unrestricted` (09, AC-3). A POST then answers 405 with `allow: GET`. Spring documents no status for
   this case, and its own test takes 404 or 405 (09, AC-4).
5. **The port is the application's,** as it is by default in Spring Boot (09, AC-8). The endpoints are routes of the web starter, so
   they pass the middleware of the application, as the Actuator passes the filters of a Spring application (09, JU-7).
6. **0.1 has one port.** `management.server.port` and `management.server.address` stop the start with `JUMPER-OPS-0001`, `why` as
   `port`. A setting that is passed over would leave the endpoints on the public port of a program whose author believes that they
   are elsewhere. That holds for the address alone too: an operator who writes `127.0.0.1` there expects closed endpoints.
   The first design described the second port at length, with a public type, and refused it in the same breath. A reader could
   not follow its own security advice, "only with a port of its own". The section, the type `jumper::Management` and the sketch
   are gone. A second port is a new design, when jumper-web can serve one (D-82).
7. **Nothing that an endpoint answers holds** a setting, a secret, the text of a fault or of an exception, a value of an SQL statement,
   or a header or a body of a request.

## The reasons, and the price of each

- **Point 4 is the one place where a Spring name has another default.** *The reason:* a caller who can set a logger to `TRACE` can fill
  the disk, slow the service, and make it write the data of customers into a log that other people read. Spring Boot's
  documentation tells its reader to secure the endpoints before more is exposed (09, AC-9), and Spring Security then closes all but
  `health` (09, AC-10). 0.1 has nothing to put in front. *The price:* one more line in the settings of a
  program that comes from Spring Boot, and a row in the map. The port of timewarp, the first judge, needs that line. The fault that
  the judge plants for OPS-05 sets `read-only` in the original, so the judge already knows the answer of a closed action.
  - *Option:* Spring Boot's default, `unrestricted`. Then exposing `loggers` on the application's port is enough to hand the action to
    everybody who reaches that port.
  - *The advice in the header:* switch it on only where a proxy or a network rule keeps strangers from `/actuator/loggers`.
  - *What stays open with `unrestricted`.* A page in a browser that reaches the port under a host name of its own (DNS rebinding)
    counts as the same site, so the browser asks nobody. 0.1 does not check the `Host` header. The header names this stranger.
  - *The media type.* A POST without `content-type: application/json` is 415. A browser sends `text/plain` to another site
    without asking first, and asks first for JSON (09, R2-7 †). Spring Boot's Actuator also takes JSON only †.
- **Point 5 follows Spring Boot** and the first judge. *The price:* a probe on the application's port waits behind the same event loops
  as the traffic. CN-03 asks for an answer within 50 ms at saturation. Liveness and readiness read memory, so the handler is fast.
  The queue before it is not in the hands of this module. And a middleware that asks for a login asks the probes too. The header
  lists the three names to leave open, `GET /actuator/health`, `GET /actuator/health/liveness` and
  `GET /actuator/health/readiness`, and says what happens otherwise: the platform restarts the pod again and again.
  `examples/run-code-around-every-request.cpp` leaves them open in its login.
- **Point 6.** *The price:* 0.1 has no door that a network policy can close for the endpoints alone. A proxy in front, or a
  middleware of the program, is the only guard for `loggers`. Spring Boot's documentation also warns that a probe on a port of its
  own can pass while the main port takes nothing (09, AC-11).
- **Point 2.** *The price:* a file from Spring Boot with `*` stops the start, and the fault says to name the endpoints.

## The owner signs two of the three headers

D-09 says that a module "that handles secrets or untrusted input in a new way joins this list".

- **`ops.hpp`: yes.** It serves requests from outside on paths that the user did not write, it has the one action, and its text is
  where the defaults of this record stand. A change of one default there opens a service.
- **`telemetry.hpp`: yes.** It sends data out of the process, it holds a secret (`otel.exporter.otlp.headers`), it reads
  `traceparent` and `tracestate` from strangers and passes them on, and it lists what is never sent (D-76, D-77).
- **`test.hpp`: no.** It runs in a test, and takes no input from outside. A fresh agent reviews it.

## What 0.3 changes

With a login (SEC-07): `when-authorized` for details, roles, and a rule that an endpoint other than `health` needs a caller who is
known. The settings of this record stay, and get stricter companions.

## The cost if we are wrong

- If `read-only` annoys more than it protects, the default changes in one place, and that is a change of behaviour under a Spring name
  in the other direction: easy.
- If a port of its own is needed for G1 (CN-03), 0.1 has none, and it is a design of its own.

## CN-03, which 0.1 does not meet in full

In 0.1 the probes answer on the port of the application and on no other. So 0.1 does not meet the half of the cloud rule CN-03
that asks for probes on a port of their own. The other half, an answer within 50 ms under full load, is helped by this: liveness
and plain readiness wait for no pool.

## What would reopen it

The security review of 0.3. The lifecycle part of the probe judge, when it reads a probe during a long start.

## Rows for the map

| Spring | Verdict | Jumpercable |
|---|---|---|
| Only `health` is exposed by default (09, AC-1) | Keep | The same |
| `management.endpoints.web.exposure.include: "*"` exposes everything (09, AC-1) | Change | `*` stops the start. Name each endpoint |
| A list to exclude endpoints (09, AC-1) | Drop | Not in 0.1 |
| `management.endpoint.loggers.access` is `unrestricted` by default (09, AC-3) | Change | `read-only` by default. A POST answers 405 until the settings say `unrestricted` |
| An operation that the access forbids has no route; the status is not documented (09, AC-4) | Change | 405, with `allow: GET` |
| The endpoints are on the application's port by default (09, AC-8) | Keep | The same |
| `management.server.port` gives the endpoints a port of their own, and `-1` switches them off (09, AC-8) | Drop | 0.1 has one port. Any value stops the start with JUMPER-OPS-0001 |
| `management.server.address` (09, AC-8) | Drop | It stops the start too |
| A POST to a logger takes JSON † | Keep | 415 without `content-type: application/json` |
| A level for any name of a logger † | Change | The same, for at most 1000 names that no code asked for. One more is 400 |
| The Actuator passes the filters of the application (09, JU-7) | Keep | The endpoints pass the middleware of the application, on its port |
| With Spring Security, every endpoint but `health` needs a login (09, AC-10) | Drop | 0.1 has no login. SEC-07 comes with 0.3 |
| `/livez` and `/readyz` on the main port (09, AC-11) | Drop | Not in 0.1 |

## Where it shows

"What holds everywhere" at the top of `libs/ops/include/jumper/ops/ops.hpp`, and the endpoints and the settings at its starter.
`examples/change-a-log-level-while-running.cpp`, and the login of `examples/run-code-around-every-request.cpp`.

## Codes

`JUMPER-OPS-0001`, `management_setting_refused`. Details: `key`, `value`, and `why`: `wildcard`, `endpoint`, `access`, `details`,
`member`, `telemetry` or `port`.
