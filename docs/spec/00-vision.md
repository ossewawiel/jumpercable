# 00. Vision, scope and stop rules

Status: interrogated 2026-12-24. Source: `docs/brief.original.md`, then research 01 to 05.

## 1. The product in one paragraph

**Jumper** is the family and **Jumpercable** is its Spring Boot part (D-14). This specification covers Jumpercable and the parts of Jumper
that it stands on.

Jumpercable is a set of C++23 libraries for building enterprise and cloud services. It gives a C++ team what
Spring Boot gives a Java team: one way to wire components, read configuration, serve HTTP, reach a database,
secure an endpoint, observe a service and test it. Coding agents are its first users. Every rule, error and
decision the framework makes is available to an agent as text or JSON.

## 2. What the brief asks, and what this spec does with it

| The brief says | This spec reads it as |
|---|---|
| "a cpp up to 23 version of spring boot. a parralel" | The same capabilities and the same behaviour contracts. Not a port of the Java code. |
| "spring ... our north star and source of truth" | Spring's documented behaviour is the default answer to a design question. A difference needs a reason in `01-spring-map.md`. |
| "fast smaller running footprint" | A measured target with a build gate. Section 3 says why it cannot be the only reason. |
| "agents will use the libraries to build their frameworks" | Agent usability is a release gate, with its own test suite (`05-agents-as-users.md`). |
| "the right model and effort to build" | Phases, roles, models and gates in `06-agents-as-builders.md`. |

## 3. Does the reason hold?

The footprint reason is true against Spring on the JVM. It is weak as a headline, because other languages reach
the same size. Evidence: `research/04`, sections 0 and 1.

| Rival | Result on footprint |
|---|---|
| Spring Boot on the JVM | C++ wins by a wide margin. The trivial test shows 510 MiB for Spring and 72 MiB for Drogon, a C++ web framework. |
| Spring Boot native image | C++ probably wins, by less. Spring native uses 175 MiB under load in a realistic application. No comparable C++ figure exists. |
| Go | Memory is about equal. C++ uses roughly half the CPU per request of Go's standard server. |
| Rust | A tie. Rust adds memory safety. |

**The reason this spec adopts:** Spring-class cohesion for teams that must be in C++, at a native footprint,
hardened by default, and readable by agents. Footprint is the proof. Cohesion is the product.

**The aim (D-03, closed):** a C++ house chooses Jumpercable instead of moving to another technology.

"Must be in C++" has a concrete scene behind it. Picture a team that owns a pricing engine of a million lines. It needs a
REST endpoint, a token check, a connection pool and traces around that engine, in the same process. Today it
assembles eight libraries by hand, and no two of them agree on configuration, errors or shutdown.

For a house with much working code, footprint may matter little and keeping that code matters most. So **keep your C++ and gain the
platform around it** is the message to test.

The road for such a house is closed in D-31. Jumpercable first runs as a guest inside the old program. An agent then ports the code step by
step, until the port is complete and proven accurate.

## 4. Users

The order of markets is closed (D-03):

1. **Proof:** three real services in rising order of difficulty (D-27), in a design made for C++ houses.
2. **Market:** C++ houses with existing code.
3. **End goal:** agents that start new services choose it on merit.

Agents do the work in all three steps, so agent usability binds from the first release. The table ranks who touches the
libraries, not who buys them.

| User | Needs | Order |
|---|---|---|
| A coding agent that builds a service on the libraries | One obvious call per intent, runnable examples, errors that name the fix | 1 |
| A coding agent that extends the libraries with a starter | A template, a contract test, a clear module boundary | 2 |
| The human who owns that service | Wiring that reads as plain code, a debugger that steps through it, a support promise | 3 |
| The platform team that runs it | Health, metrics, traces, limits, an SBOM, security fixes | 4 |

## 5. In scope for release 1.0

A service with HTTP, JSON, configuration, PostgreSQL, MariaDB, transactions, migrations, token-based security, health, metrics, traces,
logs and tests, shipped as a container image or run as a guest in an existing program. `09-roadmap.md` gives the order,
and `02-architecture.md` lists the modules by tier.

## 6. Out of scope

| Item | Reason |
|---|---|
| A line-by-line port of Spring source | The model is Java-specific, and a port is a derivative work with licence duties. |
| An object-relational mapper with lazy loading and dirty tracking | It needs proxies. Spring Data JDBC already shows the simpler model. Read again before release 1.2 (D-08). |
| A runtime expression language | Typed C++ replaces SpEL. |
| Hidden interception of calls | Decorators are visible in the source. |
| Server-side HTML, mail, desktop UI | Not needed for the reference service. |
| HTTP/3 in release 1 | A gateway ends it in most clusters. |
| Batch, integration flows, SAML, an authorisation server | Large products of their own. Tier 4, after 1.0. |
| Our own TLS or cryptography | Proven libraries only. |

## 7. Honest alternatives

In plain words: a team that starts from nothing and has no C++ constraint should consider
Go or Rust. The three closest rivals and our answer to each:

| Rival | Their strength | Why not simply use it |
|---|---|---|
| userver | Years of production use, about ten drivers, a test harness, Apache-2.0 | No native Windows, no conditional starters, no OIDC login, no migrations runner. It used 2.8 times the memory of Drogon in the same test. Its coroutine engine closes the door to Asio-based libraries. Decision D-01 tests this answer. |
| Spring Boot native image | The whole Spring ecosystem | It cannot sit in process with C++ code. Builds take minutes, and beans are fixed at build time. |
| CppBoot | The same idea, eight weeks old | No release and no stars on GitHub when we looked in December 2026. It shows that the visible surface is cheap. The value sits in correctness, security, async data access and upkeep. |

## 8. Stop rules

A stop rule names a measurement and the action that follows it. The owner decides; the rule makes the decision due.

| ID | Measurement | Action |
|---|---|---|
| STOP-1 | After the thin slice, the reference service uses more than 1.5 times the memory or the CPU per request of the same service in Axum, a Rust framework | Remove "footprint" from the headline, or fix it before more modules start |
| STOP-2 | After the thin slice, the same service on userver matches ours on footprint, and agents build on it equally well | Re-open D-01 and D-02 together, because userver has no native Windows build. The choice is then starters on userver for Linux only, or stop |
| STOP-3 | Fresh agents complete tier 1 and tier 2 tasks less often with Jumpercable than with plain C++ libraries | Freeze new modules. Redesign the public headers |
| STOP-4 | The owner's signature on risky headers (D-09) falls behind by more than two modules | Stop core agents until the queue is empty |

**The memory of STOP-1 is two figures** (the owner, 2026-12-30): the peak, and the proportional share after the load. `bench/README.md` calls them
`memory_peak` and `memory_pss`. One of the two above 1.5 times that of Axum is enough. The peak is what the limit of a container looks at, and
it leaves out the program's own code. The share holds the code in use, and it misses a short peak.

## 9. Name and legal position

- "Spring" does not appear in a product name, package, namespace, macro or domain. Comparison in prose is allowed
  and carries the trademark notice. Rules: `research/01`, section 1.3.
- The first check of the name "Jumpercable" is done. The full trademark search (D-18) is still open. The
  owner decided on 2026-12-29 that the repository opens without waiting for it (D-24).
- Spring's documentation is paraphrased and linked. It is never pasted.
