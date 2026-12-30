# D-78. What is a health check, and what do liveness and readiness answer?

Proposed 2026-12-29 by the designer of issue #1, stage 2.
The facts behind it are in `docs/research/09-operations-and-test-facts.md`, cited here as 09 with the number of a row.
Closed 2026-12-30.

**The owner's answer, 2026-12-30:** "Ja vir alles, ek teken" (yes to everything, I sign), to sixteen questions with a recommendation each, to the smaller choices
in D-75 to D-83, and to the signature of the headers in pull requests #15 and #16.

- A health answer may be up to 30 seconds old while no thread of the plain pool is free.
- 0.1 has no startup endpoint (CN-02).

Where the text below says "proposal" or "recommended", that is what the owner decided. A claim with † is still from memory: check it before
somebody builds on it.

Contracts: OPS-01, the first step of APP-02. Cloud rules: CN-02, CN-03, CN-23.

## Liveness and readiness

- **The proposal.** Both are the states that the application keeps itself: `jumper::Availability` in `app.hpp`. The probe reads a value from
  memory and answers. Liveness never runs a check and never calls another system, and no setting can change that.
- **The reason.** OPS-01 says "never". Spring Boot lets a setting put any indicator into the liveness group, and its documentation
  advises against it (09, AC-17). A setting that can break a contract is one that somebody sets. So
  `management.endpoint.health.group.liveness.include` is no setting here, and a file that has it stops the start as any unknown key does.
- **Readiness reflects the checks that the settings declare, and no others:**
  `management.endpoint.health.group.readiness.include: readinessState,db`. That is Spring Boot's key with Spring Boot's meaning
  (09, AC-17), and its default is Spring Boot's too: no check. The first judge holds both sides to that: with the database stopped,
  readiness stays 200 (09, JU-2), and a build that follows the database there is a planted fault.
- **The options for "declare".**
  1. Spring Boot's setting. *Recommended.* An operator can take a check out of readiness in an incident, without a build. A program that
     comes from Spring keeps its file.
  2. In code: a function of the check that says "I count for readiness". Typed, and beside the check. An operator cannot change it.
  3. Both. Two places that can disagree.
  *The price of option 1:* a name in a file must match the `name()` of a class. A name that no check has stops the start with
  `JUMPER-OPS-0001`, before a port opens, as Spring Boot does (09, AC-18). `--jumper-check` cannot find it: the name comes from the
  virtual `name()` of an object, and `check()` builds nothing (`app.hpp`). So a wrong name passes CI and stops the pod at its start.
  The header says so at the code. Every other fault of these settings is found by `--jumper-check`.
- **`readinessState` stays in the list.** A list without it stops the start. Spring Boot allows such a list, and readiness then no
  longer follows a stop. Nobody wants that, and a typo gives it. The map has the row.
- **During a start and a stop.** Readiness answers `OUT_OF_SERVICE`, which is 503 (09, AC-12, AC-16), as the first step of a stop, and the
  port answers for `jumper.stop.delay` after that (APP-02). Nothing answers before the start has ended, because the port opens last
  (D-43).
- **There is no startup endpoint.** CN-02 asks for three endpoints: startup, liveness and readiness. 0.1 has the last two, so it does not
  meet that part. A platform points its startup probe at `/actuator/health/liveness`, which answers once the port is open.
- **The probes need no pool.** Liveness, and readiness without a named check, are answered on the event loop. A plain handler gets
  503 when the plain pool is full (`async.hpp`), and a 503 from liveness under load would restart the pod, which makes the load worse.

## A health check

- **The proposal.** A class that derives from `jumper::HealthCheck`, with `name()` and `check()`, added with `.as<jumper::HealthCheck>()`.
  `check()` returns a `jumper::Health`: one of four statuses, and details.
- **Not Spring's name.** Spring calls it `HealthIndicator`. Four behaviours differ, so the name does too (D-28):
  - *The name* is what `name()` returns. Spring takes the name of the component without an ending (09, AC-20). A C++ class has no such name.
  - *A check that throws is `DOWN`,* always. In Spring only the usual base class catches (09, AC-21).
  - *The text of the exception is not shown.* Spring puts the class and the message into the detail `error` (09, AC-21). Here the
    detail is the code of a `jumper::Error`, or the word `exception`, `timeout` or `no_thread`. `Health::down(failure)` does not compile, and the
    sentence of the compiler says why. This is the "text of a fault" that must not leave the process.
  - *A time limit, side by side, and an answer that is used again.* Spring runs the indicators one after another, with no limit, each
    time (09, AC-22, AC-23, AC-24). Here a check has `jumper.health.timeout`, 2 s, the checks run beside each other, and an answer
    is used again for `jumper.health.cache`, 1 s.
