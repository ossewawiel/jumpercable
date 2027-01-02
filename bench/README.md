# The reference service and its rivals

STOP-1 and STOP-2 (`docs/spec/00-vision.md`) compare Jumpercable's thin slice with the same small service in Rust with Axum and in C++ with
userver. This folder holds that service, its tests and the script that measures it.

| Path | Holds |
|---|---|
| `service/` | The tables, the data and the collector's settings. Every service uses the same ones |
| `tests/` | The acceptance tests, the answers of the public application, and the planted faults |
| `original/` | Builds the public application, which supplies the right answers |
| `axum/`, `userver/` | The two rivals |
| `tools/` | One image with the load generator, the probe and what the tests need |
| `measure.py`, `services.json` | Builds, starts, tests and measures every service |
| `limits/` | The check of D-87: `python bench/limits/check.py` sends many large bodies at once to a container of 128 MiB. It takes about five minutes |

## 1. The service

The base is the public comparison application, [quarkusio/spring-quarkus-perf-comparison](https://github.com/quarkusio/spring-quarkus-perf-comparison)
at commit `78d7f2d`: its `TCK.md`, its `openapi.yml` and what its Spring Boot 4 version does. Fruits have prices in stores.

| Route | Answer | From |
|---|---|---|
| `GET /fruits` | 200, a list of every fruit with its prices | public |
| `GET /fruits/{name}` | 200, one fruit. 404 without a body when the name is unknown | public |
| `POST /fruits` with `{"name", "description"}` | 200, the new fruit with its `id` | public |
| `PUT /fruits/{name}/prices` with `[{"storeId", "price"}]` and a bearer token | 200, the fruit with its new prices | **ours** |
| `GET /health/live` | 200 while the process runs. It never calls the database | public has it under another path |
| `GET /health/ready` | 200, or 503 when the database does not answer within one second | public has it under another path |

**JSON.** A fruit is `{"id", "name", "description", "storePrices": [{"store": {"id", "name", "currency", "address": {"address", "city", "country"}}, "price"}]}`.
A price is a JSON number. A field that is null, or a list or text that is empty, is left out.

**Bad input.** Broken JSON, or a name that is missing or blank, gives 400. A media type other than JSON gives 415, and a method that a path does not have gives 405. A name that exists already is
refused with an error status, and nothing changes. The tests fix no body for an error, because the public application documents none.

**The transaction (ours).** `PUT /fruits/{name}/prices` replaces all prices of one fruit. An unknown fruit gives 404. A price that is missing or
negative gives 400. An unknown store, or the same store twice, gives 409, and then the old prices are all still there. The new list may be empty.

**The token check (ours).** The token is a JWT, signed with RS256. The service gets the public key, the issuer and the audience as settings. Without a
valid token the answer is 401, whatever the body says. SEC-04 names the refused tokens: `alg: none`, a wrong issuer, a wrong audience, an expired
date, and a symmetric signature made with the public key as its secret. A token without `exp`, `iss` or `aud` is refused too. The clock gets no leeway.

**Traces.** Each request to `/fruits` makes a server span: its kind is SERVER, or it has the attribute `span_kind` = `server`, because userver's exporter
sends no kind. It continues an incoming W3C `traceparent` and obeys its sampled flag. Without one, the service samples
10 percent of the requests. Inside it, a span has the name of the operation: `FruitService.getAllFruits`, `FruitService.getFruitByName`,
`FruitService.createFruit` or, ours, `FruitService.replacePrices`. Each SQL statement has a span as well. Spans go out in batches over OTLP.
A malformed `traceparent` never causes an error.

**Logs** go to standard output as JSON, from level info. A request that succeeds writes no line, because a service that logs each request does work
that the others do not.

**Settings.** All come from the environment. A service that misses one must not start.

| Variable | Meaning |
|---|---|
| `PORT` | Where the service listens, on every address |
| `DATABASE_URL` | `postgresql://user:password@host:port/database` |
| `DATABASE_POOL_SIZE` | The most connections in the pool |
| `TOKEN_ISSUER`, `TOKEN_AUDIENCE` | What a token must say |
| `TOKEN_PUBLIC_KEY_FILE` | The path of the public key, as PEM |
| `OTEL_EXPORTER_OTLP_ENDPOINT` | The collector, `http://host:4317`. Port 4318 takes OTLP over HTTP |
| `OTEL_SERVICE_NAME` | The name in the traces |
| `OTEL_TRACES_SAMPLER_ARG` | The part of the requests to sample, `0.1` |

**The work in the database is fixed too,** because a service that asks less looks faster than it is.

- A read is one statement that joins the three tables and returns rows. The service builds the JSON, not PostgreSQL.
- `POST` is one `INSERT` that takes its `id` from `fruits_seq`. One statement is its own transaction.
- `PUT` is one transaction: lock the fruit's row, delete its prices, insert the new ones with one statement, read the fruit.
- Statements are prepared once per connection. No service caches an answer or a row.

## 2. What we changed or left out

| Point | Why |
|---|---|
| The transaction and the token check are ours | Issue #17 names both, and the public application has no route that needs either. Its one write is a single statement, so nothing can roll back by half |
| No cache for stores | The public specification asks for Hibernate's second-level cache. That belongs to an object-relational mapper, which is out of scope for Jumpercable |
| No metrics endpoint | Issue #17 does not name metrics. It must come back before a comparison that covers them |
| Traces only, no logs or metrics over OTLP | The same reason |
| A pool of 10 and not 50 | The public specification runs on 4 CPUs. Ours gets 1. The size is a setting, and equal for every service |
| No TLS and no HTTP/2 | Neither #17 nor the public application asks for them. `docs/research/04-cloud-footprint.md` does, in FP-01 |
| Own paths for health | The public application uses its framework's path. The tests take the paths as arguments |

## 3. The rivals

Both follow their own community's way. Both answer the same requests with the same statements in the database, and the differences that we know of are
listed below. Neither has a trick that a normal team would not use.

| | Axum | userver |
|---|---|---|
| Version | axum 0.8.9 on tokio 1.55.0, Rust 1.100.1 | userver 3.3, its own package for Ubuntu 24.04, GCC 13 |
| Build | `--release`, link-time optimisation, one code unit, stripped | `Release` (`-O3`), stripped. The package holds libraries without link-time optimisation |
| PostgreSQL | tokio-postgres with a deadpool pool | its own driver and pool |
| JSON | serde | types and code from its schema generator, chaotic |
| Token | jsonwebtoken with aws-lc | its own `crypto::jwt`, with OpenSSL |
| Traces | OpenTelemetry SDK, OTLP over gRPC | its own exporter, OTLP over gRPC |
| Threads | tokio reads the CPU limit by itself | from its configuration file, so `services.json` hands over the CPU limit. One more thread each for files, network events and gRPC |
| Memory allocator | glibc | jemalloc, which userver links by default |
| Image | `distroless/cc-debian13` with one program | the same base, with the program and its libraries |

Points where we had to choose:

- **gRPC for the traces.** userver exports only over gRPC. Axum uses gRPC as well, so that both use the same protocol. The spans still differ a little: see below.
- **One connection at the start.** userver opens four before it listens, and an Axum pool opens none. Both now open one, because this counts in the first
  answer and in the idle memory.
- **Requests wait for the database.** userver refuses a request when 200 others wait for a connection. An Axum pool has no such limit, only the 5 seconds
  below. userver may now queue 5,000, which is 5 seconds of our load. Waiting requests cost memory, and the peak
  holds the warm-up too. In five trial runs without a failure on a busy PC the peak of userver lay between 55 and 96 MiB. In three of them the answers under load
  were fast, and the peak still rose with the time that 99% of the warm-up took: 55 MiB at 0.4 s, 68 at 1.0 s, 86 at 1.8 s. So look at `warm_up_p99` and
  `latency_p99` before you trust a memory figure.
- **Batches of spans.** Axum sends its spans when it has 512 of them, or after 5 seconds: the defaults of OpenTelemetry. userver knows only a time. At
  1,000 requests per second we counted 344 spans each second from Axum and 358 from userver. So userver sends every 1.5 seconds, and its largest batch held 601.
  With another `--rate` this no longer fits. userver's own default is 100 ms. On a quiet PC its peak was 25 MiB with 100 ms, 29 with 1.5 s
  and 38 with 5 s, as medians of three runs each. One run with 5 s had 106 (`docs/releases/0.1/thin-slice.md`, section 8).
  When userver stops, it loses the spans that still wait, so the script waits 6 seconds before it stops a service.
- **No line per request.** userver logs the start of each request by default. Its own switch, `USERVER_LOG_REQUEST`, turns that off.
- **No congestion control in userver.** Its template has it. It refuses requests under pressure, and Axum has no such part.
- **Timeouts.** Both wait at most 5 s for a connection. The template of userver gives up after 750 ms, and refuses requests while the database is still
  warming up. userver also ends a statement after 5 s, and Axum has no such limit.
- **SQL spans.** userver writes them by itself, with more details than ours in Axum. We expect a small difference at 10 percent sampling, and have not measured it.
- **Statistics in userver.** It counts and times each request for its own metrics, also when nobody reads them. Axum has no such part.

## 4. Measure

```
python bench/measure.py            the quick run, for a look and for a check of the script
python bench/measure.py --full     the run whose figures count
```

It needs Python 3.11 and Docker, on Linux or on Windows with Docker Desktop. Each run builds the images, then tests every service: it must refuse to
start when a setting is missing, pass `tests/acceptance.py`, answer the health checks while the database hangs, and recover. Then it measures. The
result goes to `bench/results/` as JSON, with the versions, the machine, the limits and every single run.

**Figures from a cloud or shared machine are not the result.** They prove only that the script works. The figures for STOP-1 and STOP-2 come from the
owner's own PC, from the same script with `--full`, while nothing else runs there.

| Figure | How it is taken |
|---|---|
| `memory_peak` | `memory.peak` of the container's control group, from its start to the end of the load. With version 1 of the kernel's interface, `memory.max_usage_in_bytes` |
| `memory_idle` | `memory.current` after some seconds without traffic: 1 in the quick run, 60 in the full one |
| `memory_anonymous`, `memory_pss` | The program's own memory, and its proportional share, after the load. See below |
| `cpu_per_request` | The CPU time of the control group during the load, divided by the good answers |
| `first_answer` | From the moment that Docker calls the container started, to the first 200 of `GET /fruits` with all fruits. A prober asks every millisecond. Docker still sets up the container in that time. The script measures this part with an empty program and reports it as `container_start_ms`. It is the same for every service, so compare differences and not ratios. It is a warm start: the tests ran the image before, so its files are in memory already. That helps a large image most. A cold start is not measured |
| `latency_p50`, `latency_p99` | As the load generator sees them |
| `warm_up_p99` | The same for the warm-up, whose waiting requests count in `memory_peak` |
| Image size | All layers, unpacked, and packed by the script itself with gzip |

**File pages.** The kernel charges a page of a program's file to the container that reads it first. That is the one of the tests, so `memory_peak`
leaves out the program's own code for every service. On a fresh machine the first container pays for it. `memory_pss` includes the pages that a
program has in use, so read both figures together, above all for a program with a large file.

**Equal terms**

- Each run starts a new container with the same limits: 1 CPU, 128 MiB, no swap, read-only, no rights. FP-04 names these limits.
- Each run gets its own fresh copy of the same database. The services take turns, and the order changes each round.
- vegeta sends 1,000 requests per second at a constant rate, whether answers come or not: 70 percent read one fruit, 20 percent read all, 10 percent
  replace prices. A warm-up with the same load comes first. The replaced prices equal the old ones, so the data stays the same.
- The service, the database and the rest get their own processor cores. On a machine with too few cores they get their own threads. The result says
  which.
- A run with a failed request, also in the warm-up, too few spans, a line in the log for each request, or a bad end is a problem, and the script ends with code 1.

**A third service is one line** in `services.json`: `"jumpercable": {"folder": "jumpercable"}`, with a Dockerfile in that folder. The settings of
section 1 arrive as environment variables, and `environment` adds or replaces some.

Behind a proxy with its own certificate, set `BENCH_DOCKER_BUILD` to a command that stands in for `docker build`.

`python bench/measure.py --services original --tests-only` builds the public application and runs the tests against it.

## 5. Licences

| What | Licence |
|---|---|
| The public comparison application. Its code is built and run, and not copied. Its fruits and stores are copied, in `service/schema.sql` and `tests/answers.json` | Apache-2.0 |
| userver | Apache-2.0. It bundles parts under the Boost, MIT and BSD licences |
| axum, tokio, jsonwebtoken, rust_decimal, tracing, tracing-opentelemetry, tracing-subscriber | MIT |
| serde, tokio-postgres, deadpool-postgres | MIT or Apache-2.0 |
| opentelemetry, opentelemetry_sdk, opentelemetry-otlp | Apache-2.0 |
| axum-tracing-opentelemetry | CC0-1.0 |
| The other Rust packages in `axum/Cargo.lock` | MIT, Apache-2.0, ISC, BSD, Zlib, CC0 or Unicode, by their own package data |
| vegeta, cryptography, PostgreSQL, the OpenTelemetry collector: tools, not part of a service | MIT, Apache-2.0 or BSD, PostgreSQL, Apache-2.0 |

The userver image also carries shared libraries from Ubuntu 24.04, at the versions of the archive on 2026-12-15:

| Libraries | Licence |
|---|---|
| abseil, cctz, gRPC, OpenSSL | Apache-2.0 |
| protobuf, re2, libcurl, OpenLDAP, Cyrus SASL, zstd, jemalloc, libev, libyaml-cpp, fmt, brotli, nghttp2, c-ares, libpsl, libffi, bzip2, zlib, xz, ICU, p11-kit, MIT Kerberos, com_err | BSD, MIT, zlib, Unicode, public domain and similar free licences |
| Boost, Crypto++ | Boost |
| GnuTLS, nettle, hogweed, GMP, libtasn1, libidn2, libunistring, keyutils, librtmp, libssh | LGPL. They come with Ubuntu's libcurl |

This table follows Ubuntu's copyright files, and nobody has checked it a second time. Check it before the image is published.
