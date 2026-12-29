# 02 — The existing C++ landscape

Research date: 2026-12-24. Scope: what exists, what to wrap, what to build, who tried before.

## How to read this file

| Mark | Meaning |
|---|---|
| (no mark) | Read today at the linked source. |
| **[I]** | Inferred from what was read. |
| **[O]** | Opinion of this researcher. |
| **†** | From prior knowledge. Not checked today. Verify before it becomes a decision. |

**Health data.** Stars, last release, last commit and 12-month commit counts come from the GitHub API on 2026-12-24, default branch, window from 2025-12-24. The linked repository is the source.
**"Top x/100"** is the share of the newest (at most 100) commits made by the most active author. It is a rough bus-factor signal. Projects that import commits through a bot or one release manager look more concentrated than they are.
**vcpkg** versions come from [versions/baseline.json](https://github.com/microsoft/vcpkg/blob/master/versions/baseline.json) (2,947 ports). "no" means no port under the names tried.
No third-party code was cloned or run. No benchmark was reproduced.

---

## 1. Summary of findings

1. **The strongest competitor is userver.** It is the only C++ project found that joins a component system, validated config, runtime config, code generation, many async drivers and an end-to-end test harness in one design. It has no native Windows support, no OIDC client, no migrations runner and no conditional auto-configuration (§2.2).
2. **A project with almost the same idea appeared eight weeks ago.** [CppBoot](https://github.com/mahirmovsumov/CppBoot) was created on 2026-10-30. It calls itself "feature complete for 1.0, but not released". It has 0 stars and no commit after 2026-11-18 (§2.4).
3. **POCO is the broadest permissive library that runs on Windows, Linux and macOS.** It has layered config, ActiveRecord, JWT, Prometheus and an MCP module. It has no dependency injection (§2.1).
4. **DI libraries are stagnant.** Fruit had 2 commits in 12 months, Boost.DI 5, Kangaru 5, Hypodermic 0. Only the small library Dingo is active (§3).
5. **Protocols, serialisation, logging and drivers are good enough to wrap.** The gaps are in the layer above them (§4, §5).
6. **C++26 reflection changes the design.** GCC 16.1 ships it as experimental. No mainline Clang or MSVC support was found. A C++23 framework needs a code generator now, with a path to reflection later (§6).

---

## 2. Prior art: full frameworks

### 2.1 Comparison

| Project | Scope and architecture | Concurrency | DI / components | Config | Missing against Spring Boot | Licence | Health |
|---|---|---|---|---|---|---|---|
| [userver](https://github.com/userver-framework/userver) | Microservice framework: HTTP, gRPC, about 10 stores, Kafka, RabbitMQ, OTLP | Stackful coroutines on task processors | Component system, runtime lookup, parallel start | YAML static config with schema, plus JSON dynamic config | See §2.2 | Apache-2.0, [CLA](https://github.com/userver-framework/userver/blob/develop/CONTRIBUTING.md) | v3.3 2026-11-27; 1,637 commits; 34 authors in the last 100; very active |
| [Drogon](https://github.com/drogonframework/drogon) | HTTP/1.x server and client, WebSocket, ORM from existing tables, Redis, views | Event loops; callbacks and C++20 coroutines | [Plugins](https://github.com/drogonframework/drogon/blob/master/lib/inc/drogon/plugins/Plugin.h) with declared dependencies; no constructor injection | One JSON file | DI, HTTP/2 and 3 in a release, gRPC, messaging, security layer, tracing, profiles, migrations | MIT | v1.9.14 2026-10-12; 150 commits; 373 open issues; active |
| [Oat++](https://github.com/oatpp/oatpp) | REST controllers, DTO mapping, Swagger, ORM with simple schema migration | Threads, or its own async coroutines (pre-C++20) † | [`OATPP_CREATE_COMPONENT`](https://github.com/oatpp/oatpp/blob/master/src/oatpp/macro/component.hpp): macro service registry | Code | Same as Drogon, plus maintenance | Apache-2.0 | **At risk.** Last release 2024-12-01, last commit 2025-11-12, **0 commits in 12 months** (§2.3) |
| [POCO](https://github.com/pocoproject/poco) | Broad class libraries: Net, TLS, Data, ActiveRecord, Redis, MongoDB, JWT, SSH, Prometheus, AI/MCP | Threads and thread pools, reactor | `Subsystem` classes in `Util::Application`; no DI | [`LayeredConfiguration`](https://github.com/pocoproject/poco/tree/main/Util/include/Poco/Util): JSON, XML, INI, properties, env | DI, auto-config, declarative web layer, coroutines, messaging, OIDC login | BSL-1.0 | 1.15.4 2026-09-22; 1,239 commits; 4 authors in last 100, top 81. 2.0 in progress, [C++20 minimum](https://github.com/pocoproject/poco) |
| [Seastar](https://github.com/scylladb/seastar) | Shared-nothing engine for databases and brokers (ScyllaDB, Redpanda, Ceph Crimson) | One shard per core; futures and `co_await` | `sharded<T>` services; no DI | Program options † | Everything above HTTP and RPC | Apache-2.0 | 865 commits; very active; newest GitHub tag is 25.05.0 |
| [brpc](https://github.com/apache/brpc) | RPC over many protocols on one port; built-in debug pages, metrics | M:N `bthread` | None | gflags † | DI, data, security, config layers | Apache-2.0 | 1.18.0 2026-09; 519 commits; active |
| [TarsCpp](https://github.com/TarsCloud/TarsCpp) | RPC with a management platform | Threads and coroutines † | Servant objects † | Platform-managed † | Data, security, DI | BSD-3 | v3.0.24 2026-12; 99 commits, top 88/99 |
| [Folly](https://github.com/meta/folly) / [Proxygen](https://github.com/meta/proxygen) / [Wangle](https://github.com/meta/wangle) | Meta base library / HTTP 1–3 server / pipeline library | Futures and `folly::coro` | None | None | It is a toolkit, not a framework | Apache-2.0 / BSD / Apache-2.0 | Weekly tags; very active. Folly makes [no ABI promise between commits](https://github.com/meta/folly) |
| Boost.Asio + [Beast](https://github.com/boostorg/beast) stacks | Low-level HTTP/1.1 and WebSocket | Asio, any completion model | None | None | Everything above the protocol | BSL-1.0 | Boost 1.93, 2026-11; maintained |
| [sogou/workflow](https://github.com/sogou/workflow) | Async engine, HTTP, Redis, MySQL, Kafka | Callback task graphs | None | Struct | Everything above the protocols | Apache-2.0 | v1.1.1 2026-10; 55 commits |
| [yaLanTingLibs](https://github.com/alibaba/yalantinglibs) / [cinatra](https://github.com/qicosmos/cinatra) | C++20 `coro_http`, `coro_rpc`, serialisation | C++20 coroutines | None | None | Everything above | Apache-2.0 / MIT | 0.6.1 / 1.0.0, 2026-04; active, small teams |
| [CppMicroServices](https://github.com/CppMicroServices/CppMicroServices) | OSGi model: bundles, service registry, Declarative Services, Configuration Admin | Threads | **Dynamic service registry**; closest to OSGi DS | [ConfigurationAdmin](https://github.com/CppMicroServices/CppMicroServices/tree/development/compendium) | Web, data, messaging, security, observability | Apache-2.0 | v3.8.13 2026-08; 62 commits; stable, slow |
| [Apache Celix](https://github.com/apache/celix) | OSGi-inspired bundles for C and C++14 | Threads | Service registry, bundles | Properties | Same as above | Apache-2.0 | 2.4.0 2023-10; 93 commits; slow |
| [Ichor](https://github.com/volt-software/Ichor) | "C++20 Microservice Bootstrapping Framework": DI, lifecycle, event loop, io_uring, Redis, etcd | One event loop per thread, coroutines | Runtime DI; dependents stop when a dependency goes | Code | Data, security, messaging, codegen, community | MIT | v0.5.0 2026-02; one author. The README says it is "[mainly my own personal project](https://github.com/volt-software/Ichor)" |
| [TreeFrog](https://github.com/treefrogframework/treefrog-framework) | Rails-style MVC on Qt, ORM, generators | Threads or processes † | None | INI † | DI, messaging, tracing, OIDC | BSD-3 (needs Qt) | v2.12.1 2026-08; 89 commits, top 77 |
| [Wt](https://github.com/emweb/wt) | Server-side UI widgets, ORM (`Wt::Dbo`) | Asio threads † | None | XML † | It solves UI, not services | **GPL-2.0 or commercial** | 4.15.1 2026-12; 846 commits |
| [Qt HTTP Server](https://doc.qt.io/qt-6/qthttpserver-index.html) | Small embedded HTTP server | Qt event loop | Qt objects | None | Its own docs say it "must not be directly exposed to the internet" | **GPL-3.0 or commercial** | Active with Qt |
| [CppCMS](https://github.com/artyom-beilis/cppcms) | Template-based web framework | Threads and async | None | JSON † | Most things | MIT | v2.0.3 2026-12; 7 commits, one author |
| [Crow](https://github.com/CrowCpp/Crow) | Flask-like micro framework | Asio threads; [async support still in development](https://github.com/CrowCpp/Crow) | None | None | Most things | BSD-3 | v1.3.5 2026-10; 239 commits |
| [cpp-httplib](https://github.com/yhirose/cpp-httplib) | Header-only HTTP/1.1 | [Blocking sockets only](https://github.com/yhirose/cpp-httplib) | None | None | Most things | MIT | v0.72.0 2026-12; 770 commits |

### 2.2 userver in depth

**Scale.** The repository holds about [20 MB of C++](https://github.com/userver-framework/userver). The docs say hundreds of in-house services test it, on x86_64 Ubuntu with Clang ([platforms](https://github.com/userver-framework/userver/blob/develop/scripts/docs/en/userver/supported_platforms.md)).

**Component system** ([doc](https://github.com/userver-framework/userver/blob/develop/scripts/docs/en/userver/component_system.md))
- A component is a singleton. It derives from `ComponentBase` and takes `(ComponentConfig const&, ComponentContext const&)`.
- A component asks for a dependency with `context.FindComponent<B>()` in its constructor. The call suspends until `B` is ready.
- All components construct in parallel. Destruction runs in reverse order.
- `main()` lists every component by hand in a `ComponentList`. `load-enabled: false` switches one off.
- Domain classes stay free of the framework. Only components know about components. **This is the best rule to copy. [O]**
- Limits:
  - It is service location, not constructor injection. The type signature does not show the dependency.
  - A missing component is a start-up failure, not a compile error **[I]**.
  - There is no conditional registration ("use mine unless the user has one") **[I]**.
  - The docs say that starting components in unit tests "is quite hard".

**Static config.** Each component returns a JSON-Schema-like YAML from `GetStaticConfigSchema()`. Every entry must have a `description`. Validation runs at start-up. The docs note "plans to use it to generate documentation". This is the nearest thing found to Spring's config metadata.

**Dynamic config** ([doc](https://github.com/userver-framework/userver/blob/develop/scripts/docs/en/userver/dynamic_config.md))
- A dynamic config is one typed `Key<T>` with a default. Code reads it from a cheap, immutable `Snapshot`.
- An updater component polls a config service. The team ships a reference service, [uservice-dynconf](https://github.com/userver-framework/uservice-dynconf).
- Fallbacks run in tiers: remote value, cache file, static override, compiled default.
- Built-in drivers read their timeouts, pool sizes and limits this way, with no restart.
- This is stronger than Spring's `@RefreshScope` for operations **[O]**.

**Code generation: Chaotic** ([schema](https://github.com/userver-framework/userver/blob/develop/scripts/docs/en/userver/chaotic.md), [clients](https://github.com/userver-framework/userver/blob/develop/scripts/docs/en/userver/chaotic_clients.md), [handlers](https://github.com/userver-framework/userver/blob/develop/scripts/docs/en/userver/chaotic_handlers.md))
- Input: JSON Schema, OpenAPI 3.x or Swagger 2.0. Output: C++ types, parsers, serialisers, validators, HTTP clients, handler base classes and config fragments.
- Generated view stubs are never overwritten. This makes a safe edit zone for an agent.
- [SQL files](https://github.com/userver-framework/userver/blob/develop/scripts/docs/en/userver/sql_files.md) become typed query constants, with a coverage check in tests.
- It is schema-first. Nothing generates from C++ types to schema.

**Testing** ([unit](https://github.com/userver-framework/userver/blob/develop/scripts/docs/en/userver/testing.md), [functional](https://github.com/userver-framework/userver/blob/develop/scripts/docs/en/userver/functional_testing.md))
- `UTEST` macros run GoogleTest cases inside the coroutine engine. Time and dynamic config can be mocked.
- `testsuite` is a pytest harness. It starts databases and the real service binary, mocks other services, controls time and cache, and captures logs.
- Testpoints let a Python test observe a named point inside the C++ code.
- One CMake call, `userver_testsuite_add_simple()`, wires it.
- Cost: every service needs a Python toolchain. A dependency of the harness, `uvloop`, is one [reason the Windows port stalled](https://github.com/userver-framework/userver/issues/228).

**Agent readiness.** The repository ships [AGENTS.md](https://github.com/userver-framework/userver/blob/develop/AGENTS.md), numbered rules in [`ai/rules`](https://github.com/userver-framework/userver/tree/develop/ai/rules) and skills for tests and review. **"Built for agents" is not a unique claim.** [POCO](https://github.com/pocoproject/poco/tree/main/ai-agents), [brpc](https://github.com/apache/brpc) and [Quill](https://github.com/odygrd/quill) ship agent files too. Quill also ships a skill for users of the library. The userver and POCO files target contributors more than application authors **[I]**.

**What userver lacks**

| Gap | Evidence |
|---|---|
| Native Windows | [Issue 228](https://github.com/userver-framework/userver/issues/228) open since 2022-12; the [FAQ](https://github.com/userver-framework/userver/blob/develop/scripts/docs/en/userver/faq.md) says use WSL |
| Central packages | No vcpkg port and no ConanCenter recipe found. [vcpkg PR 34575](https://github.com/microsoft/vcpkg/pull/34575) was still in work in 2025-01. In-tree [Conan support](https://github.com/userver-framework/userver/blob/develop/scripts/docs/en/userver/build/build.md) exists |
| OIDC login, JWKS fetch | The new [JWT module](https://github.com/userver-framework/userver/blob/develop/scripts/docs/en/userver/jwt.md) says it "does not fetch keys". Code search for "oidc" finds no feature |
| Migrations runner | None found. The [easy library](https://github.com/userver-framework/userver/blob/develop/scripts/docs/en/userver/libraries/easy.md) embeds one schema in the binary; no versioned runner is documented there |
| HTTP/3 | Not found in the docs. HTTP/2 server support is described as basic |
| Cron scheduling | Code search finds nothing. Periodic tasks and distributed locks exist |
| Standard C++20 coroutines | The engine is stackful. Asio-based libraries do not plug in **[I]** |
| Neutral governance | One company owns it and requires its [CLA](https://github.com/userver-framework/userver/blob/develop/CONTRIBUTING.md). The CLA lets it use a contribution "for any other our project too" |
| Stable API | [Policy](https://github.com/userver-framework/userver/blob/develop/scripts/docs/en/userver/development/stability.md): stable "as long as it does not stand in the way". The [v3.3 changelog](https://github.com/userver-framework/userver/blob/develop/scripts/docs/en/userver/roadmap_and_changelog.md) lists many breaking changes in a minor release |

**The honest argument for building on userver**
- It already has the hard part: the engine, the drivers, deadlines, congestion control, metrics and tests. Our plan would spend years to reach that point **[O]**.
- The licence is Apache-2.0. A layer on top is legal and needs no permission.
- The missing parts (starters, conditions, OIDC, migrations, a metadata file for agents) can sit above it.
- Its component model is sound, and production load has tested it.

**The honest argument against**
- Native Windows is absent. If Windows is a requirement, this alone decides.
- The engine choice is final. Stackful coroutines close the door to the Asio, Boost and `std::execution` ecosystems **[I]**.
- The owner is YANDEX LLC. Some adopters object to that; see the [2022 thread](https://news.ycombinator.com/item?id=32282942).
- Most commits come from inside the company. The maintainers [say so themselves](https://habr.com/ru/companies/yandex/articles/729588/) (2023).

**Recommendation [O].** Decide the platform question first. Linux and macOS only: prototype a starter layer on userver before writing an engine. Native Windows needed: start new, and copy userver's component rule, schema rule, dynamic config and test harness.

### 2.3 Warning: Oat++

Oat++ has 8,665 stars, but little recent maintenance. When we looked in December 2026, the default branch had no commit since 2025-11-12, and `master` was still marked "1.4.0 IN DEVELOPMENT". Since August 2026, outside reporters have filed memory-safety defects, all open: [1101](https://github.com/oatpp/oatpp/issues/1101), [1103](https://github.com/oatpp/oatpp/issues/1103), [1104](https://github.com/oatpp/oatpp/issues/1104), [1109](https://github.com/oatpp/oatpp/pull/1109), [1113](https://github.com/oatpp/oatpp/pull/1113). Do not build on it.

### 2.4 "Spring Boot in C++" repositories

| Project | What it is | State |
|---|---|---|
| [CppBoot](https://github.com/mahirmovsumov/CppBoot) | C++20, Apache-2.0, Windows and Linux. Marks such as `CPPBOOT_CONTROLLER` and `CPPBOOT_GET`; a [libclang generator](https://github.com/mahirmovsumov/CppBoot/blob/main/docs/architecture/009-code-generation.md) finds missing beans, duplicates and cycles at build time. Has web, PostgreSQL, SQLite, migrations, JWT, roles, actuator, Prometheus, CLI, `doctor`, generated repositories | Created 2026-10-30. 68 commits in 20 days, about 1.2 MB of C++. 0 stars, 0 forks, [not released, no independent security review](https://github.com/mahirmovsumov/CppBoot). Database calls block the calling thread |
| [Hical](https://github.com/Hical61/Hical) | C++20 web framework on Boost.Asio with optional C++26 reflection | 63 stars, v2.7.3 2026-11, 309 commits, one main author |
| [Skirnir](https://github.com/gilmar-sales/Skirnir) | C++26 reflection IoC container, .NET style: scopes, keyed services, `ValidateOnBuild` | 0 stars, active |
| [summer](https://github.com/YeluoRain/summer) | C++17 compile-time DI on Boost.Describe and Hana, aimed at Java developers | 4 stars, active |
| [Spring.cpp](https://github.com/KshitijJha7/Spring.cpp) | C++17 IoC with YAML injection | "Work in progress", last push 2026-06 |
| [MiniSpring](https://github.com/tokomoko/MiniSpring) | C++17 learning project: ORM, migrations, security | 0 stars |
| [Balau](https://github.com/borasoftware/balau) | "Enterprise quality" C++17 framework with injector and config | 16 stars; Windows port still pending; 1 commit in 12 months |
| [Autowiring](https://github.com/leapmotion/autowiring) | C++11 IoC from Leap Motion | Last commit 2018 |

**What CppBoot means for us**
- The idea is not new, and one person can produce the visible surface in three weeks **[I]**. The surface has no protective value.
- The hard and valuable parts remain: production proof, a security review, async data access, an ecosystem and long maintenance **[O]**.
- Read its [architecture records](https://github.com/mahirmovsumov/CppBoot/tree/main/docs/architecture) before we write ours. They answer the same questions. Its rule that unknown settings are errors, and its clear generator limits, are worth study.

---

## 3. Dependency injection libraries

| Library | Model | Diagnostics | Compile cost | Licence | Health | vcpkg |
|---|---|---|---|---|---|---|
| [Boost.DI (boost-ext)](https://github.com/boost-ext/di) | Compile time, header-only, C++14. **Not an official Boost library** | Compile-time errors | Disputed, see below | BSL-1.0 | 1.3.2 2025-04; 5 commits; 86 open issues, e.g. [579](https://github.com/boost-ext/di/issues/579) "contextual bindings are broken" | no |
| [Google Fruit](https://github.com/google/fruit) | Compile-time checks, runtime injector, components as functions; Guice-inspired | Compile-time errors, plus some runtime | Linear per file in its own tests | Apache-2.0 | 3.7.1 **2023-01**; 2 commits | 3.7.1 |
| [Kangaru](https://github.com/gracicot/kangaru) | Header-only, service definitions or `autowire` hooks, C++11+ | Compile-time errors † | Not found | MIT | 4.3.2 2024-04; 5 commits; a `dev-5.x.y` branch exists | 4.3.2 |
| [Hypodermic](https://github.com/ybainier/Hypodermic) | Runtime container, Autofac style | Exceptions at resolve † | Not found | MIT | 2.5.3 2021; last commit 2023-03 | yes |
| [Dingo](https://github.com/romanpauk/dingo) | Runtime **or** compile-time registration, no macros or base classes in user types, C++17–26 | Not studied | Not found | MIT | 0.2.0 2026-04; 139 commits; 48 stars, top 93/100 | 0.2.0 |
| [Skirnir](https://github.com/gilmar-sales/Skirnir) | C++26 reflection | Start-up validation | Not found | MIT | Active, 0 stars | no |

**Compile cost: the authors disagree, so trust neither**

| Source | Case | Fruit | Boost.DI | Plain code |
|---|---|---|---|---|
| [Fruit wiki](https://github.com/google/fruit/wiki/benchmarks), 2020, Clang 10 | 250 classes, full build | 16 s | 58 s | 5.8 s |
| Same | 250 classes, 5 files touched | 4 s | 57 s | 4.6 s |
| Same | 250 classes, stripped size | 947 KB | 1,464 KB | 166 KB |
| [Boost.DI docs](https://boost-ext.github.io/di/benchmarks.html), Clang 3.7 | 1,024 types | 69.6 s | 4.9 s | 0.4 s |

Each author's own benchmark shows his library ahead. Both show a real cost over plain code. The test shapes differ.

**Conclusions [O]**
- No library here is safe to make our foundation. The four older ones (Boost.DI, Fruit, Kangaru, Hypodermic) have almost no activity.
- Our container needs things none of them combine: conditions, profiles, lifecycle, config binding and a graph that a tool can read.
- Generate plain construction code with a generator. It compiles at plain-code cost and gives us control of the error text. CppBoot shows that the approach works on a small scale.
- Fallback: Dingo for the runtime case.

---

## 4. Building blocks

Each table gives a first choice, then a fallback. "Coro" means usable from C++20 `co_await` without our own adapter.

### 4.1 Runtime, networking and protocols

| Capability | First choice | Fallback | Reason |
|---|---|---|---|
| Async runtime and IO | [Asio](https://github.com/chriskohlhoff/asio) / [Boost.Asio](https://github.com/boostorg/asio) — BSL-1.0; Coro †; Windows, Linux, macOS †; vcpkg | [Corosio](https://github.com/cppalliance/corosio) + [Capy](https://github.com/cppalliance/capy) (watch, see below) | The largest set of ready clients (Boost.MySQL, Redis, MQTT, asio-grpc) uses it. Risk: top author 91/100, 924 open issues |
| Structured concurrency | [Boost.Cobalt](https://github.com/boostorg/cobalt) — BSL-1.0, on Asio | [libcoro](https://github.com/jbaldwin/libcoro) — Apache-2.0, v0.17.0 2026-11 | Gives tasks, channels and joins on top of Asio † |
| Senders | [stdexec](https://github.com/NVIDIA/stdexec) — Apache-2.0 with LLVM exception | none | Interop only. Its README says it is "experimental" and "APIs may change without notice" |
| io_uring | [liburing](https://github.com/axboe/liburing) — MIT, through Asio † | Corosio | Do not write our own |
| HTTP/1.1 and WebSocket | [Boost.Beast](https://github.com/boostorg/beast) — BSL-1.0; Coro through Asio | [Boost.HTTP](https://github.com/cppalliance/http) (sans-I/O, "currently NOT an official Boost library") | Mature and portable |
| HTTP/2 | [nghttp2](https://github.com/nghttp2/nghttp2) — MIT, v1.72.0 2026-12 | [Proxygen](https://github.com/meta/proxygen) | C state machine; we write the Asio session. The old [nghttp2-asio](https://github.com/nghttp2/nghttp2-asio) has not moved since 2023 |
| HTTP/3 | [ngtcp2](https://github.com/ngtcp2/ngtcp2) + [nghttp3](https://github.com/ngtcp2/nghttp3) — MIT | [msquic](https://github.com/microsoft/msquic) — MIT — with nghttp3 | Defer it. One author writes ngtcp2 and nghttp3. A gateway can end HTTP/3 |
| HTTP client | [libcurl](https://github.com/curl/curl) — curl licence; vcpkg | Beast; later [Burl](https://github.com/cppalliance/burl) | Best protocol coverage. The multi API needs an Asio bridge |
| TLS | [OpenSSL](https://github.com/openssl/openssl) — Apache-2.0 | [AWS-LC](https://github.com/aws/aws-lc) (no vcpkg port) or [Botan](https://github.com/randombit/botan) (BSD-2) | All other libraries expect it. vcpkg is on 3.5.10; upstream is on 4.1.1 |

**Capy and Corosio are real, and not settled.** Both are C++20 coroutine-only libraries by the C++ Alliance. They call Corosio the "successor" to Boost.Asio. The [formal Boost review](https://docs.cppalliance.org/formal-reviews/review-results.html) of June–July 2026 ended "conditionally accepted", and a **re-review is scheduled for 20–25 January 2027**. No tagged release exists. vcpkg has snapshot ports (`capy`, `corosio`, 2026-12-16). [nativepg](https://github.com/anarthal/nativepg) already builds on them. Keep our IO behind a thin internal interface so that we can move **[O]**.

**No standard networking to wait for.** The author of Beast and Capy records "[a decade without networking in the C++ standard](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4099r1.pdf)". He has an interest in the subject and says so. The 2021 polls are in [P2453](https://open-std.org/JTC1/SC22/WG21/docs/papers/2022/p2453r0.html).

### 4.2 Data formats and reflection

| Capability | First choice | Fallback | Reason |
|---|---|---|---|
| JSON | [Glaze](https://github.com/stephenberry/glaze) — MIT, **C++23**, v9.1.0; vcpkg | [simdjson](https://github.com/simdjson/simdjson) — Apache-2.0 — for parsing; [Boost.JSON](https://github.com/boostorg/json) for a DOM | Direct struct mapping with no macros, [JSON Schema output](https://stephenberry.github.io/glaze/json-schema/), and a [C++26 reflection mode](https://stephenberry.github.io/glaze/p2996-reflection/) |
| JSON for user code | [nlohmann/json](https://github.com/nlohmann/json) — MIT | [yyjson](https://github.com/ibireme/yyjson) — MIT, C | Users and agents know it. Offer an adapter |
| YAML | [yaml-cpp](https://github.com/jbeder/yaml-cpp) — MIT, 0.9.0 | [rapidyaml](https://github.com/biojppm/rapidyaml) — MIT; Glaze YAML | We need line numbers for config errors. yaml-cpp nodes have marks † |
| TOML | [toml++](https://github.com/marzer/tomlplusplus) — MIT | Glaze TOML | Stable. toml11 had 0 commits in 12 months |
| Struct reflection, C++23 | [Boost.PFR](https://github.com/boostorg/pfr) — BSL-1.0 (aggregates) | [reflect-cpp](https://github.com/munich-data-engineering/reflect-cpp) — MIT, C++20/26, moved from `getml` | reflect-cpp adds validation and many formats |
| Annotated classes | [Boost.Describe](https://github.com/boostorg/describe) — BSL-1.0 (macros) | Our generator | PFR cannot see constructors or private members † |
| Enums | [magic_enum](https://github.com/Neargye/magic_enum) — MIT, 0.10.0 | Boost.Describe | Known value-range limit † |
| Binary, RPC | [protobuf](https://github.com/protocolbuffers/protobuf) — BSD-3 | [FlatBuffers](https://github.com/google/flatbuffers), [Cap'n Proto](https://github.com/capnproto/capnproto) | gRPC needs it |

### 4.3 Data stores

| Capability | First choice | Fallback | Reason |
|---|---|---|---|
| PostgreSQL | [libpq](https://www.postgresql.org/docs/current/libpq.html) in non-blocking mode with our Asio wrapper — PostgreSQL licence; vcpkg 18.4 | [libpqxx](https://github.com/jtv/libpqxx) — BSD-3, C++20, 8.0.2 — on a thread pool (blocking †) | **No mature coroutine client exists.** [nativepg](https://github.com/anarthal/nativepg) (BSL-1.0) is the one to watch: untagged, 28 stars |
| MySQL, MariaDB | [Boost.MySQL](https://github.com/boostorg/mysql) — BSL-1.0; Coro; own protocol code | [MariaDB Connector/C](https://github.com/mariadb-corporation/mariadb-connector-c) — LGPL-2.1 | Avoids the GPL client completely |
| SQLite | [SQLiteCpp](https://github.com/SRombauts/SQLiteCpp) — MIT | sqlite3 C API — public domain | Thin RAII. Not `sqlite_orm` (AGPL) |
| Redis, Valkey | [Boost.Redis](https://github.com/boostorg/redis) — BSL-1.0; Coro; needs RESP3 | [redis-plus-plus](https://github.com/sewenew/redis-plus-plus) — Apache-2.0 — for Cluster | Native Asio |
| MongoDB | [mongo-cxx-driver](https://github.com/mongodb/mongo-cxx-driver) — Apache-2.0 | none | Official. Blocking API †, so use a thread pool |
| Typed SQL | [sqlpp23](https://github.com/rbock/sqlpp23) — BSD-2, **C++23**, tag 0.70; vcpkg | [SOCI](https://github.com/SOCI/soci) — BSL-1.0 | Checks queries at compile time. Needs GCC 14.2, Clang 20.1 or MSVC 19.44. Pre-1.0 |
| ORM style | [sqlgen](https://github.com/munich-data-engineering/sqlgen) — MIT, C++20, on reflect-cpp | sqlpp23 with our repository layer | 206 stars, 26 commits: promising, thin |
| ODBC | [nanodbc](https://github.com/nanodbc/nanodbc) — MIT | SOCI | SQL Server and Oracle reach |
| Migrations | **Gap.** Our own library | [dbmate](https://github.com/amacneil/dbmate) — MIT (external Go tool) | See §5 |

### 4.4 Messaging and RPC

| Capability | First choice | Fallback | Reason |
|---|---|---|---|
| Kafka | [librdkafka](https://github.com/confluentinc/librdkafka) — BSD-2, v2.16.0; vcpkg | none | The only serious client. We write the coroutine layer. [modern-cpp-kafka](https://github.com/morganstanley/modern-cpp-kafka) is **archived**; [cppkafka](https://github.com/mfontanini/cppkafka) stopped in 2024-01 |
| RabbitMQ (AMQP 0-9-1) | [rabbitmq-c](https://github.com/alanxz/rabbitmq-c) — MIT, v0.18.2 2026-12 | [rmqcpp](https://github.com/bloomberg/rmqcpp) — Apache-2.0; [AMQP-CPP](https://github.com/CopernicaMarketingSoftware/AMQP-CPP) — Apache-2.0 | AMQP-CPP has the better async design †, but no commit since 2025-06 |
| AMQP 1.0 | [Qpid Proton](https://github.com/apache/qpid-proton) — Apache-2.0 | none | Azure Service Bus, ActiveMQ |
| NATS | [nats.c](https://github.com/nats-io/nats.c) — Apache-2.0 | none | Official; runs on Windows |
| MQTT | [Boost.MQTT5](https://github.com/boostorg/mqtt5) — BSL-1.0; Coro | [paho.mqtt.cpp](https://github.com/eclipse-paho/paho.mqtt.cpp) — EPL-2.0/EDL-1.0 | Native Asio |
| gRPC | [grpc](https://github.com/grpc/grpc) + [asio-grpc](https://github.com/Tradias/asio-grpc) — Apache-2.0; Coro | gRPC callback API | asio-grpc removes the completion-queue code. Risk: one main author |

### 4.5 Observability

| Capability | First choice | Fallback | Reason |
|---|---|---|---|
| Traces, metrics, logs | [opentelemetry-cpp](https://github.com/open-telemetry/opentelemetry-cpp) — Apache-2.0, v1.30.0, "Stable across all 3 signals"; vcpkg | none | Official. **Trap:** the default context is [thread-local](https://www.github.com/open-telemetry/opentelemetry-cpp/discussions/2588), so an active span does not follow a coroutine to another thread. We must supply our own context storage |
| Prometheus | OpenTelemetry's Prometheus exporter † | [prometheus-cpp](https://github.com/jupp0r/prometheus-cpp) — MIT, last release 2024-11 | One metrics API, not two |
| Logging | [Quill](https://github.com/odygrd/quill) — MIT, v14.1.0, async, structured JSON | [spdlog](https://github.com/gabime/spdlog) — MIT | Quill has JSON output and a background thread. spdlog is better known. Risk: Quill top author 98/100. Hide it behind our facade |
| Formatting | `std::format` | [fmt](https://github.com/fmtlib/fmt) — MIT | Fewer dependencies in C++23 |

### 4.6 Security

| Capability | First choice | Fallback | Reason |
|---|---|---|---|
| JWT | [jwt-cpp](https://github.com/Thalhammer/jwt-cpp) — MIT, v0.7.3 2026-11; vcpkg | [cjose](https://github.com/OpenIDC/cjose) — MIT — for JWE | Small and maintained. We add JWKS fetch, cache and rotation |
| OAuth2, OIDC | **Gap.** Our own library | [liboauth2](https://github.com/OpenIDC/liboauth2) — Apache-2.0 | liboauth2 is active and broad, but its README says the API is "not (yet) stable". It targets Apache and NGINX plugins, uses autotools and has no vcpkg port. Good as a reference |
| Password hashing | [libsodium](https://github.com/jedisct1/libsodium) (Argon2id) — ISC; vcpkg | OpenSSL 3.2+ Argon2 † | The Argon2 [reference code](https://github.com/P-H-C/phc-winner-argon2) stopped in 2021 |
| Authorisation rules | Our own annotations and filters | [casbin-cpp](https://github.com/apache/casbin-cpp) — Apache-2.0; [cel-cpp](https://github.com/cel-expr/cel-cpp) — Apache-2.0 | CEL could take the place of Spring's expression language **[O]** |

### 4.7 Application services, testing and tooling

| Capability | First choice | Fallback | Reason |
|---|---|---|---|
| Cron parsing | [croncpp](https://github.com/mariusbancila/croncpp) — MIT, 2026-08; vcpkg | [libcron](https://github.com/PerMalmberg/libcron) — MIT | Parses only. We build the scheduler |
| Resilience | **Gap.** Our own | none found | §5 |
| Validation | Our own annotations, checked by the generator | reflect-cpp validators; [cpp-validator](https://github.com/evgeniums/cpp-validator) — BSL-1.0, 62 stars | No standard answer |
| JSON Schema | [valijson](https://github.com/tristanpenman/valijson) — BSD-2 | [json-schema-validator](https://github.com/pboettch/json-schema-validator) — MIT | Not Sourcemeta Blaze (AGPL). The vcpkg port named `blaze` appears to be a different library **[I]** |
| Templates | [inja](https://github.com/pantor/inja) — MIT | Glaze Stencil/Mustache | Needs nlohmann/json |
| CLI | [CLI11](https://github.com/CLIUtils/CLI11) — BSD-3 | Boost.Program_options | Standard choice |
| Unit tests | [GoogleTest](https://github.com/google/googletest) — BSD-3, 1.18.0 | [Catch2](https://github.com/catchorg/Catch2) — BSL-1.0 | Includes mocks, and agents know it |
| Real dependencies in tests | [cppudge/testcontainers-cpp](https://github.com/cppudge/testcontainers-cpp) — Apache-2.0, C++20, Linux and Windows | [testcontainers-native](https://github.com/testcontainers/testcontainers-native) — MIT | **Both weak.** The first is six months old with 5 stars. The official one calls itself "a prototype" and needs a Go shared library |
| Benchmarks | [Google Benchmark](https://github.com/google/benchmark) — Apache-2.0 | [nanobench](https://github.com/martinus/nanobench) — MIT | Standard choice |
| Fuzzing | [FuzzTest](https://github.com/google/fuzztest) — Apache-2.0 | libFuzzer | Works with GoogleTest. No vcpkg port |
| MCP | Our own on the web layer | [POCO AI/MCP](https://github.com/pocoproject/poco/tree/main/AI/MCP) — BSL-1.0; [cpp-mcp](https://github.com/hkr04/cpp-mcp) — MIT | No official C++ SDK found |

### 4.8 Licence traps

| Item | Licence | Rule for us |
|---|---|---|
| [ODB](https://github.com/codesynthesis-com/odb/blob/master/LICENSE) | Compiler GPL-3.0-only; runtimes GPL-2.0-only or commercial; Oracle and SQL Server runtimes non-commercial or commercial | Never link |
| [MySQL Connector/C++](https://github.com/mysql/mysql-connector-cpp), `libmysql` | GPL-2.0 with the Universal FOSS Exception, or commercial | Never a default. Use Boost.MySQL |
| [MariaDB Connector/C](https://github.com/mariadb-corporation/mariadb-connector-c), [C++](https://github.com/mariadb-corporation/mariadb-connector-cpp) | LGPL-2.1 | Static linking brings relink duties. sqlgen and sqlpp23 use it for MySQL |
| [sqlite_orm](https://github.com/fnc12/sqlite_orm) | AGPL-3.0, or MIT after payment | Never a default |
| [Wt](https://github.com/emweb/wt/blob/master/LICENSE) | GPL-2.0 or commercial | Do not use |
| [Qt HTTP Server](https://doc.qt.io/qt-6/qthttpserver-index.html) | GPL-3.0 or commercial | Do not use |
| [wolfSSL](https://github.com/wolfSSL/wolfssl) | GPL-3.0 or commercial | Optional backend only |
| [Mongoose](https://github.com/cesanta/mongoose/blob/master/LICENSE) | GPL-2.0 or commercial | Do not use |
| [Sourcemeta Blaze](https://github.com/sourcemeta/blaze/blob/main/LICENSE), [Core](https://github.com/sourcemeta/core/blob/main/LICENSE) | AGPL-3.0 or commercial | Do not use |
| [VMime](https://github.com/kisli/vmime) | GPL-3.0 | Use [mailio](https://github.com/karastojko/mailio) (BSD) |
| [Liquibase](https://github.com/liquibase/liquibase/blob/master/LICENSE.txt) | Functional Source License 1.1 | Not open source today. Do not bundle |
| [AFL++](https://github.com/AFLplusplus/AFLplusplus) | GitHub reports AGPL-3.0 | Developer tool only. Never ship |
| [Jinja2Cpp](https://github.com/jinja2cpp/Jinja2Cpp), [libjwt](https://github.com/benmcollins/libjwt) | MPL-2.0 | Acceptable, file-level copyleft |

### 4.9 Choices without recent maintenance that still rank high in searches

- [cpprestsdk](https://github.com/microsoft/cpprestsdk): **archived**.
- [websocketpp](https://github.com/zaphoyd/websocketpp): last release 2020; no vcpkg port.
- [concurrencpp](https://github.com/David-Haim/concurrencpp): last commit 2023. [cppcoro](https://github.com/lewissbaker/cppcoro): last commit 2022.
- [RapidJSON](https://github.com/Tencent/rapidjson): last release 2016; 1 commit in 12 months.
- [cpp-netlib](https://github.com/cpp-netlib/cpp-netlib): stopped in 2023.

Coding agents learned from old code and will suggest these **[O]**. Our agent guidance must name them.

---

## 5. Gaps: where our own work goes

"Not found" means that repository and code search gave no credible, maintained, permissive C++ library.

| # | Capability | What exists | Verdict |
|---|---|---|---|
| 1 | Auto-configuration with conditions and starters | No framework in §2.1 documents it. userver lists components by hand | **Not found.** The core of our value |
| 2 | Config metadata (names, types, defaults and docs in a file a tool can read) | userver has per-component schemas | **Partial.** Not found as an exported artefact. High value for agents |
| 3 | Profiles, relaxed binding, config origin tracking | POCO layers sources; CppBoot has profiles | Partial |
| 4 | Declarative transactions (`@Transactional` semantics, propagation, async-safe) | Explicit transaction objects everywhere | **Not found** |
| 5 | OIDC login (authorisation code, PKCE, discovery, session) | liboauth2, a C engine for web-server plugins; small projects | **Not found** as a C++ framework library |
| 6 | OAuth2 resource server with JWKS rotation | jwt-cpp checks tokens only | Partial |
| 7 | Security filter chain, method security, CSRF, sessions | userver auth checkers; Drogon filters. A Drogon maintainer: "[we won't add our own security implementation as we don't have the possibility of audits](https://github.com/drogonframework/drogon/issues/682#issuecomment-824249428)" | **Not found** as one design |
| 8 | Embedded schema migrations | Oat++ (stalled), [sqlift](https://github.com/marcelocantos/sqlift) (0 stars), [QSqlMigrator](https://github.com/hicknhack-software/QSqlMigrator) (archived) | **Not found** |
| 9 | Resilience: circuit breaker, bulkhead, retry, rate limit | Inside userver and brpc, not reusable. GitHub search gave nothing credible | **Not found** |
| 10 | Mature coroutine PostgreSQL client on Asio or C++20 | nativepg (early); userver's driver is tied to its engine | **Gap in maturity** |
| 11 | Kafka and RabbitMQ listeners with coroutines, dead-letter and retry | C clients only | **Not found** |
| 12 | Scheduler with cron and a cluster lock | croncpp parses only | **Not found** |
| 13 | Actuator: health groups, info, loggers, config and bean graph over HTTP | userver has ping, log level and monitor handlers; brpc has debug pages | Partial |
| 14 | Trace context across coroutines | OpenTelemetry has the extension point | We write the storage |
| 15 | Test slices and bean replacement | userver testsuite is the best, and needs Python | Partial |
| 16 | Testcontainers of production quality | Two weak projects | Contribute to one |
| 17 | Transactional outbox, saga, batch, workflow | Nothing | **Not found** |
| 18 | Project generator and `doctor` command | userver and Drogon have generators; CppBoot has both commands | Partial |

---

## 6. Compiler fact that shapes the design

- [GCC 16](https://gcc.gnu.org/gcc-16/changes.html) (16.1, April 2026) implements C++26 reflection (P2996) as experimental, behind `-std=c++26 -freflection`.
- The Clang version is a [Bloomberg fork](https://github.com/bloomberg/clang-p2996). Its default branch shows no commit since 2025-06. No mainline Clang support was found.
- MSVC: no status found.
- Annotations (P3394) differ in spelling between the two, by a [secondary source](https://wrocpp.github.io/toolset/compiler-support/).
- Consequence **[I]**: C++23 needs a generator or macros. Design the markers so that a reflection backend can replace the generator with no change to user code. Skirnir, Hical and Glaze show the direction.

---

## 7. Why earlier attempts did not become "the Spring of C++"

No maintainer was found who answers this exact question. The evidence below is indirect. Each row gives the source first and the reading second.

| Evidence | Source | Reading [I] |
|---|---|---|
| A user asked Drogon for DI "kind of the way that Spring does it". The maintainer answered: "I recommend using plugins" | [Drogon 1304](https://github.com/drogonframework/drogon/issues/1304) | Web frameworks stop at the web layer by choice |
| Drogon declines its own security code for lack of audits | [Drogon 682](https://github.com/drogonframework/drogon/issues/682#issuecomment-824249428) | Security needs money and reviewers, not only code |
| Drogon 2.0 was opened for discussion in 2021 and is still open. HTTP/2 was requested in 2020; on it, "I am just busy" (2024) | [682](https://github.com/drogonframework/drogon/issues/682), [349](https://github.com/drogonframework/drogon/issues/349) | Volunteer capacity is the limit |
| About 45% of developers call managing libraries a **major** pain, and about 43% say the same of build times (1,257 respondents). These were the top two pains in 2024. The labels and figures were matched by hand from extracted PDF text **[I]** | [ISO C++ survey 2024](https://isocpp.org/files/papers/CppDevSurvey-2024-summary.pdf) | A many-library ecosystem costs more in C++ than in Java with Maven |
| In 2026 the summary of write-in answers still puts package management first and build speed third. The survey marks that summary as AI-generated | [ISO C++ survey 2026](https://isocpp.org/files/papers/CppDevSurvey-2026-summary.pdf) | Not solved in two years |
| CppCMS's author says C++ is rarely used for the web because of compilation needs and slower iteration. He sends small projects to Django or Rails | [CppCMS](http://cppcms.com/wikipp/en/page/when_to_use_cppcms) | The authors aimed at a narrow performance market |
| "Most enterprises want to focus on developer productivity" | [HN 2020, one comment](https://news.ycombinator.com/item?id=24144457) | Demand side. An anecdote, not data |
| userver maintainers: outside users are a major source of build issues, and supporting many OS, compiler and library combinations had no simple solution | [Habr 2023](https://habr.com/ru/companies/yandex/articles/729588/) (Russian, read in translation) | Portability work grows with adoption |
| userver's Windows request has been open for four years | [228](https://github.com/userver-framework/userver/issues/228) | Company frameworks serve company platforms |
| A Boost reviewer of boost-ext/DI in 2021 expected rejection and was not persuaded by the tutorial | [Boost list](https://lists.boost.org/archives/list/boost@lists.boost.org/message/PO2WBUUISDT7X3EUP3RJQE7IHRHWCIHY) | DI must be explained to C++ developers, not assumed. Final review result: not found |
| Four WG21 decisions "produced a decade without networking in the C++ standard" | [P4099R1](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4099r1.pdf) (interested author) | Each framework built its own engine, so parts do not combine |
| cpprestsdk is archived, Autowiring stopped in 2018, Oat++ has stalled | §2, §4.9 | One sponsor or one author is a single point of failure |

**Opinion [O].** Five causes, in order of weight:
1. **No shared foundation.** Java has one runtime, one servlet standard and one build repository. C++ has many engines and no common one.
2. **No funding model** for the dull parts: security, compatibility, documentation, long-term support.
3. **No reflection**, so each project chose macros, templates or hand wiring, and paid in ergonomics.
4. **Weak demand.** Teams that want productivity choose another language. Teams that choose C++ want control.
5. **Scope.** Most projects stopped at HTTP.

Agents weaken cause 3 and part of cause 2. They do not touch cause 1 or 4.

---

## 8. The strongest argument against building this

1. **Java closed much of the gap.** Spring Boot has native images. Its docs say they run "[with a smaller memory footprint and with much faster startup times](https://docs.spring.io/spring-boot/reference/packaging/native-image/introducing-graalvm-native-images.html)" than the JVM. They have limits: fixed classpath, fixed beans, restricted conditions. "Fast and small" alone is not enough.
2. **userver exists**, has years of production use and an Apache licence.
3. **Rust competes for the same buyer**, with memory safety. [spring-rs](https://docs.rs/crate/spring/0.4.6/source/DI.md) and [Pavex](https://www.lpalmieri.com/posts/a-taste-of-pavex-rust-web-framework) already do compile-time DI. A new network-facing C++ framework must answer this.
4. **The surface is cheap to copy.** CppBoot shows it.

**What could still justify it [O]**
- Teams with large existing C++ code who need services around it, with no second runtime.
- One framework for native Windows and Linux. userver does not run natively on Windows.
- A design where the wiring graph, the config metadata and the error text are outputs that an agent can read. No project found does this fully.

---

## 9. Not verified

- Adoption of userver outside its owner. No list of external users was found.
- Final outcome of the 2021 Boost.DI review.
- Current compile times of any DI library. The only figures are from 2020 or older.
- 2025 and 2026 percentages of the ISO survey. The charts are images.
- Runtime performance claims. None were reproduced.
- Every item marked †.
- Legal effect of the CLA for userver.

## Addendum, 2026-12-24: GraphQL servers in C++

Checked through the GitHub API and the project's README, for D-33. Nothing was built.

| Library | Licence | State |
|---|---|---|
| [cppgraphqlgen](https://github.com/microsoft/cppgraphqlgen) | MIT | Generates C++ service code from a GraphQL schema. Windows and Linux, C++20 with coroutines, in vcpkg. Newest commit seen 2026-09-15. Newest releases date from late 2024: 4.5.9, and 5.0.0-rc4 which never became final |
| [libgraphqlparser](https://github.com/graphql/libgraphqlparser) | MIT | A parser only. Archived |

One maintained choice exists, and its release pace is a risk **[I]**.
