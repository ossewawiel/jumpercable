# 02. Architecture principles and modules

Status: interrogated 2026-12-24. This file sets boundaries. The planning phase designs inside them.
Working names: namespace `jumper`, command `jumper`. Both are open (D-14).

## 1. Principles

| ID | Principle | A check that proves it |
|---|---|---|
| P-01 | **Wiring is plain code.** A reader finds every component by reading functions, not by knowing a scan rule. | `jumper explain <type>` prints the file and line that registered it |
| P-02 | **Domain classes do not know the framework.** Only wiring code includes framework headers. | The example's domain library builds with no `jumper` include path |
| P-03 | **Behaviour is visible where it applies.** Retry, transaction, cache and security are calls in the source. | No component is replaced or wrapped without an entry in the wiring graph |
| P-04 | **Fail before the port opens.** Wiring and configuration faults are reported together, before the service accepts traffic. A fault that hides behind another one shows after the first repair (CTR-05). | A service with five planted faults prints five errors and exits non-zero |
| P-05 | **An unused feature costs nothing.** | FP-07: no bytes and no threads from an unlinked module |
| P-06 | **One context, two call styles.** Handlers are plain by default and may `co_await` where many requests wait (D-30). One context carrier serves both, with identity, trace, deadline and cancellation. | The carrier test passes across a thread change |
| P-07 | **No request work outlives its request.** | MS-05: no detached task. The lint rule fails on a planted one |
| P-08 | **Third-party types stay inside.** A public header exposes no Asio, OpenSSL, OpenTelemetry or JSON library type. | A header scan in CI |
| P-09 | **Every decision the framework makes is available as JSON.** | `jumper graph`, `jumper conditions` and `jumper config` validate against published schemas |
| P-10 | **Safe by default.** Limits, hardening, deny-by-default and secret redaction need no configuration. | The security default suite runs against an empty configuration |
| P-11 | **A good guest.** Jumpercable can run the program, or start inside a program that already has its own `main`, loops and connections (D-31). As a guest it takes no signals, keeps no hidden global state and never ends the process. | A test host with its own loop starts, stops and restarts Jumpercable twice, and keeps running after a failed start |

## 2. Five mechanisms that decide the shape

Spring leans on reflection, proxies and classpath scanning. C++23 has none of them. These five mechanisms
take their place, and every module depends on them. The planning phase proves each one with a spike first.

### 2.1 Type descriptions

Configuration, JSON, validation, SQL rows and metadata all need the names, types, defaults and comments of a
struct's fields. One description feeds all five. Three sources exist: a macro next to the struct, an external
generator, or template access to plain aggregates. C++26 reflection will be a fourth.

- **Rule:** consumers read one internal interface. No consumer knows which source filled it.
- **Rule:** a struct is described once, in one header beside it. Two different descriptions of one struct stop the start with `JUMPER-BASE-0003` (D-38).
- **Rule:** the macro spelling or the table is the user's contract. The provider behind it can change. Reflection can later fill one
  type's description. It cannot find components in other files, so it never replaces registration.
- The default source is a field list beside the type (D-04). It was tried on 2026-12-24 with six field types. A
  forgotten field and a misspelt one both failed to compile, on MSVC 14.44 and Clang (`research/checks/desc`). The count check works
  only on plain structs, without constructors or private fields. A wrong name string beside the right field is not caught.

### 2.2 Container

- A module is a function that receives a registry and adds components.
- Each registration lists the component's dependencies. The compiler rejects a list that does not match a constructor.
- The registry erases types at registration, so no template sees every component (TL-06).
- The container builds the full graph, checks it, then constructs in dependency order.
- Missing components, ambiguity and cycles are graph errors. One run reports them all, each with file and line.
- Lookup by type inside business code does not exist. This is the main lesson from userver's `FindComponent`: the
  type signature must show the dependency.
- A prototype of this form exists and was measured: `08-toolchain.md`, section 3.
- The owner chose this form in D-05. A generator that writes the same list may follow later.

### 2.3 Conditions and starters

- A starter is a link target. Linking it makes its module function available. The application lists its starters
  by name in `main`, so the linker cannot drop one silently and a reader sees them.
- Conditions run in two passes. Pass one collects every user component and every property. Pass two evaluates
  starter conditions against that complete set. Starters declare dependencies on each other, and a cycle is an error.
- Every condition records its input, its result and its reason.

### 2.4 Context carrier

A request carries its identity, trace, deadline and cancellation. Spring keeps these in thread-local
storage. A coroutine can suspend on one thread and resume on another, and then thread-local data belongs to
somebody else's request. This is a security fault, not only a tracing fault.

- One carrier type holds the four values. The task type stores it, and child tasks inherit it.
- OpenTelemetry's C++ library uses thread-local storage by default. We supply its storage from the carrier.
- The transaction is not in the carrier. It is a handle that the caller passes, so a function that writes shows it in its
  signature. The carrier only knows that a transaction is open, which lets the pool refuse a stray query (TX-08). D-22.
- Moving work to another executor keeps the carrier. Starting unrelated background work requires an explicit new one.

### 2.5 Decorators

- A decorator takes a callable and returns a callable with the same signature.
- The documented default nesting is retry, then transaction or cache, then the target. A retry inside a
  transaction repeats statements on a failed connection, so the wrong nesting fails to compile where the types
  allow it. Otherwise startup reports it.

## 3. Shape of user code

