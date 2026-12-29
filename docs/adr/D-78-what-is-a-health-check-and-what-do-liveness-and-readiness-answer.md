# D-78. What is a health check, and what do liveness and readiness answer?

Proposed 2026-12-29 by the designer of issue #1, stage 2.
The facts behind it are in `docs/research/09-operations-and-test-facts.md`, cited here as 09 with the number of a row.
Not closed: only the owner closes a decision.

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
  `JUMPER-OPS-0001`, and `--jumper-check` finds it, as Spring Boot does (09, AC-18).
- **During a start and a stop.** Readiness answers `OUT_OF_SERVICE`, which is 503 (09, AC-12, AC-16), as the first step of a stop, and the
  port answers for `jumper.stop.delay` after that (APP-02). On the port of the application nothing answers before the start has ended,
  because the port opens last (D-43). A port of its own answers earlier: D-79.

## A health check

- **The proposal.** A class that derives from `jumper::HealthCheck`, with `name()` and `check()`, added with `.as<jumper::HealthCheck>()`.
  `check()` returns a `jumper::Health`: one of four statuses, and details.
- **Not Spring's name.** Spring calls it `HealthIndicator`. Four behaviours differ, so the name does too (D-28):
  - *The name* is what `name()` returns. Spring takes the name of the component without an ending (09, AC-20). A C++ class has no such name.
  - *A check that throws is `DOWN`,* always. In Spring only the usual base class catches (09, AC-21).
  - *The text of the exception is not shown.* Spring puts the class and the message into the detail `error` (09, AC-21). Here the
    detail is the code of a `jumper::Error`, or the word `exception`, or `timeout`. `Health::down(failure)` does not compile, and the
    sentence of the compiler says why. This is the "text of a fault" that must not leave the process.
  - *A time limit, side by side, and an answer that is used again.* Spring runs the indicators one after another, with no limit, each
    time (09, AC-22, AC-23, AC-24). Here a check has `jumper.health.timeout`, 2 s, the checks run beside each other on the pool for
    calls that block, and an answer is used again for `jumper.health.cache`, 1 s.
- **Why an answer is used again.** `/actuator/health` is open to whoever reaches the port, and each call would run a statement on
  the database. A caller could spend the pool with nothing but GET requests. With the default, one check runs once a second at most.
  *The price:* a probe can be a second late.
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
- **The proposal.** jumper-sql gives the check: its starter adds a `jumper::HealthCheck` with the name `db` when the starter `ops` is in the
  list. It is one statement that reads nothing, or the driver's own cheaper way (D-74, S2). That is an addition to stage 1, whose
  headers are not signed yet and are not changed here: D-82 has it as a need.
- **Until then** a program writes the check itself: six lines, and `examples/sketches/ops.cpp` has them.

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
| `management.endpoint.health.group.readiness.include` (09, AC-17) | Keep | The same key, the same meaning, the same default |
| `management.endpoint.health.group.liveness.include` (09, AC-17) | Drop | No such setting. Liveness never includes a check (OPS-01) |
| `HealthIndicator`, named by its component (09, AC-20) | Change | `jumper::HealthCheck`, named by its `name()` |
| An indicator that throws: `DOWN` only with the usual base class, and the message of the exception as a detail (09, AC-21) | Change | Always `DOWN`. The detail is a code or one word, never a text |
| Indicators run one after another, with no time limit and no cache (09, AC-22, AC-23, AC-24) | Change | Side by side, 2 s each, and an answer is used again for 1 s |
| The indicator `db` with no code (09, AC-19) | Drop | Not in 0.1, until jumper-sql gives it (D-82, S2). A program writes the check in six lines |
| Groups of the user's own, and a path for a group on the main port † | Drop | Not in 0.1 |
| `show-details: when-authorized` (09, AC-13) | Drop | Not in 0.1: there is no login. `never` and `always` |

## Where it shows

`jumper::Health` and `jumper::HealthCheck` in `libs/ops/include/jumper/ops/ops.hpp`. `examples/report-health.cpp`,
`examples/refuse-traffic-while-a-dependency-is-down.cpp`, `examples/sketches/ops.cpp`, and two files in `examples/wrong/`.

## Codes

`JUMPER-OPS-0002`, `health_check_refused`: `name`, `component`, `why`. `JUMPER-OPS-0003`, `health_check_not_listed`: `component`.