- **Which pool.** A check runs on the plain pool, the pool of the plain handlers (`jumper.async.plain.threads`). The first design
  said "the pool for calls that block". `jumper::HttpClient` and `jumper::SqlClient` throw JUMPER-ASYNC-0002 on the blocking pool
  (`http.hpp`, `sql.hpp`), so the header's own example, a check that calls another service, would have answered `DOWN` every time.
  A plain handler may call both clients, and a check is the same kind of code.
- **One run, and callers that wait.** One check has one run at a time. While it is on its way, every caller waits for that run, and
  no second one starts. A run that is still going at its limit is `DOWN` for every caller, at once, until it has returned. So a
  check that hangs holds one thread and no more.
- **A busy pool.** When no thread of the plain pool is free, the run does not start and does not wait in the queue. The check
  then keeps its last answer for as long as that answer is younger than `jumper.health.max-age`, 30 s. Past that, and with no
  answer yet, it is `DOWN` with `no_thread`.
  - *Why not the queue.* A pool is full only when its 200 threads and its 100 places are both used up (`async.hpp`). With 200
    handlers that wait on something slow, a run would sit in the queue. Either its limit of 2 s counts there, and load alone makes
    the check `DOWN` with `timeout`. Or it does not, and the probe waits with no bound.
  - *Why not `DOWN` at once.* A peak of load fills the pool for seconds. `DOWN` then takes the pod out of traffic, the other pods
    get its share, and they fill too.
  - *Why not the old answer for ever.* A database that is gone makes every handler wait, so the pool stays busy, and the check that
    would say so never runs. After 30 seconds the answer says it.
  - *The number.* A Kubernetes probe with the usual period of 10 s and three failures takes a pod out after 30 s (09, R2-9 †). The age is of
    the same size, so a pool that stays busy shows within about a minute. It is a setting.
  - *The price.* For up to 30 seconds `/actuator/health` can say `UP` for something that is down. Liveness and plain readiness do
    not depend on it.
- **The limit, from inside.** A call of `jumper::HttpClient` or of `jumper::SqlClient` in a run ends at the limit with
  `jumper::Cancelled`, which is no exception of the standard library. The word for the caller is `timeout`, as for a run that is
  still going at the limit.
- **The probe of the platform.** Kubernetes gives a probe one second unless it is told otherwise (09, R2-11 †), and a check may
  take two. A named check that needs between one and two seconds then fails the probe although it is `UP`. The header says at the
  setting: give the probe a longer time limit than `jumper.health.timeout`.
- **Readiness in code.** `jumper::Availability::readiness()` and its listeners do not follow a check. Only the endpoint does. The
  state of the application stays what the application itself said, and a check that flaps does not fire listeners.
- **A check that nothing names.** A check that is added and not named for readiness changes `/actuator/health` and nothing else.
  A newcomer called that the likeliest real mistake: the pod stays in traffic, and nothing warns. So the start writes one log line
  at `info` with the checks that readiness does not follow. It is no warning, because for most checks it is right, and the check
  `db` is in that line by default, as in Spring Boot.
- **Real time.** The limit, the cache and the age are real time, also under a `jumper::TestClock`. They guard against a system that
  hangs, and a test clock that stands still must not make them endless.
- **A stop.** A run that has not returned at the end of the stop makes the stop incomplete (JUMPER-APP-0003), as any work that
  outlives a stop does.
- **For the builder.** A run belongs to the component and not to the request that asked first. It runs under a context of its own,
  with the limit and without the deadline of any request. Otherwise the first caller's time limit ends the run for all who wait.
- **Why an answer is used again.** `/actuator/health` is open to whoever reaches the port, and each call would run a statement on
  the database. A caller could spend the pool with nothing but GET requests. With the default, one check runs once a second at most.
  *The price:* a probe can be a second late. With a cache of 0 no answer is used again, and callers that wait together still share
  one run.
- **A detail is JSON in every locale.** A number is its shortest text that reads back the same (`std::to_chars`). An infinite one
  and one that is no number are texts in quotes. The first design used `std::to_string`: it wrote `nan` without quotes, `0,250000`
  under a German locale and `0.000000` for a ten-millionth.
