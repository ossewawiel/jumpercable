# 04: Footprint evidence, and "enterprise and cloud ready" as testable requirements

Research date: 2026-12-24.

**How to read the claims**

- A claim with a URL and no mark: the page, file or data set was opened and read.
- Exception: the RFC texts, OpenID Connect documents, Landlock, STL-Hardening wiki, ClusterFuzzLite, CloudEvents conformance, and the Kubernetes Secrets and HPA pages are cited as governing references. Their titles or addresses were checked; their full text was not read for this document.
- **[S]**: seen only in a search-result summary. Confirm before quoting it in public.
- **[I]**: inference or proposal by this document. No source states it.
- **not found**: searched for, nothing solid.
- Requirement IDs (`FP-`, `CN-`, `EN-`, `CT-`, `MS-`) are proposals. Each one is worded so that a machine can check it.
- Legal points (CRA, licences, patents) are a reading of the texts, not legal advice.

---

## 0. Verdict

| Question | Answer | Basis |
|---|---|---|
| Does "fast, smaller running footprint" hold against Spring Boot on the JVM? | **Yes, by a wide margin.** Same trivial test: 510 MiB against 72 MiB for Drogon. In a realistic application Spring Boot 4.1 needs 10.9 s to first response and 647 MiB; no C++ figure exists for that application. | 1.2, 1.3 |
| Against Spring Boot native image? | **Probably, by a much smaller gap [I].** Spring 4 native: 2.1 s, 175 MiB under load. No like-for-like C++ measurement exists. | 1.2 |
| Against Quarkus native? | Smaller again, and unproven [I]: 0.5 s, 116 MiB under load. | 1.2 |
| Against .NET (JIT or AOT)? | Yes on memory and idle CPU. Modest on cold start. | 1.3, 1.4 |
| Against Go? | **Marginal.** Similar memory and cold start. C++ uses less CPU per request than `net/http`; Go's `fiber` and `fasthttp` close most of that. | 1.3, 1.4 |
| Against Rust (Axum, Actix, hyper, ntex)? | **No. It is a tie.** cinatra (C++) leads some HttpArena profiles; Rust leads Lambda cold start, TechEmpower Fortunes and median CPU per request. | 1.3 to 1.5 |
| Is footprint enough as the only reason? | **No [I].** Rust delivers the same footprint with memory safety. | 6 |

**A reason that survives the comparison [I]:** *Spring-class cohesion (configuration, dependency injection, data, security, observability, health) for teams that must be in C++, at a native footprint, with a published memory-safety position.* "Must be in C++" means existing C++ code, C++-only libraries, C++ staff, or domains such as trading, games, telecoms, robotics, media, ML inference and embedded gateways. Lead with cohesion and C++ reach. Use footprint as proof, not as the headline.

**The largest internal risk [I]:** footprint belongs to an application, not to a language. `userver`, which has the broadest feature set of the C++ frameworks here [I], uses 2.8 times the memory and 2.8 times the idle-load CPU of Drogon in the same test (1.3). A framework as wide as Spring can lose its own reason unless a build gate protects it.

---

## 1. Footprint and speed evidence

### 1.1 Status of the public benchmarks

