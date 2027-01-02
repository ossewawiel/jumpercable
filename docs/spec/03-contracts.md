# 03. Behaviour contracts for release 1

Status: interrogated 2026-12-24. Each contract is one observable behaviour and becomes at least one acceptance test.

- **Oracle S:** a Spring Boot reference service receives the same input, and the results must match.
- **Oracle N:** the rule comes from a public standard, and its test suite or text decides.
- **Oracle J:** the rule is ours. A human reviews the test, because nothing external can judge it.

Contracts RES and SCH move to release 1.1 with their modules (D-26).

Oracle J is where agents can pass every test and still be wrong. Those rows get human attention first.

## 1. Container (CTR)

| ID | Contract | Oracle |
|---|---|---|
| CTR-01 | Registration order of components never changes the resulting graph. | J |
| CTR-11 | A dependency list that does not match a constructor fails to compile, and the message says so. | J |
| CTR-02 | A missing dependency names the wanted type, the component that wants it, both source lines, and the starter that supplies it when one is known. | J |
| CTR-03 | Two candidates without a qualifier are an error that lists both candidates and their source lines. | J |
| CTR-04 | A dependency cycle is an error that prints the full path. | S |
| CTR-05 | One run reports every missing and every ambiguous dependency, and at least one cycle for each group of components that depend on each other. A fault that hides behind another one shows after the first repair. | J |
| CTR-06 | Components are destroyed in reverse order of construction. | S |
| CTR-07 | If a constructor throws, the components already built are destroyed in reverse order, and the process exits non-zero. | S |
| CTR-08 | A user component replaces a starter's default of the same type. The report says so. | S |
| CTR-09 | A factory dependency gives a new instance on each call, owned by the caller. | J |
| CTR-10 | The graph is available as JSON without opening a port or a connection. | J |

## 2. Configuration (CFG)

| ID | Contract | Oracle |
|---|---|---|
| CFG-01 | Precedence, lowest first: code defaults, packaged file, external file, profile file, environment, command line, test override. | S |
| CFG-02 | `ORDERS_MAXLINES` in the environment binds to `orders.max-lines`, by the same mapping as Spring. | S |
| CFG-03 | Active profiles add files. The last active profile wins. | S |
| CFG-04 | An unknown key under a known prefix, in a file, on the command line or in a test's values, stops startup. The error gives the source file, the line and the closest known key. An environment variable that matches no field and no condition is ignored. | J |
| CFG-05 | Type and constraint errors are reported together, each with key, value, source and rule. | J |
| CFG-06 | Durations and sizes accept unit suffixes: `5s`, `200ms`, `10MB`. | S |
| CFG-07 | A secret value prints as `******` in logs, dumps, errors and JSON. | J |
| CFG-08 | A mounted directory of files is a source: the file name is the key. | S |
| CFG-09 | A live setting updates after its mounted file changes, including the Kubernetes symlink swap. An invalid new value is rejected and the old one stays. | J |
| CFG-10 | Each starter publishes key, type, default, description and constraint in a versioned JSON schema. | S |

## 3. Application lifecycle (APP)

| ID | Contract | Oracle |
|---|---|---|
| APP-01 | Readiness turns true only after every component has started and startup tasks have finished. | S |
| APP-02 | SIGTERM runs this order: readiness false, optional delay, stop accepting, drain, close pools, flush telemetry, exit 0. | N |
| APP-03 | Work still running at the stop deadline is cancelled where it waits and left behind where it does not: a blocking call that has begun, and a task that ignores its cancellation. What is left behind is reported by the name of its component, and that component and what it needs stay alive. A program that Jumpercable runs then ends, with a status that is not 0 when something was left behind. | J |
| APP-04 | A failed startup prints one report with code, cause and fix per fault. It prints no stack trace by default. | J |
| APP-05 | Conditions produce the same result for the same configuration, whatever the link order. | J |
| APP-06 | The condition report lists each starter as active or inactive, with the reason. | S |
| APP-07 | A synchronous event listener that throws fails the publisher. | S |

## 4. Tasks and context (CTX)

| ID | Contract | Oracle |
|---|---|---|
| CTX-01 | Identity, trace, deadline and cancellation are unchanged after a task resumes on another thread. | J |
| CTX-02 | Two concurrent requests never observe each other's identity. The test runs 1,000 parallel requests with distinct identities, under ThreadSanitizer. | J |
| CTX-03 | A client disconnect cancels the request's tasks. | J |
| CTX-04 | A request's child tasks finish or are cancelled before the request's state is destroyed. | J |
| CTX-05 | A deadline passes to outgoing HTTP and SQL calls as the time that remains. | J |
| CTX-06 | A blocking call runs on the blocking pool. A blocked event loop is reported with the route name. | J |

## 5. Web (WEB)

