# 04. Quality targets a machine can check

Status: interrogated 2026-12-24. The requirement text lives in `research/04` under its ID. This file says which IDs
bind, and when. It does not repeat them, so the two files cannot disagree.

## 1. Gate levels

| Level | Meaning |
|---|---|
| G1 | The thin slice must meet it |
| G2 | Release 0.x must meet it |
| G3 | Release 1.0 must meet it |
| Later | Accepted, not scheduled |

## 2. Footprint and speed

| IDs | Gate | Note |
|---|---|---|
| FP-01, FP-02 | G1 | The reference service and its measurements exist before other modules start |
| FP-05 | G1, reported only | 64 MiB loaded memory, 100 ms to first response, 25 MB image. **These are proposals. Nobody has measured them.** The thin slice supplies real numbers, and the owner then fixes the targets |
| FP-07 | G1 | An unlinked module costs nothing |
| FP-10 | G1 | Stop rule, also STOP-1. The memory is the two figures that STOP-1 names in `00-vision.md`, and not the peak alone |
| FP-03, FP-04, FP-06 | G2 | Regression gate at 5 percent |
| FP-08, FP-09 | G3 | Every public number links to raw data. Losses are published too |

**The reference service** implements the public specification of the Quarkus and Spring comparison application: REST,
PostgreSQL, OpenTelemetry. The same service is built in Axum, in Go, in Spring Boot native, and on userver. A
specification written by a competitor is harder to bend than our own.

## 3. Build time

Agents wait on compiles, and C++ makes them wait longer than most languages do. Build time is a feature here.

| ID | Requirement | Gate |
|---|---|---|
| BLD-01 | Clean build, incremental build after a one-line handler change, and peak compiler memory are recorded with every merge | G1 |
| BLD-02 | A merge fails if the incremental build of the reference service worsens by more than 10 percent against the 10-build median | G2 |
| BLD-03 | Each public header compiles alone, and its cost to include is recorded | G1 |
| BLD-04 | Absolute limits are set from the thin slice's numbers | G2 |

## 4. Cloud

| IDs | Gate |
|---|---|
| CN-01 to CN-06, CN-08, CN-11 (process, probes, shutdown, CPU limits, pod security) | G1 |
| CN-07, CN-09, CN-10 (stop signal, memory budget, live resize) | G2 |
| CN-12 to CN-15 (configuration, secrets, binding) | G2 |
| CN-16, CN-18, CN-20, CN-21 (traces, OTLP, propagation, back-pressure) | G1 |
| CN-17, CN-19 (stable names, Prometheus) | G2 |
| CN-22, CN-24, CN-27 (problem details, OpenAPI, HTTP) | G2 |
| CN-28, CN-29 (issuer discovery, token rules) | G2 |
| CN-33, CN-34, CN-36 (scaling metrics, scale from zero, arm64) | G3 |
| CN-23, CN-32, CN-35 (health schema, mesh, managed platforms) | G3 |
| CN-25, CN-26, CN-30, CN-31 (gRPC health, CloudEvents, bound tokens, SPIFFE) | Later |

Container image rules, CT-01 to CT-08, are placed in `08-toolchain.md`, rule TL-26.

## 5. Memory safety

A new C++ network framework must answer CISA, the United States cyber security agency. Its 2025 guidance calls new
C and C++ product lines for critical infrastructure dangerous where memory-safe alternatives exist. The guidance is
voluntary, and it will appear in a buyer's questionnaire.

| IDs | Gate |
|---|---|
| MS-02, MS-04, MS-05, MS-08, MS-11, MS-12 (hardening, banned constructs, task lifetime, sanitizers, limits, examples) | G1 |
| MS-01, MS-03, MS-06, MS-07 (roadmap, cost, fuzz targets, continuous fuzzing) | G2 |
| MS-10 (Rust behind a C interface for the exposed parser) | Decision D-07, before `jumper-http` starts |
| MS-09, MS-13, MS-14 (sandbox, outside audit, fix time) | G3 |

Hardened standard libraries stop many out-of-bounds faults at low cost. They do not stop use after free. In an async
server that fault looks like this: the client disconnects, the request object is destroyed, and a callback then writes
the database result into it. CTX-04, MS-05 and MS-08 exist for that scene.

## 6. Enterprise

| IDs | Gate |
|---|---|
| EN-05, EN-13, EN-17, EN-19, EN-20 (support matrix, dependencies, licences, agent contributions, crypto interface) | G1 |
| EN-01 to EN-03, EN-06 to EN-12 (versions, deprecation, vulnerability handling, SBOM, signing, provenance) | G3 |
| EN-14 to EN-16, EN-18 (EU law, due diligence, legal home, governance) | G3 |
| EN-21, EN-22 (FIPS image, accessible documentation) | G3 |
| EN-04 (long-term support line) | Later. Not announced before two maintainers can carry it |

## 7. Tests

| ID | Requirement | Gate |
|---|---|---|
| QA-01 | Every contract in `03-contracts.md` names at least one acceptance test. A script reports contracts without one | G1 |
| QA-02 | Contracts marked S run against the Spring reference service first and pass there | G1 |
| QA-03 | Every acceptance test has been seen to fail against a planted fault. The record names the fault | G1 |
| QA-04 | Mutation testing runs on container, configuration, transaction and security code. The score is recorded, and a fall fails the merge | G2 |
| QA-05 | The number of assertions in protected tests never falls without an owner's approval | G1 |
| QA-06 | Agent usability gate, `05-agents-as-users.md` | G2 |

Line coverage is reported and is not a gate. An agent can raise it without checking anything.
