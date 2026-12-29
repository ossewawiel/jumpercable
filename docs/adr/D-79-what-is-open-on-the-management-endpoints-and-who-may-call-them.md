# D-79. What is open on the management endpoints, on which port, and who may call them?

Proposed 2026-12-29 by the designer of issue #1, stage 2.
The facts behind it are in `docs/research/09-operations-and-test-facts.md`, cited here as 09 with the number of a row.
Not closed: only the owner closes a decision. This record is about security, and each of its points is a question for the owner.

Contracts: OPS-01, OPS-05, SEC-07 (0.3). Principle P-10. Cloud rules: CN-02, CN-03.

## What is new here

The management endpoints take requests from outside for a purpose that is not the program's own. One of them is an action: it changes
the level of a logger. 0.1 has no login (SEC-07 comes with 0.3). So in 0.1 "who may call" has only two answers: what is switched on,
and who can reach the port.

What a stranger could want from these endpoints:

| Wanted | Through | What stops it in this proposal |
|---|---|---|
| Learn how the service is built | `loggers`, `conditions`, `metrics` | None is served unless the settings name it |
| Read a secret or a setting | An endpoint for the environment or the settings | 0.1 has none |
| Read data of a customer | The text of a fault in a health answer. A value in a metric | A failed check shows a code, never a text. An attribute is what the program chose to record |
| Make the service log everything | A POST to a logger | Off until a second setting allows it |
| Wear the service out | Many calls of `health`, each of which asks the database | A check runs once a second at most (D-78) |
| Take the service out of traffic | Nothing: no endpoint changes readiness | |

## The proposal

1. **Only `health` is served by default.** `management.endpoints.web.exposure.include` names the others. That is Spring Boot's default
   (09, AC-1). An endpoint that is not named has no route: 404 (09, AC-5; JU-3).
2. **`*` is refused.** In Spring Boot it serves everything (09, AC-1). Here it stops the start with `JUMPER-OPS-0001`. With no login, "all"
   should be a list that somebody wrote.
3. **`health` shows a status and nothing else** unless `show-details` is `always`. Spring Boot's default (09, AC-13).
4. **The one action is off by default.** `management.endpoint.loggers.access` is `read-only` unless the settings say `unrestricted`.
   Spring Boot's default is `unrestricted` (09, AC-3). A POST then answers 405 with `allow: GET`. Spring documents no status for
   this case, and its own test takes 404 or 405 (09, AC-4).
5. **The port is the application's by default,** as in Spring Boot (09, AC-8). The endpoints are routes of the web starter, so they pass
   the middleware of the application, as the Actuator passes the filters of a Spring application (09, JU-7).
6. **`management.server.port` gives a port of its own,** which opens before the startup tasks and has none of the application's
   middleware. It cannot be built on the signed `web.hpp` as it stands: D-82 has the need. Until then a value for the setting stops the
   start, with `why` as `port`. A setting that is passed over would leave the endpoints on the public port of a program whose author
   believes that they are elsewhere.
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
- **Point 5 follows Spring Boot** and the first judge. *The price:* a probe on the application's port waits behind the same event loops
  as the traffic. CN-03 asks for an answer within 50 ms at saturation. Liveness and readiness read memory, so the handler is fast.
  The queue before it is not in the hands of this module. And a middleware that asks for a login asks the probes too: the header
  says how to leave them open by name.
  - *Option:* a port of its own by default. Then a probe never meets the traffic, and a program that only lists the starter has a
    second open port that nobody chose. Spring Boot's documentation also warns that a probe on such a port can pass while the main
    port takes nothing (09, AC-11).
- **Point 6: on which address.** `management.server.address` is every address by default, as in Spring Boot (09, AC-8): a kubelet reaches
  a pod by its address, and not by `127.0.0.1`. So the port of its own is no login. It is a door that a network policy can close, which
  the application's port cannot be.
- **Point 2.** *The price:* a file from Spring Boot with `*` stops the start, and the fault says to name the endpoints.

## Does the owner sign these headers?

D-09 says that a module "that handles secrets or untrusted input in a new way joins this list".

- **`ops.hpp`: yes.** It serves requests from outside on paths that the user did not write, it has the one action, and its text is
  where the defaults of this record stand. A change of one default there opens a service.
- **`telemetry.hpp`: yes, recommended.** It sends data out of the process, it holds a secret (`otel.exporter.otlp.headers`), it reads
  `traceparent` and `tracestate` from strangers and passes them on, and it lists what is never sent (D-76, D-77).
- **`test.hpp`: no.** It runs in a test, and takes no input from outside. A fresh agent reviews it.

## What 0.3 changes

With a login (SEC-07): `when-authorized` for details, roles, and a rule that an endpoint other than `health` needs a caller who is
known. The settings of this record stay, and get stricter companions.

## The cost if we are wrong

- If `read-only` annoys more than it protects, the default changes in one place, and that is a change of behaviour under a Spring name
  in the other direction: easy.
- If the port of its own is needed for G1 (CN-03) and the need of D-82 is refused, 0.1 has no such port.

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
| `management.server.port` gives the endpoints a port of their own, and `-1` switches them off (09, AC-8) | Change | In 0.1 any value stops the start with JUMPER-OPS-0001, until jumper-web can serve a second port (D-82, 7a). The header says what the port does then |
| The Actuator passes the filters of the application (09, JU-7) | Keep | The endpoints pass the middleware of the application, on its port |
| With Spring Security, every endpoint but `health` needs a login (09, AC-10) | Drop | 0.1 has no login. SEC-07 comes with 0.3 |
| `/livez` and `/readyz` on the main port (09, AC-11) | Drop | Not in 0.1 |

## Where it shows

"What is open, and who may call", "A port of its own" and "Where this differs from Spring Boot" at the top of
`libs/ops/include/jumper/ops/ops.hpp`. `examples/change-a-log-level-while-running.cpp`.

## Codes

`JUMPER-OPS-0001`, `management_setting_refused`. Details: `key`, `value`, `why`.