- **`with` returns a new answer.** `health.with("free", 3); return health;` lost the detail in silence. `jumper::Health` is now
  `[[nodiscard]]` with a sentence, as `jumper::Request` is.
- **A forgotten `.as<...>()`** stops the start with `JUMPER-OPS-0003`, as a forgotten middleware does (D-61). The container already
  finds such classes, by the base class that `jumper::Middleware` uses too.
- **The statuses and the HTTP codes** are Spring Boot's (09, AC-12): `DOWN` and `OUT_OF_SERVICE` are 503, `UP` and `UNKNOWN` are 200.
  CN-23 calls that body the sensible default.
- **`jumper::Health` and `jumper::HealthCheck` are whole in the header,** with no function in the library. A module of a higher tier can
  then give a check with one include and nothing to link.

## The check `db`

- **The question.** Spring Boot gives a check for the database with no code (09, AC-19), and the first judge expects `/actuator/health`
  to answer 503 while the database is stopped (09, JU-1). jumper-ops is in tier 1 and jumper-sql in tier 2, so jumper-ops cannot
  know `jumper::SqlClient`.
- **The proposal.** The check is in 0.1, and jumper-sql gives it: its starter adds a `jumper::HealthCheck` with the name `db` under the
  condition `jumper::starter("ops")`, which `container.hpp` has. It makes one round trip to the database over a connection of the
  pool: a statement that reads nothing, or the driver's own cheaper way (D-74, S2). It has no details: the name of a host or of a
  database is not for whoever asks.
- **How to switch it off.** `management.health.db.enabled: false`, which is Spring Boot's key (09, R2-8 †).
- **A check of the program's own with the name `db`.** Beside the library's it stops the start with `JUMPER-OPS-0002`, `twice`, and
  the fault names both classes. The user switches the library's off, or gives the own check another name. The options were: the
  user's check wins in silence, or the library's does. Both hide a check that somebody wrote.
- **What it needs.** The header of the starter is the signed `sql.hpp`. The sentence stands there now, and the owner signed it (D-82, row 1).
  Without that sentence the check still works, because `ops.hpp` describes it, and a reader of `sql.hpp` alone does not learn of it.

## The cost if we are wrong

A user wants the answer of a check for every single call, or wants a check that awaits. The first is a setting (`jumper.health.cache: 0`).
The second is a second base class, which is an addition.

## What would reopen it

The lifecycle part of the probe judge. A platform whose probes come more often than once a second.

## Rows for the map

A row with † is from the designer's memory of Spring, and no page was read for it.

| Spring | Verdict | Jumpercable |
|---|---|---|
| The groups `liveness` and `readiness`, on by default, each with its own state (09, AC-16) | Keep | The same paths, the same statuses, the same codes |
| `management.endpoint.health.group.readiness.include` (09, AC-17) | Change | The same key and the same default. A list without `readinessState` stops the start |
| `management.endpoint.health.group.liveness.include` (09, AC-17) | Drop | No such setting. Liveness never includes a check (OPS-01) |
| `HealthIndicator`, named by its component (09, AC-20) | Change | `jumper::HealthCheck`, named by its `name()` |
| An indicator that throws: `DOWN` only with the usual base class, and the message of the exception as a detail (09, AC-21) | Change | Always `DOWN`. The detail is a code or one word, never a text |
| Indicators run one after another, with no time limit and no cache (09, AC-22, AC-23, AC-24) | Change | Side by side on the plain pool, 2 s each, one run at a time. An answer is used again for 1 s, and for at most 30 s while no thread of the pool is free |
| The indicator `db` with no code, with details of the database (09, AC-19) | Change | The check `db` from jumper-sql when `ops` is listed. No details |
| `management.health.db.enabled` (09, R2-8 †) | Keep | The same |
| Groups of the user's own, and a path for a group on the main port † | Drop | Not in 0.1 |
| `show-details: when-authorized` (09, AC-13) | Drop | Not in 0.1: there is no login. `never` and `always` |

## Where it shows

`jumper::Health` and `jumper::HealthCheck` in `libs/ops/include/jumper/ops/ops.hpp`. `examples/report-health.cpp`,
`examples/refuse-traffic-while-a-dependency-is-down.cpp`, `examples/sketches/ops.cpp`, and three files in `examples/wrong/`.

## Codes

`JUMPER-OPS-0002`, `health_check_refused`: `name`, `component`, and `why`: `letters`, `taken` or `twice`.
`JUMPER-OPS-0003`, `health_check_not_listed`: `component`. The setting faults are `JUMPER-OPS-0001` (D-79).
