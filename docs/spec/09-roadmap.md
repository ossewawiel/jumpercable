# 09. Roadmap

Status: draft. The owner closed the shape of releases 0.1 to 1.0 in D-26. D-35 set the finish line. The order of the
releases after 1.0 is still a proposal.
Dates are absent on purpose. They wait until the header changes and the first five modules give the price of the rest (D-10, D-84).

## 1. Rules

| ID | Rule |
|---|---|
| RM-01 | **A real service proves each release.** A release without a named proof is not planned further |
| RM-02 | **Nothing is built before a proof needs it.** An idea without a proof stays unplanned |
| RM-03 | Each release has its own programme, written and approved before its first line of code. Section 2 lists what it holds |
| RM-04 | The owner decides after every release: go on, change course or stop. The stop rules in `00-vision.md` are read again at that point |
| RM-05 | A release keeps every earlier proof green |
| RM-06 | A change to this file names the decision that caused it |
| RM-07 | An open-source judge is pinned to one commit. The original runs beside our version and supplies the answers. Our version lives in its own repository, under the original licence |

## 2. What each release programme holds

1. **Goal and proof.** Which service must run, and what judges it.
2. **Scope.** Modules, contracts by ID, and what is left out.
3. **Design.** User sketches first, then the headers, signed or reviewed under D-09.
4. **Work order.** Tasks with their dependencies, the role that does each one, model and effort.
5. **Gates.** Targets from `04-quality-targets.md`, the usability gate from `05-agents-as-users.md`, on Windows and Linux.
6. **Budget.** Tokens, test machines and owner hours. Work stops when the budget is spent, and only the owner raises it (D-10).
7. **Risks,** with the sign that shows each one early.
8. **Documentation.** Examples, error pages and the "differs from Spring" page for everything new.
9. **Review.** What was learned, written before the next programme is approved.

## 3. Up to 1.0

**First, the thin slice.** One agent builds one small path through the whole system. It measured the first cost.
After it, the header changes and the first five modules give the price of the rest (D-10, D-84).

| Release | Proof | New in this release | Exit gate |
|---|---|---|---|
| **0.1 Behaves like Spring** | timewarp | Container, configuration, application lifecycle, logs, HTTP server, JSON, routes, health and metrics, SQL client, PostgreSQL, migrations, test support. The `jumper` commands those need | The rebuilt service and the original give the same answers. Footprint and speed are measured on equal terms. STOP-1 and STOP-2 are read |
| **0.2 A true swap** | A private GraphQL service | MariaDB driver, read-only GraphQL module, the check that tries every query against a test database (D-08) | All recorded answers match. The program that calls the service needs no change |
| **0.3 A guest in old C++** | One small private C++ service | Guest mode, transactions, identity and token security, porting guide, recorder and comparer | Every operation is matched, or changed on purpose with a reason. The old program keeps running beside it |
| **1.0 Ready to depend on** | The same service in real use | No new modules. Hardening, documentation, outside security audit, upgrade path | The G3 targets, the usability gate, and a period of real use that the owner sets |

**Second judges.** An open-source application checks 0.1 and 0.3 beside their main proof (`research/07`).

| Release | Second judge | Why |
|---|---|---|
| 0.1 | PetClinic REST | A second REST service on PostgreSQL, so the design does not fit timewarp alone. Its login part waits for 0.3 |
| 0.3 | RealWorld | Its ready-made HTTP tests judge login and tokens. It must pass **before** the old C++ service is touched |

**Security gap.** Releases 0.1 and 0.2 have no login. They are not fit for an open network.

**If proof 3 falls away,** another C++ program takes its place.

## 4. After 1.0, proposed

| Release | Adds | Possible proof |
|---|---|---|
| **1.1 Background work** | Scheduled jobs with a cluster lock, retry, circuit breaker, rate limit, cache, Redis, and the typed query builder (D-08) | The bookstore course, then a background program from an older C++ system |
| **1.2 People and data.** First decide on a Hibernate-style layer (D-08) | Sign-in, sessions, aggregates, API versions, GraphQL changes | A large private service, and PetClinic GraphQL |
| **1.3 Messaging** | RabbitMQ, Kafka, outbox events | Eclipse hawkBit for RabbitMQ. **None found for Kafka** |
| **1.4 Service to service** | gRPC, WebSocket, discovery, central configuration, clients generated from OpenAPI | Conductor for gRPC, Apollo for discovery and configuration |

## 5. The finish line (D-35)

**Functionally complete** means that every Keep and Change row of `01-spring-map.md` is delivered, and that a real application exercises
each one. The map held 56 such rows on 2026-12-24. The release after 1.4 closes whatever is left and carries that name.

A row without an application that exercises it is not delivered. Each release programme lists the rows it closes and the application that
proves each.

**C++26 reflection** joins the road when GCC, Clang and MSVC all ship it in a finished release, and the supported floor reaches those
releases (D-04). It then fills type descriptions, and existing field lists keep working. Until then a test lane on GCC 16 keeps the plan
honest (D-23).

## 6. After the finish line: the wider family

Each product below gets its own specification and roadmap.

| Product | Possible proof |
|---|---|
| Batch | Apache Fineract |
| Login server | Cloud Foundry UAA |
| Gateway | The bookstore course |
| Integration flows, SAML | None found |