| ID | Contract | Oracle |
|---|---|---|
| WEB-01 | A handler whose parameters do not match its path pattern fails to compile, and the message names the parameter. | J |
| WEB-02 | Two routes with the same method and pattern stop startup. | S |
| WEB-03 | The most specific pattern wins, by Spring's documented order. | S |
| WEB-04 | Malformed JSON gives 400. A constraint violation gives 400. | S |
| WEB-11 | The body of a constraint violation lists every failing field. Spring's default problem body does not promise this. | J |
| WEB-05 | Every framework error is `application/problem+json`. It contains no SQL, file path or type name. | N |
| WEB-06 | An unsupported method gives 405 with `Allow`. An unsupported media type gives 415. | N |
| WEB-07 | Header, body, stream, nesting and time limits are on by default. One unit over the limit is refused. | J |
| WEB-12 | The server holds at most `server.max-total-request-body-size` of request bodies at one moment. What does not fit is refused with 503, and the next request is answered. | J |
| WEB-08 | HTTP/2 passes h2spec. A request-smuggling corpus produces no difference between two parsers. | N |
| WEB-09 | The OpenAPI document comes from the routes and validates. | N |
| WEB-10 | Forwarded headers are ignored unless the sender's network is trusted. | J |

## 6. Data (DATA) and transactions (TX)

| ID | Contract | Oracle |
|---|---|---|
| DATA-01 | SQL text and values travel separately. The API offers no call that joins a value into SQL. | J |
| DATA-02 | A row maps to a described struct. A missing or mistyped column names the column and the field. | S |
| DATA-03 | Duplicate key, broken reference, deadlock, serialisation failure, timeout and lost connection are distinct error kinds. The vendor code is retained. | S |
| DATA-04 | The pool is bounded. Waiting past the limit fails with a code that states the pool's size and use. | S |
| DATA-05 | A cancelled query sends a cancel to the server. The connection returns to the pool only after it is clean. | J |
| DATA-06 | Migrations apply once, in version order, under a lock that holds across replicas. | S |
| DATA-07 | An edited migration that has already run stops startup. | S |
| TX-01 | `required` joins or creates. `requires_new` suspends and creates. `mandatory` fails without a transaction. `nested` uses a savepoint. | S |
| TX-02 | Any exception rolls back. Any returned error rolls back. | J |
| TX-03 | If an inner `required` block fails and the outer block continues, the outer commit fails. | S |
| TX-04 | Two tasks cannot use one transaction at the same time. The second use fails with a code. | J |
| TX-05 | `requires_new` with an exhausted pool fails at once with a code. It does not wait for the timeout. | J |
| TX-06 | An inner block that asks for a stricter isolation level than the outer one fails. | J |
| TX-08 | A query sent through the pool while the same request has a transaction open fails with a code, unless the call says it runs outside. | J |
| TX-07 | Actions registered for "after commit" run only after a successful commit. | S |

## 7. Security (SEC)

| ID | Contract | Oracle |
|---|---|---|
| SEC-01 | A route without an access rule stops startup when `jumper-security` is linked. | J |
| SEC-02 | The first chain whose matcher fits handles the request, and only that chain. | S |
| SEC-03 | No credentials gives 401 with `WWW-Authenticate`. Insufficient rights gives 403. | N |
| SEC-04 | A token with `alg: none`, a wrong issuer, a wrong audience, an expired date or a symmetric key in place of a public key is refused. | N |
| SEC-05 | Keys rotate without a restart. An unknown key identifier triggers one refresh, with a limit on refresh rate. | S |
| SEC-06 | Switching off one default leaves the others on. | J |
| SEC-07 | Management endpoints other than health need explicit exposure and authorisation. | S |
| SEC-08 | Passwords hash with Argon2id. The stored form names its algorithm, and an old form is upgraded at login. | J |
| SEC-09 | CSRF protection is on when a browser session authenticates the request. | S |

## 8. Resilience (RES), schedule (SCH), operations (OPS)

| ID | Contract | Oracle |
|---|---|---|
| RES-01 | A retry policy states its attempts, its delay with jitter and the errors it covers. There is no "retry everything" default. | J |
| RES-02 | A retry stops when the deadline cannot fit another attempt. | J |
| RES-03 | A circuit breaker's state and changes are metrics. | J |
| RES-04 | A retry placed inside a transaction is refused. | J |
| SCH-01 | A job with a cluster lock runs on one replica. The lock expires when its owner dies. | J |
| SCH-02 | A run that overlaps its predecessor is skipped by default, and counted. | J |
| OPS-01 | Liveness never calls another system. Readiness reflects the declared dependencies. | N |
| OPS-02 | Every request produces a server span and a duration metric with stable OpenTelemetry names. | N |
| OPS-03 | A slow or dead telemetry collector never blocks a request. Dropped items are counted. | J |
| OPS-04 | Log lines carry the trace identifier. | S |
| OPS-05 | A log level changes at run time through a management call. | S |

## 9. Tests (TST) and command line (CLI)

| ID | Contract | Oracle |
|---|---|---|
| TST-01 | A test starts the application on a free port, replaces a named component and calls a route, in ten lines or fewer. | J |
| TST-02 | A slice starts only the modules it names. | S |
| TST-03 | Two applications run in one process with no shared mutable state. | J |
| TST-04 | Time is a component. A test advances it without waiting. | J |
| CLI-01 | Every command has a `--json` output with a published schema. | J |
| CLI-02 | `jumper check` finds wiring and configuration faults without opening a port or a connection. | J |
| CLI-03 | `jumper doctor` maps an error code to cause, fix and documentation path, offline. | J |

## 10. Errors (ERR)

| ID | Contract | Oracle |
|---|---|---|
| ERR-01 | Every framework error has a stable code of the form `JUMPER-CFG-0012`. A released code is never reused. | J |
| ERR-02 | Every code has a page with cause, fix and one example. CI fails on a code without a page. | J |
| ERR-03 | The first line of an error fits on one line and holds the code and the reason. | J |