| Benchmark | Status on 2026-12-24 | Use |
|---|---|---|
| TechEmpower Framework Benchmarks | **Ended.** Sunset notice 2026-03-24; repository archived and read-only ([issue 10932](https://github.com/TechEmpower/FrameworkBenchmarks/issues/10932)). Last round: 23, 2025-03-17 ([post](https://www.techempower.com/blog/2025/03/17/framework-benchmarks-round-23/)). | Historical only. The notice names no successor. |
| HttpArena | Active; commits daily ([repo](https://github.com/MDA2AV/HttpArena), [site](https://http-arena.com/)). 182 stars. One account has most of the commits. Includes Drogon, userver, cinatra, Axum, Actix, Go, .NET, Spring Boot, Quarkus. | The closest successor in practice [I]. Not an institution. No startup-time profile seen. |
| quarkusio/spring-quarkus-perf-comparison | Active; results published as JSON ([code](https://github.com/quarkusio/spring-quarkus-perf-comparison), [data](https://github.com/quarkusio/benchmarks)). | **Best source for Spring numbers**: realistic app, startup, RSS and throughput, dedicated lab. Run by the Quarkus team, a competitor of Spring. |
| maxday/lambda-perf | Active; runs daily ([repo](https://github.com/maxday/lambda-perf)). | Cold start of hello-world functions, including C++. |

### 1.2 Spring Boot and Quarkus: REST + JPA/Hibernate + PostgreSQL + OpenTelemetry

- Who: Quarkus team lab. Run 2026-11-03, "tuned" scenario, 3 iterations, averages.
- Versions: Spring Boot 4.1.2 and 3.5.16, Quarkus 3.40.1.1, Temurin 25.0.5, GraalVM CE 25.
- Conditions: Xeon Gold 5218, RHEL 9.6, **app pinned to 4 CPUs**, `-Xms512m -Xmx512m`, file-system caches dropped, database and load generator on separate cores.
- Data: [results-latest-tuned.json](https://github.com/quarkusio/benchmarks/blob/8e035a7c97dcc591ba06477bb7707e2c31d69df4/results/spring-quarkus-perf-comparison/results-latest-tuned.json).

| Variant | Time to first response (ms) | RSS after first request (MiB) | Max RSS under load (MiB) | Throughput (tps) | Build (s) |
|---|---:|---:|---:|---:|---:|
| Spring Boot 4 JVM | 10,891 | 500 | 647 | 2,971 | 8 |
| Spring Boot 4 JVM, virtual threads | 10,685 | 495 | 818 | 9,898 | 9 |
| Spring Boot 4 + Leyden AOT cache | 8,142 | 484 | 643 | 2,780 | 29 |
| **Spring Boot 4 native** | **2,085** | **274** | **175** | 2,098 | 467 |
| Spring Boot 3 native | 1,029 | 190 | 160 | 2,461 | 422 |
| Quarkus 3 JVM | 4,504 | 282 | 583 | 14,203 | 16 |
| Quarkus 3 + Leyden | 1,902 | 295 | 523 | 14,247 | 66 |
| **Quarkus 3 native** | **493** | **73** | **116** | 5,126 | 310 |

What this says:

- Native image fixes startup and memory and pays in throughput and build time. The Quarkus team states that going native "cuts throughput in half" ([post](https://quarkus.io/blog/new-benchmarks/)).
- The heap is fixed at 512 MiB, so JVM memory partly reflects the setting, not the need [I].
- These are not hello-world numbers. A hello-world C++ figure must never be set beside them.
- An earlier out-of-the-box run (2026-03-25, a different scenario) gave Spring Boot 4 JVM 7,032 ms and Spring Boot 4 native 930 ms and 246 MiB ([data](https://github.com/quarkusio/benchmarks/blob/main/results/spring-quarkus-perf-comparison/results-latest-ootb.json)). Runs from different dates are not comparable.
- Spring native has functional limits: the classpath is fixed, beans cannot change at runtime, and `@ConditionalOnProperty` and profiles are restricted ([Spring Boot docs source](https://github.com/spring-projects/spring-boot/blob/main/documentation/spring-boot-docs/src/docs/antora/modules/reference/pages/packaging/native-image/introducing-graalvm-native-images.adoc)). A compile-time C++ framework faces the same closed-world trade. It must not promise runtime conditionals that it cannot deliver [I].
- CRaC checkpoint/restore brings Spring PetClinic on JDK 21 from 4,099 ms to 392 ms (automatic checkpoint) or 75 ms (manual checkpoint), by the vendor's own figures ([Azul](https://docs.azul.com/crac/usage/frameworks)). Startup alone is therefore a weak argument, even against the JVM.

**A C++ entry in this benchmark, or in any comparable full-stack one: not found.** This is the main evidence gap. The first proof the project needs is a C++ implementation of this same specification (`TCK.md` and `openapi.yml` are in the repository).

### 1.3 HttpArena: same machine, many languages

- Read at commit [cc45c09](https://github.com/MDA2AV/HttpArena/tree/cc45c09a9ef7313c7db405a27626ebf35eca0088/site/data/results), 2026-12-23.
- Hardware: Threadripper PRO 3995WX. The server gets 64 hardware threads on 32 cores ([hardware](https://http-arena.com/docs/hardware/)).
- Spring Boot 4.0.5 on JDK 25 with virtual threads.

**Near-idle load: 10,000 req/s fixed rate, 1,024 connections, 20 s.** This is the state in which most services spend most of their time.

| Server | Memory (MiB) | CPU per request (us) | p99 (us) | p99.9 (us) |
|---|---:|---:|---:|---:|
| cinatra (C++, tuned entry) | 39 | 22 | 103 | 149 |
| hyper (Rust, engine) | 50 | 26 | 104 | 171 |
| go-fasthttp | 71 | 33 | 100 | 290 |
| **Drogon (C++)** | **72** | **32** | 116 | 183 |
| go `net/http` | 77 | 77 | 119 | 1,424 |
| **Axum (Rust)** | **82** | **24** | 102 | 279 |
| gin (Go) | 98 | 77 | 123 | 1,818 |
| ASP.NET Core minimal | 164 | 96 | 130 | 17,192 |
| **userver (C++)** | **201** | **89** | 141 | 621 |
| Actix (Rust) | 300 | 28 | 107 | 171 |
| Vert.x (Java) | 692 | 31 | 112 | 172 |
| Spring Boot | 510 | 88 | 184 | 2,263 |
| Quarkus JVM | 861 | 37 | 114 | 3,579 |

**Other profiles**

| Server | JSON + TLS, 4,096 conns (req/s / p99 / MiB) | Async PostgreSQL (req/s / p99 / MiB) | Fixed 1M req/s reached? |
|---|---|---|---|
| Axum | 967,831 / 59 ms / 199 | not entered | yes, p99 2.9 ms |
| Actix | 1,346,577 / 65 ms / 434 | 324,684 / 19 ms / 250 | yes, p99 0.19 ms |
| go `net/http` | 326,856 / 1.92 s / 301 | no result | **no** (460k) |
| fiber (Go) | 898,353 / 95 ms / 726 | 164,052 / 34 ms / 345 | yes, p99 0.25 ms |
| ASP.NET Core minimal | 475,071 / 115 ms / 900 | 167,383 / 16 ms / 304 | yes, p99 4.7 ms |
| Drogon | 253,055 / 117 ms / 506 | not entered | yes, p99 0.20 ms |
| userver | 577,434 / 103 ms / 636 | 171,753 / 17 ms / 317 | **no** (739k) |
| cinatra | 1,827,931 / 5 ms / 266 | no result | yes, p99 0.16 ms |
| Spring Boot | 188,030 / not given / 3,277 | no result | **no** (274k) |

**Four-core machine: Raspberry Pi 4, arm64, 2026-12-12, 10,000 req/s, 128 connections** ([data](https://github.com/MDA2AV/HttpArena/blob/cc45c09a9ef7313c7db405a27626ebf35eca0088/site/data/rounds/rpi-1.json)). Closer to the size of a real container.

| Language (flagship + emerging entries) | Entries | Median memory (MiB) | Median CPU per request (us) |
|---|---:|---:|---:|
| Rust | 12 | 6 | 60 |
| **C++** | 4 | **8** | **61** |
| Go | 8 | 10 | 114 |
| C# | 12 | 72 | 152 |
| Java | 11 | 165 | 98 |

Medians computed here from the published JSON.

Reading of the data:

- **At container scale, C++, Rust and Go all sit near 10 MiB for a trivial service. The language stops mattering for memory.** Libraries, buffers, pools and telemetry dominate [I].
- C++ and Rust share the CPU-efficiency lead. C++ halves the median Go figure on the four-core machine, where only 4 C++ entries exist.
- C++ results are uneven. Drogon does poorly on compressed JSON (127k req/s, p99 483 ms, against 268k and 48 ms for Axum). The Drogon container file blames per-node JSON allocations contending in glibc `malloc`, and reports +29 to +63% throughput from switching to jemalloc ([Dockerfile](https://github.com/MDA2AV/HttpArena/blob/cc45c09a9ef7313c7db405a27626ebf35eca0088/frameworks/drogon/Dockerfile)). **The JSON library and allocator matter more than the HTTP loop.**

Limits of HttpArena, to state whenever it is quoted:

- Memory is the peak of `docker stats` polled at about 2 Hz ([script](https://github.com/MDA2AV/HttpArena/blob/main/scripts/lib/stats.sh)). It is not `memory.peak`.
- The fixed-rate profile keeps the best of 3 runs ([method](https://http-arena.com/docs/test-profiles/h1/latency-10k/implementation/)). Most other runs last 5 s. That penalises JIT runtimes, very visibly on the Pi, where Spring Boot reaches 816 req/s.
- JVM memory on a 256 GB host reflects default heap sizing, not need [I].
- Entries differ in effort and allocator, and are marked "standard" or "tuned". Load generator and server share one host.

### 1.4 Cold start: AWS Lambda hello world

Source: [maxday/lambda-perf data](https://github.com/maxday/lambda-perf/blob/main/data/last.json), 2026-12-23. 10 cold starts each, zip package, 128 MB, arm64, mean init duration. The C++ function is built as C++11.

| Runtime | Init (ms) | Max memory (MB) |
|---|---:|---:|
| Rust, al2023 | 17.6 | 13 |
| C++, al2 | 25.9 | 13 |
| Go, al2023 | 47.4 | 17 |
| **C++, al2023** | **49.6** | 17 |
| .NET 10 Native AOT | 65.2 | 20 |
| GraalVM Java 25 native | 134.4 | 32 |
| Java 25 (JVM) | 195.9 | 82 |

- C++ against Go is a tie. C++ against .NET AOT is about 16 ms.
- C++ on al2023 is twice as slow as on al2. The cause was not investigated. Dynamic linking and base-image differences are candidates [I].
- Hello world hides framework cost. The Spring figures in 1.2 show how much a real application adds.

### 1.5 TechEmpower Round 23 (final): Fortunes

Best result per entry, computed from the [raw results](https://www.techempower.com/benchmarks/results/round23/ph.json). Test hardware: Xeon Gold 6330, 64 GB, 40 Gbit/s.

| Entry | Rank of 518 | Requests/s | % of best |
|---|---:|---:|---:|
| may-minihttp (Rust) | 1 | 1,327,379 | 100 |
| axum-pg (Rust) | 8 | 1,114,266 | 84 |
| drogon-core (C++) | 13 | 1,042,653 | 79 |
| vertx-postgres (Java) | 14 | 1,040,600 | 78 |
| drogon (C++) | 20 | 947,069 | 71 |
| quarkus reactive + pgclient (Java) | 23 | 916,813 | 69 |
| fiber-prefork (Go) | 29 | 848,213 | 64 |
| aspnetcore-aot (.NET) | 43 | 691,656 | 52 |
| userver (C++) | 52 | 626,406 | 47 |
| spring (Java) | 180 | 243,640 | 18 |
| gin (Go) | 286 | 110,596 | 8 |
| axum-pg-pool (Rust) | 354 | 67,449 | 5 |

**The spread inside one language is wider than the spread between languages.** Axum appears at 84% and at 5%, depending on the database driver. Java reaches 78%. "C++ is faster than Java" is therefore false as a general throughput claim. "Drogon is faster than Spring MVC" is true in this test.

### 1.6 Other measured points

| Claim | Source |
|---|---|
| Two-CPU container, trivial cached endpoint: Spring JVM 552 MB peak / 21k req/s; Spring native 237 MB / 10k; Quarkus native 270 MB / 21k; Go (Fiber) 120 MB / 24k. Image: Spring JVM 248 MB, Spring native 388 MB, Go 37 MB. Laptop with WSL2; the author calls it indicative. | [Observability-Benchmarking](https://george-c-odes.github.io/Observability-Benchmarking/docs/benchmarking) |
| Native image does **not** always shrink the container image: in the row above it grew. | same |
| Microsoft's Aspire dashboard with Native AOT: page visible at 491 ms against 1,429 ms with JIT; 110 MB against 183 MB including the runtime. No hardware given. | [Aspire blog](https://devblogs.microsoft.com/aspire/aspire-dashboard-native-aot/) |
| ASP.NET Core Native AOT does not support MVC, Blazor Server, Session or most authentication handlers; Minimal APIs are partial. | [Microsoft Learn](https://learn.microsoft.com/en-us/aspnet/core/fundamentals/native-aot) |
| Cloudflare's Rust proxy uses about 70% less CPU and 67% less memory than its NGINX-based (C) service. Cloudflare credits several factors, architecture included. | [Cloudflare](https://blog.cloudflare.com/how-we-built-pingora-the-proxy-that-connects-cloudflare-to-the-internet/) |

**Base image sizes.** Compressed layer totals for amd64, read from the public registries on 2026-12-24:

| Image | MB |
|---|---:|
| `gcr.io/distroless/static-debian13` | 0.9 |
| `alpine` | 3.9 |
| `distroless/base-nossl-debian13` (glibc) | 5.9 |
| `dotnet/runtime-deps:10.0-noble-chiseled` (for .NET AOT) | 6.0 |
| `distroless/base-debian13` (glibc + OpenSSL) | 9.5 |
| `distroless/cc-debian13` (adds libstdc++) | 10.7 |
| `debian:trixie-slim` | 29.9 |
| `dotnet/aspnet:10.0-noble-chiseled` | 56.7 |
| `distroless/java25-debian13` | 73.3 |
| `eclipse-temurin:25-jre` | 117.4 |

Every native language can use the small bases. Image size separates C++ from the JVM and JIT .NET, not from Go, Rust or .NET AOT.

### 1.7 Where C++ does not win much

| Rival | What remains of the C++ advantage | What the rival has |
|---|---|---|
| **Rust** | No consistent advantage. The C++ median uses less memory on the 64-thread host (76 against 148 MiB) and slightly more on the four-core one (8 against 6 MiB). C++ keeps its reach into existing C++ code. | Memory safety by default. Same footprint. |
| **Go** | About half the CPU per request against `net/http` at low rate; no collector tail. Memory about equal. | Fast builds, simple cross-compilation, a FIPS 140-3 validated module in the toolchain ([cert. 5581](https://csrc.nist.gov/projects/cryptographic-module-validation-program/certificate/5581)), container-aware CPU defaults ([Go blog](https://go.dev/blog/container-aware-gomaxprocs)). |
| **.NET Native AOT** | Tens of MiB, about 16 ms of cold start, lower idle CPU. | Enterprise maturity and tooling. |
| **Quarkus native** | 116 MiB and 0.5 s to beat on a real application. Throughput should favour C++, unmeasured. | The Java ecosystem, and JVM mode when throughput matters. |
| **Spring Boot native** | 175 MiB and 1 to 2 s to beat. | The whole Spring ecosystem, minus the closed-world limits. |
| **Tuned Java (Vert.x)** | Memory only. Throughput and tail are close. | As above. |

**Billing floors remove part of the benefit [I].** AWS Fargate starts at 512 MiB with 0.25 vCPU ([AWS](https://docs.aws.amazon.com/AmazonECS/latest/developerguide/fargate-tasks-services.html)). Azure Container Apps examples start at 0.25 vCPU and 0.5 GiB ([Microsoft](https://learn.microsoft.com/en-us/azure/container-apps/containers)). Cloud Run's minimum is 128 MiB (first generation) or 512 MiB (second generation) ([Google](https://docs.cloud.google.com/run/docs/configuring/services/memory-limits)). Lambda starts at 128 MB ([AWS](https://docs.aws.amazon.com/lambda/latest/dg/configuration-memory.html)). A 175 MiB Spring native service and a 20 MiB C++ service can cost the same on a 512 MiB floor. Small memory pays on Kubernetes through density, on sidecars, at the edge, and in large fleets.

**Costs that move the other way [I]:** build time, compiler memory, binary-size growth from templates, and a smaller hiring pool. Measure and publish build time next to runtime footprint.

### 1.8 Not found

- Startup, RSS or image size for Drogon, userver, oatpp, Crow or Boost.Beast in a realistic application with TLS, database, JSON and OpenTelemetry.
- userver production RSS or startup figures from its maintainers.
- Binary-size or RSS cost of `opentelemetry-cpp`, with or without gRPC.
- Micronaut startup numbers from a neutral lab.
- Any neutral cloud-cost study comparing C++ services with Go or Rust.

---

## 2. A measurement method for our own claims

### 2.1 What to measure

| Metric | Definition | Read from |
|---|---|---|
| Time to first response (TTFR) | Container start (process exec) to the first correct 200 from a real endpoint. Never a log line. | External prober, 1 ms polling, cold page cache and warm page cache reported separately |
| Time to ready | Process exec to readiness = 200 | same |
| Idle memory | 60 s after readiness, no traffic | cgroup `memory.current`; `Pss` and `Private_Dirty` in `/proc/PID/smaps_rollup` |
| Loaded memory | Peak during and after sustained load | cgroup `memory.peak` ([kernel docs](https://docs.kernel.org/admin-guide/cgroup-v2.html)) |
| Retained memory | 5 min after load stops | `memory.current` |
| CPU per request | Change in `usage_usec` divided by successful requests | cgroup `cpu.stat` |
| Idle CPU | `usage_usec` per second at zero traffic | same |
| Latency at fixed rate | p50, p99, p99.9, max at 25, 50, 75% of saturation | open-model generator |
| Saturation throughput | Highest offered rate with p99 within target and at least 99.9% 2xx | same |
| Throttling | `nr_throttled`, `throttled_usec` | `cpu.stat` |
| Image size | Compressed layers, and unpacked size | registry manifest |
| Binary size | Stripped and unstripped | `size`, `stat` |
| Smallest survivable limit | Lowest memory limit without an OOM kill at a stated rate | binary search over `memory.max` |
| Build cost | Clean and incremental wall time, peak compiler memory | CI |

### 2.2 Memory terms

- **RSS** counts shared pages in full. It overstates dynamically linked processes and multi-process servers.
- **PSS** divides each shared page by the number of processes that share it ([kernel docs](https://docs.kernel.org/filesystems/proc.html)). It is fairer for density, but it changes with whatever else runs on the host.
- **Working set** is what Kubernetes reports: anonymous memory plus some file cache that the kernel cannot always reclaim ([Kubernetes](https://kubernetes.io/docs/tasks/debug/debug-cluster/resource-metrics-pipeline/)).
- **`memory.max`** triggers the OOM killer ([kernel docs](https://docs.kernel.org/admin-guide/cgroup-v2.html)). `memory.peak` includes page cache and kernel memory.
- **Rule [I]:** headline = `memory.peak` under load. Always publish PSS and working set beside it. Never compare our PSS with someone else's RSS.

### 2.3 Baselines

Use one application specification. Prefer the existing [quarkusio/spring-quarkus-perf-comparison](https://github.com/quarkusio/spring-quarkus-perf-comparison) specification: REST, relational data, PostgreSQL, OpenTelemetry. A competitor's referee is more credible than our own.

| Baseline | Why |
|---|---|
| Spring Boot, current, JVM + virtual threads + AOT cache | The fair JVM configuration |
| Spring Boot, current, native image | The real rival for footprint |
| Quarkus native | Best-in-class Java footprint |
| ASP.NET Core Native AOT | The enterprise native rival |
| Go: `net/http` + pgx | The default cloud-native choice |
| Rust: Axum + tokio-postgres | **The result that decides whether the reason stands** |
| C++: Drogon and userver | Prior art. We must justify not contributing there. |

### 2.4 Pitfalls

| Pitfall | Control |
|---|---|
| Coordinated omission: a closed-loop client waits for slow answers and hides them ([wrk2](https://github.com/giltene/wrk2)) | Open model at constant rate: wrk2, Hyperfoil, k6 arrival-rate, vegeta |
| JIT warm-up | Warm until throughput is stable for 3 windows. Report cold and warm results separately. |
| CPU limit: the kernel pauses the process for the rest of the period, typically 100 ms, which damages tail latency ([Go blog](https://go.dev/blog/container-aware-gomaxprocs)) | Test at limits 0.5, 1, 2, 4 and with none. Publish throttle counters. |
| Server and load generator sharing cores. The Quarkus team found that this flattered the slower frameworks ([post](https://quarkus.io/blog/new-benchmarks/)). | Separate hosts, or separate physical cores including SMT siblings |
| Default heap sizing on a large host | Set the container limit first, then let each runtime size itself |
| Default connection pools. Spring lost throughput to connection errors until its pool size was adjusted (same post). | Publish both out-of-the-box and tuned results |
| Hello-world bias | TLS, auth, JSON, database, metrics and traces all on |
| Unequal features | Feature-parity checklist and response conformance test before timing |
| Lucky run | At least 10 startup runs and 5 load runs. Report median and spread, never "best of". |
| Power and thermal effects | Fixed governor, no laptops |

### 2.5 Requirements

| ID | Requirement (machine-checkable) |
|---|---|
| FP-01 | CI builds one reference service with HTTP/1.1 + HTTP/2, TLS, JSON, PostgreSQL pool, JWT validation, OTLP traces + metrics + logs, health and config. |
| FP-02 | Each merge to main records every metric in 2.1 as JSON, with commit, compiler, flags, CPU model, kernel and limits. |
| FP-03 | A merge fails if `memory.peak`, TTFR, binary size or CPU per request worsens by more than 5% against the 10-build median. |
| FP-04 | Reference service, 1 CPU / 128 MiB limit, 1,000 req/s for 10 min: no OOM kill, at least 99.99% 2xx. |
| FP-05 | Targets **[I, unmeasured]**: loaded `memory.peak` at most 64 MiB, TTFR at most 100 ms, image at most 25 MB compressed. For comparison: Quarkus native 116 MiB and 493 ms; Spring 4 native 175 MiB and 2,085 ms. |
| FP-06 | Idle CPU of the reference service at most 0.1% of one core. No busy polling by default. |
| FP-07 | A feature module that is not linked adds 0 bytes to the binary and 0 threads to the process. Checked with a symbol diff and `/proc/PID/task`. |
| FP-08 | Every published performance claim links to raw data, a commit and a one-command reproduction. The docs build fails on a number without a data link. |
| FP-09 | Quarterly report against all baselines in 2.3, including those we lose to. |
| FP-10 | **Stop rule [I]:** if the reference service is more than 1.5 times the Axum equivalent on `memory.peak` or CPU per request, the word "footprint" leaves the project's headline until fixed. |

---

## 3. Cloud-native checklist

Current Kubernetes stable: v1.38.0 ([release pointer](https://dl.k8s.io/release/stable.txt)).

### 3.1 Process and lifecycle

| ID | Governing text | Requirement |
|---|---|---|
| CN-01 | [Twelve-Factor](https://12factor.net/). A revision is open in [twelve-factor/twelve-factor](https://github.com/twelve-factor/twelve-factor); the repository says it "will ultimately replace" the site, and the last push was August 2025. Later ideas: API first, telemetry, security (*Beyond the Twelve-Factor App*, listed there as prior art). | The same image digest runs in dev, test and prod with only env and mounted files changed. Logs go to stdout as one JSON object per line. The process starts with a read-only root file system. |
| CN-02 | [Kubernetes probes](https://kubernetes.io/docs/concepts/workloads/pods/probes/) | Three separate endpoints: startup, liveness, readiness. Liveness makes **no** remote call; the test blocks the database and expects 200. Readiness returns 503 when a declared critical dependency is down. |
| CN-03 | same | Probe endpoints can bind to a separate management port. They answer in under 50 ms at 100% request saturation. |
| CN-04 | [Pod termination](https://kubernetes.io/docs/concepts/workloads/pods/pod-termination/): SIGTERM, default 30 s grace, then SIGKILL | On SIGTERM: readiness false, optional pre-stop delay, stop accepting, HTTP/1.1 `Connection: close`, HTTP/2 GOAWAY, finish in-flight work, close pools, **flush telemetry**, exit 0. |
| CN-05 | same; endpoint removal runs in parallel with SIGTERM | Rolling restart under 1,000 req/s: 0 failed requests over 20 restarts. The process accepts new connections for a configurable delay after SIGTERM. |
| CN-06 | [Cloud Run contract](https://docs.cloud.google.com/run/docs/container-contract): SIGTERM, then 10 s | The drain deadline is configurable. Default total shutdown below 10 s. A second SIGTERM forces exit. |
| CN-07 | [Custom stop signals](https://kubernetes.io/docs/concepts/workloads/pods/pod-termination/), beta and on by default in 1.38 | The stop signal is configurable. SIGTERM and SIGINT are handled when running as PID 1 with no init process. |
| CN-08 | [cgroup v2 kernel docs](https://docs.kernel.org/admin-guide/cgroup-v2.html) | Default worker threads = `ceil(cpu.max quota / period)`, capped by affinity. `std::thread::hardware_concurrency()` alone is forbidden in framework code (lint). |
| CN-09 | same; [Go precedent](https://go.dev/blog/container-aware-gomaxprocs) | Memory budget is derived from `memory.max`. Caches, buffers and pools are bounded by it. The framework sheds load with 503 before an OOM kill. |
| CN-10 | [In-place pod resize](https://kubernetes.io/docs/tasks/configure-pod-container/resize-container-resources/), GA and locked on since 1.35 | **Limits change while the process runs.** Re-read cgroup limits at least every 30 s. Test: change `cpu.max` from 1 to 4 CPUs and expect the pool to grow without a restart. |
| CN-11 | [Pod Security Standards, restricted](https://kubernetes.io/docs/concepts/security/pod-security-standards/) | The reference image passes `restricted`: non-root, no privilege escalation, all capabilities dropped, seccomp RuntimeDefault, read-only root. |

### 3.2 Configuration, secrets, binding

| ID | Governing text | Requirement |
|---|---|---|
| CN-12 | [ConfigMaps](https://kubernetes.io/docs/concepts/configuration/configmap/): mounted files update eventually; env vars need a restart; `subPath` mounts never update; 1 MiB limit | Config loads from env, files and directory trees with a documented precedence. Reload from a mounted volume handles the atomic symlink swap. Docs warn about `subPath`. |
| CN-13 | [Secrets](https://kubernetes.io/docs/concepts/configuration/secret/) | Secrets are read from files by preference. A `secret` type redacts itself in logs, config dumps and error text. A canary secret must not appear in any output. |
| CN-14 | [Service Binding spec 1.1.0](https://github.com/servicebinding/spec): `$SERVICE_BINDING_ROOT/<name>/type` | A PostgreSQL binding directory alone is enough to configure the data source. |
| CN-15 | [I] | Invalid or unknown configuration stops startup with an exit code other than 0 and names the key, the value's source and the rule. |

### 3.3 Observability

| ID | Governing text | Requirement |
|---|---|---|
| CN-16 | [OpenTelemetry spec 1.64.0](https://github.com/open-telemetry/opentelemetry-specification/releases). C++ SDK [v1.30.0, 2026-10-22](https://github.com/open-telemetry/opentelemetry-cpp/releases): traces, metrics and logs declared **stable** ([README](https://github.com/open-telemetry/opentelemetry-cpp)). | A server span and `http.server.request.duration` are emitted for every request with no user code. Checked against an in-memory collector. |
| CN-17 | [Semantic conventions 1.46.0](https://github.com/open-telemetry/semantic-conventions): HTTP spans and RPC stable; HTTP metrics and DB mixed; messaging, runtime and process metrics in development | Only stable attributes by default. Others need an opt-in flag. The convention version is pinned and exported as the schema URL. |
| CN-18 | [OTLP](https://github.com/open-telemetry/opentelemetry-proto): traces, metrics, logs stable; profiles in development | OTLP over HTTP is the default exporter. gRPC is optional and separately linked. Standard `OTEL_*` variables work. |
| CN-19 | [Prometheus text 0.0.4 and OpenMetrics 1.0](https://prometheus.io/docs/instrumenting/exposition_formats/). [OpenMetrics 2.0](https://prometheus.io/docs/specs/om/open_metrics_spec_2_0/) is a release candidate. | `/metrics` passes `promtool check metrics` and negotiates both types. 2.0 is not a default yet. |
| CN-20 | [W3C Trace Context](https://www.w3.org/TR/trace-context/) (Recommendation, 2021). [Level 2](https://www.w3.org/TR/trace-context-2/) is a Candidate Recommendation Draft. | Incoming `traceparent` and `tracestate` continue to outgoing HTTP, gRPC and messages. Malformed headers start a new trace and never cause an error. |
| CN-21 | [I] | Telemetry back-pressure never blocks a request. Queues are bounded and drops are counted. A dead collector changes p99 by less than 5%. |

Facts for the build-or-reuse decision on the C++ SDK:

- The README platform table lists arm64 only for macOS. It lists no Linux arm64 CI. Run our own.
- The CMake build is moving to gRPC 1.86.1, protobuf 37.1 and a matching Abseil ([changelog](https://github.com/open-telemetry/opentelemetry-cpp/blob/main/CHANGELOG.md)). This is a heavy tree and a version-conflict risk for users who have their own gRPC [I].
- The changelog still carries breaking changes in minor releases. Hide the SDK behind our own interface [I].

### 3.4 APIs and events

| ID | Governing text | Requirement |
|---|---|---|
| CN-22 | [RFC 9457](https://www.rfc-editor.org/rfc/rfc9457), which obsoletes RFC 7807 | Every framework-generated 4xx/5xx is `application/problem+json`. No stack trace, path or SQL text in the body. |
| CN-23 | Health body: the IETF [`application/health+json` draft](https://datatracker.ietf.org/doc/draft-inadarei-api-health-check/) is **expired**. No governing standard exists. | HTTP status carries the meaning. The JSON body is documented by our own versioned schema; the Spring Actuator shape is the sensible default [I]. |
| CN-24 | [OpenAPI 3.2.1](https://github.com/OAI/OpenAPI-Specification/releases) | The document is generated from code at build time. CI validates it and diffs it for breaking changes. Emit 3.1 as well while tools catch up [I]. |
| CN-25 | [gRPC health protocol](https://github.com/grpc/grpc/blob/master/doc/health-checking.md); Kubernetes gRPC probes stable since 1.27 | Service names `liveness` and `readiness` answer separately, as the Kubernetes docs suggest. |
| CN-26 | [CloudEvents 1.0.2](https://github.com/cloudevents/spec). SDKs exist for ten languages in the [organisation](https://github.com/cloudevents). **None is C++.** | Binary and structured HTTP modes and Kafka binding pass the official [conformance](https://github.com/cloudevents/conformance) suite. We must write this. |
| CN-27 | [RFC 9112](https://www.rfc-editor.org/rfc/rfc9112), [9113](https://www.rfc-editor.org/rfc/rfc9113), [9114](https://www.rfc-editor.org/rfc/rfc9114) | HTTP/1.1 and HTTP/2 required. HTTP/3 optional: ingress usually terminates it [I]. h2spec passes. A request-smuggling corpus gives 0 desyncs. |

### 3.5 Identity and network

| ID | Governing text | Requirement |
|---|---|---|
| CN-28 | [OpenID Connect Core](https://openid.net/specs/openid-connect-core-1_0.html), [Discovery](https://openid.net/specs/openid-connect-discovery-1_0.html), [RFC 8414](https://www.rfc-editor.org/rfc/rfc8414), [RFC 7517](https://www.rfc-editor.org/rfc/rfc7517) | A resource server is configured from the issuer URL alone. JWKS is cached, rotates without a restart, and survives an issuer outage for a configured time. |
| CN-29 | [RFC 9700](https://www.rfc-editor.org/rfc/rfc9700) (OAuth security BCP), [RFC 8725](https://www.rfc-editor.org/rfc/rfc8725) (JWT BCP), [RFC 9068](https://www.rfc-editor.org/rfc/rfc9068). [OAuth 2.1](https://datatracker.ietf.org/doc/draft-ietf-oauth-v2-1/) is still an Internet-Draft [S]. | Reject `alg: none`, wrong audience, wrong issuer and algorithm confusion. PKCE always on. Password and implicit grants are absent from the API. |
| CN-30 | [RFC 8705](https://www.rfc-editor.org/rfc/rfc8705), [RFC 9449](https://www.rfc-editor.org/rfc/rfc9449) | Optional sender-constrained tokens: mTLS binding, DPoP. |
| CN-31 | [SPIFFE](https://github.com/spiffe/spiffe). The [organisation](https://github.com/spiffe) has Go and Java libraries, and a Spring Boot repository. **No C++ library found.** | Certificates load from files and rotate without a restart or dropped connections. The SPIFFE Workload API client is a later module that we must write. |
| CN-32 | [Gateway API v1.7.1](https://github.com/kubernetes-sigs/gateway-api/releases); mesh support has been standard since v1.1 [S] | mTLS can be off when a mesh supplies it. Forwarded headers are trusted only from configured networks. Client deadlines and retry budgets are explicit, so that mesh retries and ours do not multiply. |

### 3.6 Scaling and platforms

| ID | Governing text | Requirement |
|---|---|---|
| CN-33 | [HPA](https://kubernetes.io/docs/tasks/run-application/horizontal-pod-autoscale/); `HPAScaleToZero` is beta and on by default since 1.37 ([feature gate source](https://github.com/kubernetes/website/blob/main/content/en/docs/reference/command-line-tools-reference/feature-gates/HPAScaleToZero.md)); [KEDA 2.21](https://github.com/kedacore/keda/releases) | Export in-flight requests, queue depth, pool utilisation and shed count as metrics. An example HPA and a KEDA manifest work in CI. |
| CN-34 | [I] | Scale from zero: TTFR within FP-05 with the database reachable. Lazy pools: the first request does not wait for the whole pool. |
| CN-35 | [Cloud Run contract](https://docs.cloud.google.com/run/docs/container-contract), [Fargate](https://docs.aws.amazon.com/AmazonECS/latest/developerguide/fargate-tasks-services.html), [Container Apps](https://learn.microsoft.com/en-us/azure/container-apps/containers) | Honour `PORT`. Bind to `0.0.0.0` and `::`. Smoke tests run on at least two managed platforms per release. |
| CN-36 | linux/amd64 and linux/arm64 | Both are tier 1: full tests, sanitizers and benchmarks on native hardware. TSan on arm64 is required, because its weaker memory order exposes races that x86-64 hides [I]. Baseline ISA is stated. `-march=native` is forbidden in release builds. |

---

## 4. Enterprise requirements

### 4.1 Support, versions, deprecation

Reference: open-source Spring minor releases get at least 12 to 13 months, major releases up to 3 years, and commercial support runs longer ([Spring policy](https://spring.io/support-policy)). The page carries two similar sets of terms.

| ID | Requirement |
|---|---|
| EN-01 | [SemVer 2.0](https://semver.org/). CI compares public API and ABI (libabigail or equivalent) and fails if the version bump is too small. |
| EN-02 | **ABI promise stated in writing.** Proposal [I]: source compatibility within a major; no ABI promise across minors; consumers build from source or use binaries matched to a toolchain. |
| EN-03 | Deprecated API carries `[[deprecated("use X; removed in N")]]`, lives for at least one minor and 12 months, and has a migration note. A script checks that all three exist. |
| EN-04 | One LTS line at a time, minimum 3 years of security fixes. **Do not announce it before two maintainers can sustain it [I].** |
| EN-05 | Support matrix of compiler, standard library, OS and architecture is a data file. CI is generated from that file. |
| EN-06 | A curated, tested set of dependency versions (a BOM equivalent) ships with every release as a lock file. |

### 4.2 Vulnerability handling and supply chain

| ID | Governing text | Requirement |
|---|---|---|
| EN-07 | [RFC 9116](https://www.rfc-editor.org/rfc/rfc9116), [OSPS Baseline v2026.08.28](https://baseline.openssf.org/) | `SECURITY.md` and `security.txt` exist and have not expired. Private reporting is on. First answer within 3 working days. |
| EN-08 | CVE programme through GitHub advisories | Each advisory has a CVE, CVSS, affected ranges in OSV format, and a VEX statement for dependency CVEs. |
| EN-09 | [CycloneDX 1.7.2](https://github.com/CycloneDX/specification/releases), [SPDX 3.0.1](https://github.com/spdx/spdx-spec/releases) | Each release and each example image has an SBOM that lists **statically linked, header-only and vendored** code. CI compares it with the link map. |
| EN-10 | [Sigstore cosign 3.1](https://github.com/sigstore/cosign/releases) | `cosign verify` and `cosign verify-attestation` succeed on every artefact. Tags are signed. |
| EN-11 | [SLSA 1.2](https://slsa.dev/spec/v1.2/), which adds a Source track | Build L3 for releases, Source L2 at the start. `slsa-verifier` passes. |
| EN-12 | [Reproducible Builds](https://reproducible-builds.org/docs/source-date-epoch/) | Two builds on two machines give the same digest: `SOURCE_DATE_EPOCH`, `-ffile-prefix-map`, no `__DATE__`, sorted inputs. |
| EN-13 | [I] | Dependencies are pinned by hash. A new dependency needs a decision record with licence, maintainers, fuzzing status and size cost. |

**SBOM is harder in C++ than in Java.** vcpkg writes one SPDX file per package ([docs](https://learn.microsoft.com/en-us/vcpkg/reference/software-bill-of-materials)). Conan emits CycloneDX 1.4 or 1.6 only ([docs](https://docs.conan.io/2/security/sboms.html)). Statically linked code leaves no trace for a container scanner [S]. An accurate SBOM is a genuine feature for our users.

**US position has softened.** OMB M-26-05 (January 2026) rescinded the mandatory attestation memos M-22-18 and M-23-16 and called them "unproven and burdensome". SBOMs became a per-agency choice ([memo](https://www.whitehouse.gov/wp-content/uploads/2026/01/M-26-05-Adopting-a-Risk-based-Approach-to-Software-and-Hardware-Security.pdf)). **The EU is now the stricter driver [I].**

### 4.3 EU Cyber Resilience Act

Sources: Regulation (EU) 2024/2847 ([text](https://eur-lex.europa.eu/eli/reg/2024/2847/oj/eng)) and the Commission's non-binding guidance C/2026/6013 of 17 November 2026 ([text](https://eur-lex.europa.eu/legal-content/EN/TXT/?uri=OJ:C_202606013)). Both read in full-text form from the EU Publications Office.

| Date | Effect |
|---|---|
| 11 June 2026 | Chapter IV, conformity assessment bodies (Art. 71) |
| 11 September 2026 | Reporting duties for **manufacturers** (Art. 14): early warning in 24 h, notification in 72 h |
| 11 December 2027 | Everything else, **including steward reporting** ([Commission](https://digital-strategy.ec.europa.eu/en/policies/cra-reporting)). Many articles still give September 2026 for stewards. That is wrong. |

| If the project is... | Status | Duties |
|---|---|---|
| An individual publishing free software, with or without voluntary donations | Outside the Act (guidance examples 20, 27, 34) | None |
| A company or foundation that sustains it without monetising it | **Open-source software steward** (Art. 3(14); examples 28, 29, 31) | Art. 24: written, verifiable cybersecurity policy; cooperate with authorities; report actively exploited vulnerabilities to the extent involved in development. **No administrative fines** (Art. 64(10)). |
| Anyone selling a paid edition, even if functionally identical | **Manufacturer** for that edition (section 3.2.1, examples 17 and 30) | Full duties: risk assessment, SBOM covering at least top-level dependencies, vulnerability handling, CE marking, support period of **at least 5 years** as a rule (Art. 13) |
| Anyone selling separate, optional consulting around free code | Not placed on the market (example 18) | None from that alone |

- Users who ship products must do due diligence on us (Art. 13(5)) and report vulnerabilities upstream (Art. 13(6)). Expect questionnaires. Answer them once, in public.
- Harmonised standards: EN 40000-1-1 and -1-2 were published in November 2026. The vulnerability-handling part (-1-3) was still a draft in the sources seen [S].

| ID | Requirement |
|---|---|
| EN-14 | A CRA page states the project's legal status, contact, security policy and support end date for each version. |
| EN-15 | A due-diligence pack (SBOM, VEX, OSPS Baseline self-assessment, fuzzing coverage, provenance) is generated for each release. |
| EN-16 | Decision before 1.0: person, company or foundation. Any "enterprise edition" triggers manufacturer duties and needs its own budget. |

### 4.4 Licence

| Licence | Patents | Adoption | Fit |
|---|---|---|---|
| **Apache-2.0** | Express grant from contributors, ending for a party that sues over patents (section 3, [text](https://www.apache.org/licenses/LICENSE-2.0)) | Same as [Spring Boot](https://github.com/spring-projects/spring-boot/blob/main/LICENSE), gRPC, OpenTelemetry, userver. Fine with GPLv3 ([ASF](https://www.apache.org/licenses/GPL-compatibility.html)); not with GPLv2-only [I]. | **Recommended** |
| MIT | No express patent text ([text](https://opensource.org/license/mit)) | Universal. Drogon uses it. | Weaker for enterprise legal review [I] |
| BSL-1.0 | No express patent text ([text](https://www.boost.org/LICENSE_1_0.txt)) | Known in C++. No notice needed with binaries, which suits header-only code. | Good for users, weak on patents |
| MPL-2.0 | Express grant; file-level copyleft ([FAQ](https://www.mozilla.org/en-US/MPL/2.0/FAQ/)) | The ASF puts it in Category B, binary-only inclusion ([policy](https://www.apache.org/legal/resolved.html)) | Friction for templates and generated code [I] |

One C++ detail [I]: templates, inline functions and generated code are copied into user binaries. Apache-2.0 notice duties then reach users. LLVM solved this with its "LLVM exception" to Apache-2.0. **Evaluate `Apache-2.0 WITH LLVM-exception`** and state that generated code belongs to the user. This also removes the GPLv2-only conflict.

| ID | Requirement |
|---|---|
| EN-17 | Each file has an SPDX identifier. `reuse lint` passes. CI rejects dependencies outside an allow-list. |
| EN-18 | Contributions need a DCO sign-off. `GOVERNANCE.md`, `MAINTAINERS`, a decision process and succession rules exist before 1.0. No single person holds release rights alone. |
| EN-19 | Policy for AI-written contributions: a named human is accountable, and the same tests and reviews apply. |

### 4.5 FIPS and accessibility

| ID | Fact | Requirement |
|---|---|---|
| EN-20 | OpenSSL's FIPS 140-3 provider **3.5.9 is validated** (cert. 5586, active to 2031-11-12); 3.1.2 also (cert. 4985). FIPS 140-2 certificates went historical on 2026-09-21 ([OpenSSL](https://openssl-library.org/news/fips-cve/index.html), [NIST](https://csrc.nist.gov/projects/cryptographic-module-validation-program/certificate/5586)). | All cryptography goes through one provider interface. No home-made primitives. A FIPS profile starts only if the provider's self-test passes, and disallows other algorithms. Claim "uses a validated module", never "FIPS certified". |
| EN-21 | **The OpenSSL FIPS provider is a shared library, `fips.so`, loaded at run time** ([README-FIPS](https://github.com/openssl/openssl/blob/master/README-FIPS.md)). | A fully static `scratch` image cannot load it [I]. Ship a second, glibc-dynamic image profile for FIPS. |
| EN-22 | [WCAG 2.2](https://www.w3.org/TR/WCAG22/) | Documentation meets level AA. axe or pa11y reports 0 violations in CI. Each page also exists as plain Markdown, which serves screen readers and coding agents alike. |

---

## 5. Container builds for C++

### 5.1 Choice of base

| Option | Size floor | For | Against |
|---|---:|---|---|
| `scratch` + static musl | 0 | Smallest; no libc CVEs in a separate layer | No CA certificates, tz data or user file; no FIPS `.so`; no `dlopen`; musl defaults |
| `distroless/static` + static musl | 0.9 MB | Adds certificates, tz data, users ([contents](https://github.com/GoogleContainerTools/distroless/blob/main/base/README.md)); images are signed | Same musl points |
| **`distroless/base-nossl` or `base` + glibc** | 6 to 10 MB | Normal glibc behaviour, NSS/DNS, FIPS possible | libstdc++ must be linked statically, or use `cc` |
| `distroless/cc` | 10.7 MB | Dynamic libstdc++ | libstdc++ version tied to the distribution's |
| `debian-slim` | 30 MB | Shell and tools for debugging | More packages and more CVE noise |

musl facts:

- Default thread stack is 128 KiB ([musl wiki](https://wiki.musl-libc.org/functional-differences-from-glibc.html)). Deep recursion that works on glibc can crash.
- The resolver queries all name servers in parallel and takes the first answer (same page).
- The default allocator performs badly with many threads. Tweag measured it and replaced it with mimalloc ([post](https://www.tweag.io/blog/2023-08-10-rust-static-link-with-mimalloc/)).

**Recommendation [I]:** default = glibc on `distroless/base-nossl` with static libstdc++ and dependencies, plus a bundled allocator. Offer static musl as a tested second profile. The difference is about 5 MB. It is not worth surprising enterprise users.

### 5.2 Allocators

| Allocator | Status | Note |
|---|---|---|
| jemalloc | **Alive again.** Meta announced renewed investment on 2026-03-02 and unarchived the repository ([Meta](https://engineering.fb.com/2026/03/02/data-infrastructure/investing-in-infrastructure-metas-renewed-commitment-to-jemalloc/)). [5.4.0, 2026-09-17](https://github.com/jemalloc/jemalloc/releases). | Articles that call it dead are out of date. Heap profiling built in. |
| mimalloc | Very active: [v3.7.3, 2026-12-23](https://github.com/microsoft/mimalloc/releases). MIT. | Small. A secure mode costs about 10% by its own figures ([README](https://github.com/microsoft/mimalloc)). |
| tcmalloc (Google) | Active, no tagged releases; "not an officially supported Google product"; CMake support experimental ([README](https://github.com/google/tcmalloc)) | Harder to package. |

| ID | Requirement |
|---|---|
| CT-01 | The allocator is a build option. The default is chosen from data on the reference service at 1 and 4 CPUs, and written in a decision record. |
| CT-02 | After load stops, the reference service returns at least 50% of the difference between peak and idle memory within 60 s. |

### 5.3 Multi-arch, symbols, crashes

| ID | Governing text | Requirement |
|---|---|---|
| CT-03 | [Docker multi-platform](https://docs.docker.com/build/building/multi-platform/) | One tag resolves to amd64 and arm64. Built natively or by cross-compilation, not under QEMU emulation. |
| CT-04 | [debuginfod](https://sourceware.org/elfutils/Debuginfod.html) | Every binary has a build ID. Release images are stripped. Symbols are published by build ID for as long as the version is supported. |
| CT-05 | [I] | Fatal signal: write a minimal async-signal-safe report to stderr (signal, address, build ID, module offsets, trace ID), then re-raise so that exit code and core dump are preserved. Test: injected SIGSEGV gives exit 139 and a report that symbolises offline to the right line. |
| CT-06 | [Crashpad](https://github.com/chromium/crashpad), [sentry-native 0.17.8](https://github.com/getsentry/sentry-native/releases) | Optional minidump module, off by default. The out-of-process handler's memory is counted in the footprint report. |
| CT-07 | [I] | Core dumps contain secrets and personal data. Secret buffers use `MADV_DONTDUMP` and are cleared after use. Docs say where Kubernetes puts cores (node `core_pattern`) and how to use `emptyDir`. |
| CT-08 | [I] | Frame pointers are kept (`-fno-omit-frame-pointer`), so that production profiling works without DWARF unwinding. The cost is measured in FP-02. |

---

## 6. Memory safety as an adoption blocker

### 6.1 Official positions

| Body | Position | Force |
|---|---|---|
| **CISA / FBI**, *Product Security Bad Practices* v2, January 2025 | Developing **new product lines** for critical infrastructure in C or C++, where memory-safe alternatives are readily available, "is dangerous and significantly elevates risk". Existing products should have published a roadmap by the end of 2025. It names **network-facing code and cryptography** as the priority ([CISA](https://www.cisa.gov/resources-tools/resources/product-security-bad-practices)). | Voluntary. **It describes this project: new, C++, network-facing.** |
| NSA / CISA, June 2025 | Joint sheet urging memory-safe languages ([CISA alert](https://www.cisa.gov/news-events/alerts/2025/06/24/new-guidance-released-reducing-memory-related-vulnerabilities)). It also covers hardening and foreign-function boundaries [S]; the NSA PDF returned 403. | Advisory |
| White House ONCD, February 2024 | Memory-safe languages are the "highest leverage method" ([report, archived](https://bidenwhitehouse.archives.gov/wp-content/uploads/2024/02/Final-ONCD-Technical-Report.pdf)) | Previous administration. In 2026 OMB relaxed attestation rules (4.2). |
| EU CRA | Neither the Act nor the guidance was found to mandate memory-safe languages; Annex I asks for secure design and limited attack surface. **An ENISA or BSI position on C++: not found.** | Binding on outcomes, neutral on language |

**After the CISA roadmap date passed: no enforcement or follow-up found.** The practical force is in procurement questionnaires [I].

### 6.2 Large companies

| Company | Evidence |
|---|---|
| Google, Android | Memory-safety bugs fell below 20% of vulnerabilities in 2025. Google estimates about 0.2 memory-safety vulnerabilities per million lines of Rust against about 1,000 for C/C++. Rust changes: about 4 times lower rollback rate and 25% less review time ([post](https://blog.google/security/rust-in-android-move-fast-fix-things/)). The Rust density rests on **one** near-miss in about 5 million lines. |
| Google, Chromium | **Rule of 2**: pick no more than two of untrustworthy input, unsafe language, high privilege ([rule](https://chromium.googlesource.com/chromium/src/+/main/docs/security/rule-of-2.md)) |
| Cloudflare | Chose Rust over C for its proxy, with safety as a stated reason ([post](https://blog.cloudflare.com/how-we-built-pingora-the-proxy-that-connects-cloudflare-to-the-internet/)) |
| Microsoft | A distinguished engineer's 2025 post, "eliminate every line of C and C++ from Microsoft by 2030", was later described by him as a research project, not a strategy ([The Register](https://www.theregister.com/2025/12/24/microsoft_rust_codebase_migration/)). **Do not quote it as company policy.** |

### 6.3 Evidence that hardened C++ helps

Google's hardened libc++ across hundreds of millions of lines ([security blog, November 2024](https://security.googleblog.com/2024/11/retrofitting-spatial-safety-to-hundreds.html)):

- 0.30% average performance cost.
- More than 1,000 bugs found. 1,000 to 2,000 new bugs a year expected to be prevented.
- Baseline segmentation-fault rate down 30%.
- One internal red-team exercise disrupted, and another would have been prevented.
- Only five services opted out ([Sutter trip report](https://herbsutter.com/2026/03/)).

**What it does not do.** It covers bounds and similar preconditions in the standard library. The same Google post puts spatial bugs at 40% of in-the-wild memory-safety exploits over a decade. Use-after-free, data races and raw pointers remain. Those are the typical failures of **asynchronous C++ servers**: a coroutine or callback that outlives its request [I].

**State of the standard:**

- C++26 adds a hardened standard library, contracts, and defined behaviour for uninitialised reads ([trip report, March 2026](https://herbsutter.com/2026/03/)).
- **C++26 is not published.** The first DIS ballot failed, with five national bodies voting against, mainly over contracts. A second ballot is planned ([trip report, November 2026](https://herbsutter.com/), the top post of the blog on the research date).
- Profiles are not in C++26.
- A C++23 project can use today: `_LIBCPP_HARDENING_MODE_FAST` ([libc++](https://libcxx.llvm.org/Hardening.html)), `_GLIBCXX_ASSERTIONS`, GCC [`-fhardened`](https://gcc.gnu.org/onlinedocs/gcc/Instrumentation-Options.html), and the MSVC STL's hardening ([wiki](https://github.com/microsoft/STL/wiki/STL-Hardening)).
- GCC 16 still labels C++23 library support "experimental" ([release notes](https://gcc.gnu.org/gcc-16/changes.html)).

### 6.4 The honest "why not Rust or Go?" case

**Against us:**

1. Rust ties with C++ on footprint here and removes the largest class of severe bugs by default.
2. Go gives about the same memory, far simpler builds, an in-toolchain FIPS module, and a mature cloud ecosystem.
3. CISA's text advises against starting this kind of product in C++.
4. For our own audience, **coding agents**, a compiler that rejects memory errors is an advantage. An agent that writes C++ gets less feedback before runtime [I].
5. Many needed pieces have official Go, Java or Rust libraries and no C++ one: CloudEvents, SPIFFE (3.4, 3.5).
6. C++ HTTP servers have recent CVEs. cpp-httplib: request smuggling ([CVE-2026-34441](https://nvd.nist.gov/vuln/detail/CVE-2026-34441)). Drogon: ORM SQL injection ([CVE-2026-94144](https://nvd.nist.gov/vuln/detail/CVE-2026-94144)) and path traversal on Windows ([CVE-2026-105144](https://nvd.nist.gov/vuln/detail/CVE-2026-105144)); NVD records no vendor response for the Drogon pair. **None of the three is a memory bug.** Logic flaws and slow response hurt as much. Rust stacks have denial-of-service advisories too ([RUSTSEC-2026-0258](https://rustsec.org/advisories/RUSTSEC-2026-0258)) [S].

**For us:**

1. Organisations with large C++ code bases will not rewrite them. They need modern service plumbing next to that code, in process, without a foreign-function boundary.
2. Some libraries are C++ first: inference engines, trading, simulation, media, geometry.
3. No C++ option combines Spring's breadth with enterprise release discipline. userver is closest and is Apache-2.0 ([repo](https://github.com/userver-framework/userver)). **Explain why this is not a contribution to userver.**
4. Hardening has measured benefits at low cost, and no C++ web framework was found that makes it a tested promise (absence of evidence, not proof).

**Say plainly in the README [I]:** *"If you start from nothing and have no C++ constraint, consider Rust or Go."* That sentence buys credibility with the people who will review us.

### 6.5 What a new C++ network framework must do to be defensible

| ID | Requirement |
|---|---|
| MS-01 | A published memory-safety roadmap, linked from the README, in the form CISA asks for: priority components, measures, dates. |
| MS-02 | All release builds use library hardening in a terminating mode and the [OpenSSF compiler options](https://best.openssf.org/Compiler-Hardening-Guides/Compiler-Options-Hardening-Guide-for-C-and-C++.html). A binary check (checksec, annobin) fails the build if one is missing. Hardening is on by default for **user** builds too. |
| MS-03 | The hardening cost is measured in FP-02 and published. Benchmarks are never run with hardening off. |
| MS-04 | Banned in framework code and enforced by clang-tidy or a custom check: raw `new`/`delete`, owning raw pointers, C arrays, pointer arithmetic, `reinterpret_cast` outside an allow-listed file, `const_cast`, C string functions, unchecked `operator[]` on raw pointers. `-Wunsafe-buffer-usage` is an error in Clang CI. |
| MS-05 | Structured concurrency only: no detached task or thread. A request's coroutines end before its state is destroyed. Coroutine parameters that are references or views are rejected by lint unless annotated. |
| MS-06 | Every parser of untrusted bytes (HTTP/1, HPACK, HTTP/2 frames, URL, multipart, JSON, JWT, cookies, config) has a fuzz target. At least 90% line coverage, 24 CPU-hours per release, 0 open crashes. |
| MS-07 | Continuous fuzzing with [ClusterFuzzLite](https://google.github.io/clusterfuzzlite/) from day one. [OSS-Fuzz](https://google.github.io/oss-fuzz/getting-started/accepting-new-projects/) requires a significant user base or critical importance, so apply later. |
| MS-08 | The full test suite runs under ASan + UBSan, TSan and (Clang) MSan on each merge. 0 suppressions without an issue link. |
| MS-09 | Sandbox option after startup: drop privileges, seccomp filter, [Landlock](https://docs.kernel.org/security/landlock.html) file rules. This answers the Rule of 2 on the privilege side. |
| MS-10 | Prefer proven parsers and TLS over new ones. Evaluate a **memory-safe component behind a C ABI** (for example rustls or a Rust HTTP parser) for the most exposed layer, and record the decision. |
| MS-11 | Limits on by default: header size, body size, streams, resets, nesting depth, decompression ratio, slow-client timeouts. Each has a test that sends one unit too many. |
| MS-12 | Generated and example code passes the same checks. Agents copy examples, so an unsafe example is a defect of high severity. |
| MS-13 | An independent security audit before 1.0. The report is public. |
| MS-14 | Security fix release within 7 days for critical issues. Drill once per half-year. |

---

## 7. Decisions this research forces

| # | Decision | Recommendation [I] |
|---|---|---|
| 1 | Headline reason | Spring-class cohesion for C++, at native footprint, hardened by default. Not "fastest". |
| 2 | First proof | A C++ implementation of the Quarkus/Spring comparison application, with Axum and Go beside it, **before** broad framework work. Stop or re-scope if FP-10 fails. |
| 3 | Relationship to userver and Drogon | Write down why a new framework is better than building on one of them. |
| 4 | Wiring model | Compile time by default. Runtime reflection-style containers cost footprint and repeat the native-image pain in reverse. |
| 5 | Default image | glibc on distroless. Static musl second. Separate FIPS profile. |
| 6 | Telemetry | Wrap `opentelemetry-cpp`, OTLP over HTTP, gRPC optional. Measure its cost first. |
| 7 | Licence | Apache-2.0, evaluate the LLVM exception. |
| 8 | Legal home | Decide before money is taken. A paid edition makes the seller a CRA manufacturer. |
| 9 | Language level | C++23 now; C++26 hardening through vendor switches. Do not depend on contracts until the standard is approved. |
| 10 | Rust at the edge | Decide openly whether the exposed parser or TLS layer may be Rust behind a C ABI. |

---

## 8. Could not verify

- No measured figures exist here for our own design. FP-05 values are targets.
- The ACM Queue article on hardened libc++ and the NSA PDF returned 403. The Google blog and the CISA pages were used instead.
- OAuth 2.1 IESG state, EN 40000-1-3 status and Gateway API mesh history come from search summaries.
- Whether CISA has updated, enforced or withdrawn its 2025 guidance since publication: not found.
- The cause of the C++ al2 / al2023 cold-start gap: not investigated.
- HttpArena and the Quarkus lab are run by interested or small parties. No neutral, institution-run successor to TechEmpower was found.