This sketch shows the shape. It leaves out the includes, the bodies, the other types and the field lists. The build compiles the full programs in `examples/`, such as
`serve-routes.cpp` and `query-a-database.cpp`.

```cpp
struct OrderSettings { int max_lines = 100; std::chrono::seconds timeout{5}; };

class OrderService {                       // no framework type in this class
public:
    OrderService(OrderStore& store, OrderSettings const& settings);
    Order place(NewOrder order);        // plain call; an awaiting form is available
};

void orders(jumper::Registry& app) {           // a module: plain code, one place to read
    app.settings<OrderSettings>("orders");
    app.add<PgOrderStore>(jumper::deps<jumper::SqlClient>{}).as<OrderStore>();
    app.add<OrderService>(jumper::deps<OrderStore, OrderSettings>{});
    jumper::routes(app, [](jumper::Routes<OrderService>& r) {
        r.route<"POST /orders">(&OrderService::place);
    });
}

int main(int argc, char** argv) {
    return jumper::run(argc, argv, jumper::starters::async, jumper::starters::web, jumper::starters::sql, jumper::starters::postgres, orders);
}
```

## 4. Module tiers

A tier says what a module may depend on. `09-roadmap.md` says when it is built, and it wins on timing (D-26).

A module depends only on its own tier or a lower one. A dependency inside a tier is listed in the module's
manifest, and CI compares the manifest with the real includes.

| Tier | Module | Purpose | Spring counterpart |
|---|---|---|---|
| 0 Foundation | `jumper-base` | Error codes, results, the context carrier, the clock and a test clock, type descriptions | spring-core |
| | `jumper-config` | Sources, precedence, binding, validation, secrets, metadata | Boot config |
| | `jumper-container` | Registry, graph, conditions, decorators | spring-beans, spring-context |
| | `jumper-app` | Startup, phases, events, availability, shutdown, reports | Boot |
| | `jumper-log` | Logging facade, structured output | Boot logging |
| 1 Runtime | `jumper-async` | Tasks, scopes, executors, timers, blocking pool | spring-core, virtual threads |
| | `jumper-net` | Sockets, TLS, limits | embedded server |
| | `jumper-json` | Mapping between structs and JSON | Jackson starter |
| | `jumper-http` | HTTP/1.1 and HTTP/2, server and client | Tomcat, RestClient |
| | `jumper-web` | Routes, binding, middleware, problem details, OpenAPI | spring-webmvc |
| | `jumper-telemetry` | OpenTelemetry traces, metrics, logs | Micrometer |
| | `jumper-ops` | Health, info, and the management endpoints | Actuator |
| 2 Core services | `jumper-sql` | Driver interface, pool, SQL client, error kinds | spring-jdbc |
| | `jumper-postgres` | PostgreSQL driver | |
| | `jumper-tx` | Transactions | spring-tx |
| | `jumper-migrate` | Versioned schema migrations | Flyway starter |
| | `jumper-security` | Filter chain, identity, rules, password hashing | spring-security-core, web |
| | `jumper-jwt` | Resource server, key rotation | oauth2-resource-server |
| | `jumper-resilience` | Retry, circuit breaker, bulkhead, rate limit, timeout | Framework 7 resilience |
| | `jumper-schedule` | Cron, fixed delay, cluster lock | `@Scheduled` |
| | `jumper-test` | Slices, replacement, HTTP test client, containers | spring-boot-test |
| 3 Further starters | `jumper-kafka`, `jumper-rabbit`, `jumper-redis`, `jumper-mysql`, `jumper-sqlite`, `jumper-cache`, `jumper-session`, `jumper-oidc`, `jumper-grpc`, `jumper-events` (CloudEvents and outbox), `jumper-websocket`, `jumper-data` (aggregates), `jumper-discovery`, `jumper-graphql` (read-only at first, D-33) | One starter and one test starter each | matching starters |
| 4 Later products | Batch, integration flows, gateway, authorisation server, SAML | Separate specifications | |
| Tools | `jumper` (command line), `jumper-mcp` | New project, check, graph, conditions, config, doctor, upgrade | Initializr, Spring Tools |

## 5. Buy, wrap or build

`research/02`, section 4 gives a first choice and a fallback for each capability, with licence and health. This
table fixes only the direction.

| Capability | Direction |
|---|---|
| Event loop, TLS, HTTP/2 framing, JSON, Kafka protocol, OpenTelemetry export, SQL wire protocol where one exists | Wrap |
| Container, conditions, configuration, carrier, lifecycle, transactions, security chain, resilience, migrations, scheduler, test slices, command line | Build |
| PostgreSQL | Wrap `libpq` in non-blocking mode. No mature coroutine client exists |
| Key set fetch and rotation for tokens, OIDC login | Build on a maintained token library |

Licences GPL, AGPL and "source available" never enter the link. The list of traps is in `research/02`, section 4.8.

## 6. Runtime

We write our own runtime on Asio, for native Windows and Linux (D-01, D-02). User code has two call styles (D-30):

| Style | Where it runs | When to use it |
|---|---|---|
| Plain, the default | One thread per request, from a limited pool | Almost always. Ported code moves over with few changes |
| `co_await` | A few event loops | An endpoint that holds many connections open, or waits on slow services |

- The engine itself is asynchronous. A plain call waits on its own pool thread while the engine does the work, so both styles share one
  driver and one connection pool.
- When every pool thread is busy, requests wait in a queue with a limit. Above the limit the answer is 503. The queue length is a metric.
- A blocking call inside an awaiting handler is a fault. CTX-06 reports it.
