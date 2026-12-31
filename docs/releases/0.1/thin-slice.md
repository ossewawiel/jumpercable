# The thin slice: a log for the decision in step 6

Issue #5. One agent builds one path through every tier, with the signed public headers as they stand. This file holds what was found, one
fact in each sentence. A sentence with **not measured** says that nobody took the figure.

| Stage | Holds | State |
|---|---|---|
| 1. The skeleton | Base, settings, container, application, log, async, the server, routes with JSON, `/health/live`, a clean stop | Done on 2026-12-30 |
| 2. The database | The pool, the driver, a read, an insert, a transaction, the readiness probe | Done on 2026-12-30 |
| 3. The token, the traces, the image | The acceptance tests of `bench/`, and the planted faults | Done on 2026-12-30 |
| 4. The numbers | A quick run against `axum` and `userver`, one other setting, two experiments | Done on 2026-12-31 |

## 1. What held in stage 1

- Every public header of the ten modules kept its signed text. No file below `libs/*/include` was changed.
- The table that a field list makes (`detail::shape`) carries settings, JSON and the rules of both. One reader walks it at run time, so a
  new struct adds a table and no code.
- The start finds every fault of the wiring and of the settings in one run, before the first constructor.
- The stop order of D-43 works with a server in it. The port closes first, requests on their way finish, and the rest is cancelled one
  second before the limit.
- A stop function that never returns makes the stop end in time with JUMPER-APP-0003, and what the stuck thread uses stays alive.
- One coroutine for each connection carries all time limits of D-64 with one timer.
- The rules S1 to S7 and the limits L1, L2 of `http.hpp` can be written as one reader that takes its bytes in any pieces. Whole or byte
  by byte, it gives the same result for each of 4,727 damaged requests.
- A thread of the plain pool runs a plain handler, and the event loop goes on.
- The parts of `jumper-net` need no public header, as D-65 says.

### What held in stage 2

- `sql.hpp`, `driver.hpp`, `postgres.hpp` and `ops.hpp` kept their signed text. A pool, a driver on libpq and the health endpoints fit under them.
- The contract between the pool and a driver (D-72) works. The pool never reads the state of a transaction from a text, and it knew it after each
  statement of the tests.
- `give_up` on a connection of its own works with libpq 17 without blocking a loop. 20 statements were given up in a row on one connection, and none
  of the cancel requests hit a later statement.
- The transaction of the reference service is `begin`, four statements and `commit` on a kept connection (D-71). Six writers on one fruit,
  five rounds, gave 30 answers with 200 and one of the six lists each time.
- A failed insert leaves the old prices, because the kept connection goes back without a `commit` and the pool sends `rollback`.
- While the database is paused, readiness answers 503 after 0.80 s, and liveness answers at once. When the database goes on, the next probe is 200.
- The values travel beside the text (D-68). Seven texts that try to be SQL came back as they went in.
- On Linux, `bench/tests/acceptance.py --public-only` passes with 34 checks, and `--database-down` with 2. The 15 checks for `PUT` pass with
  the token left out. A script that is not in the repository ran them. The checks of the token and the traces wait for stage 3.

### What held in stage 3

- `telemetry.hpp` kept its signed text. The spans, the sampler, the batches and the last send fit under it.
- A span is a context (D-75). So `Span::current()` finds it on whichever thread the work goes on, also in `jumper::blocking`.
- The stop order of D-43 gives the last send its place by itself. The exporter belongs to the phase `infrastructure`, so it stops after the server and
  the pool, and the spans of requests that the stop cancelled still leave.
- `jumper::Middleware` carries a login. It sees the name of the route before anybody reads the body, so 401 comes before 400.
- `jumper-web` and `jumper-http` know nothing of `jumper-telemetry`. The server has a small inner list of observers, and telemetry is one.
- `jumper::from_json` reads the claims of a token. A struct that lacks a member skips it, and a number in a text is no number.

## 2. Where a header was wrong or too narrow

All findings of the four stages in one list, the most serious first. No header was changed. Each row says what the slice does in its place. The
number of a row is the one that it got when it was found, because the text and the messages of the commits use it. Stage 4 changed the rows 12 and 21,
and found no new one.

- Rows 21 and 12 cost memory and CPU, and STOP-1 is about both.
- Row 1 makes a user write three structs more.
- Rows 14, 15 and 23 leave a promise of a header open, or a limit.
- Rows 2, 3 and 4 are the only places where the slice went around a header.
- Rows 13, 16, 19, 18, 8, 26, 7, 9, 10 and 11 ask for a sentence or a small addition.
- Rows 22, 24, 20, 17, 25, 5 and 6 need no change of a header.

| Row | Stage | Header | What was needed | Smallest change | What the slice does |
|---|---|---|---|---|---|
| 21 | 3 | `async.hpp`, `jumper.async.plain.threads`, 200, and D-30 | STOP-1 allows 1.5 times the memory of Axum. A burst of requests makes up to 200 plain threads, and they stay. The service is then at 1.9 to 3 times. See "Where the memory goes" | A default that follows the CPU limit, with a longer queue. For example 20 threads for each CPU, 200 at most, and a queue of 1000. The owner decides | The default of the header |
| 12 | 2 | `postgres.hpp`, "What the driver does for the pool", and `driver.hpp`, `reset` | The reference service prepares each statement once for each connection. A session goes back with `discard all`, and PostgreSQL then forgets every prepared statement. So after each kept connection the next requests prepare again | In `postgres.hpp`: the parts of `discard all` without `deallocate all` and `discard plans`, sent as one text. In `driver.hpp`: "a driver may keep what it has prepared" | `discard all`, as the header says. It costs a `PUT` about 1.5 ms and the read after it about 0.5 ms. See "What preparing again costs" |
| 1 | 1 | `json.hpp`, "What is written" | A field that is null, or a text or a list that is empty, is left out of the answer. The reference service asks for that (`bench/README.md`, section 1). The writer always writes `null`, `""` and `[]` | A mark `omit_empty` for a field in `describe.hpp`, and a line about it in `json.hpp` | The service has a struct for each of the four forms of a fruit. See "What the missing mark costs" |
| 14 | 2 | `container.hpp`, `StarterRegistry` | `sql.hpp`, `ops.hpp` and `postgres.hpp` promise that `--jumper-check` finds JUMPER-SQL-0016 and JUMPER-OPS-0001 without building a component. A starter can list components and settings, and no check | A line `starter.check(function)` that gets the settings and gives faults | The faults come at the start, from a start function, below a fault JUMPER-APP-0002 |
| 15 | 2 | `sql.hpp` and `driver.hpp` | No limit for the size of an answer. A driver reads an answer whole, so one statement can take the memory of the process | A setting, and a line in `driver.hpp` that the driver keeps to it | A fixed limit of 64 MB in the driver, as `statement_refused`. The connection is then closed |
| 23 | 3 | `telemetry.hpp`, `otel.bsp.max.queue.size` | The queue counts spans. A span may hold 128 texts of 1024 bytes, so 2,048 spans can take 256 MB, in a container of 128 MB | A sentence: "and no more than 8 MB of texts. What is over that is dropped as `queue_full`" | Exactly that |
| 2 | 1 | `config.hpp`, class `Config` | The container and the application read values through a `Config` that they get. Its state is private, and no friend and no function "for the library" reaches it, as `EventLoops::state()` does | A function `state()` "for the library" | An explicit template instantiation that names the private member. C++ allows it, and it is a trick |
| 3 | 1 | `app.hpp`, `detail::run` and `Application` | `run` gets a list whose length is known at run time. The constructor of `Application` that takes such a list is private, and `run` is no friend | `friend int detail::run(...)` in `Application` | The same trick |
| 4 | 1 | `async.hpp`, class `TaskScope` | A connection must live on the loop of its socket. `start` picks the loop itself, and the state of a scope is private | A function `state()` "for the library", as `EventLoops` has | The same trick |
| 13 | 2 | `driver.hpp` | It does not say who prepares, for how long, and what happens when the server has lost a plan | "A driver may prepare a text on its first use and keep it for the session. The caller never notices: when the database says that the plan is gone, and no transaction is open, the driver prepares again and sends the statement once more" | Exactly that. 256 texts for each connection, and more go out unprepared |
| 16 | 2 | `driver.hpp`, `SqlFailure`, `SqlColumn`, `SqlAddress`; `sql.hpp`, `SqlValue` | The header tells the author of a driver to fill these by the names of the fields. GCC warns then about each text that is left out (`-Wmissing-field-initializers`), and our own build stops there | `std::string said{};` for each text | A function that fills them |
| 22 | 3 | `telemetry.hpp`, spans of our own, and D-82 | A statement of the database is a span of the kind CLIENT. `Telemetry::span` makes only INTERNAL, and no call gives another kind | None in the header. `jumper-sql` makes the span itself, as D-82 plans for later | The service wraps each statement. Its span has `db.system.name` and `db.query.text`, and the kind INTERNAL |
| 19 | 2 | `web.hpp`, `routes(starter, ...)` | `ops.hpp` says that an endpoint which the settings do not name has no route. `routes` takes no condition, and its function gets no settings | `routes(...)` gives the row back, so that `.when(...)` fits | Only `health` is built, and a list without it stops the start |
| 18 | 2 | `ops.hpp`, `HealthCheck` and `Health::down` | One says that the log gets a line "with its name and the code". The sentence of the other says that the log gets the exception | One of the two | The line has the name, the code and the text of the exception |
| 8 | 1 | `json.hpp`, `JsonLimits::nesting` | A struct that holds itself costs thread stack for each level. A setting far above 1000 can end the process | One sentence at `server.max-json-nesting`: how far it is tested | Tested to 1000 levels on a stack of 1 MB, in a debug build on Windows |
| 26 | 3 | `bench/measure.py`, line 65, and `bench/README.md` | `measure.py` gives Docker one folder and expects the `Dockerfile` in it. This service is built from `libs/` and `cmake/`, which stand outside of `bench/jumpercable/` | A key `dockerfile` in `services.json`, so that the folder and the file can differ | `Dockerfile` and `.dockerignore` stand at the top of the repository, and the row says `"folder": ".."` |
| 7 | 1 | `json.hpp`, rule 4 | The header does not say what `null` as an item of a list is | One sentence | It is `wrong_kind` |
| 9 | 1 | `http.hpp`, S3 | It does not say what `transfer-encoding: chunked, chunked` is | One sentence | 400 |
| 10 | 1 | `http.hpp`, S2 | It does not say what an empty `host` is | One sentence | 400 |
| 11 | 1 | `http.hpp`, L3 | It does not say if the one empty line before a request starts the time for its header lines | One sentence | It does not, so the idle time still counts |
| 24 | 3 | `telemetry.hpp`, `Telemetry::dropped_spans` | After the last send nobody can ask any more, because components are destroyed inside `stop()` | None. The log line of the stop has the counts | A test reads the number in the destructor of a component |
| 20 | 2 | `async.hpp`, `plain_handler` | A health check runs at once or not at all, and never waits in the queue | None. It is work for the library alone | A flag in the inner context, which the pool reads |
| 17 | 2 | `postgres.hpp`, `sslmode` | The default is `prefer`. The slice has no TLS | None. The full build needs OpenSSL in libpq | The address must say `sslmode=disable`. Every other value, and silence, stop the start |
| 25 | 3 | `telemetry.hpp`, `otel.metrics.exporter` | The default is `otlp`. The slice sends no metrics | None. It is work that waits | The setting must say `none`. Every other value, and silence, stop the start |
| 5 | 1 | `web.hpp`, an empty `std::optional` | The reference service gives 404 without a body. The header always gives a problem document | None. It is Spring's own difference, and the header is clear | The handler returns `jumper::Response{404}` |
| 6 | 1 | `ops.hpp`, the paths of the probes | The reference service has `/health/live` and `/health/ready`. The header has fixed paths below `/actuator` | None. `bench/services.json` can hand other paths to the tests | In stage 1 a route of the program asks `jumper::Availability` |

**Where the memory goes** (row 21). One look, and not the measurement of stage 4. Limits: 1 CPU and 128 MiB. Load: 1,000 requests per second
for 3 seconds of warming up and 8 seconds of load. Each service ran twice, in turn. Other programs ran on the PC.

| | Axum | The slice, 200 plain threads | The slice, 20 plain threads and a queue of 1000 |
|---|---|---|---|
| `memory.peak` | 9.0 and 8.8 MiB | 17.0 and 26.2 MiB | 9.6 and 9.9 MiB |
| PSS under load | 12.8 and 12.9 MiB | 21.5 and 27.2 MiB | 16.5 and 16.8 MiB |
| CPU for each request | 382 and 362 µs | 478 and 594 µs | 452 and 515 µs |
| 99th percentile | 21.7 and 27.5 ms | 29.8 and 29.7 ms | 25.3 and 27.2 ms |

- At the start of the load the pool opens its ten connections and prepares its statements. Requests pile up behind it, and each takes a plain
  thread. The process had 154 to 213 threads after that, and 33 with the other setting.
- With 200 threads the PSS is 5 to 10 MiB higher than with 20, and the peak 7 to 16 MiB. A part is their stacks: 21 kB each. The rest is in `malloc`: rows and texts of 200 requests at
  the same moment, spread over many threads.
- Fewer arenas of `malloc` do not repair it. With `MALLOC_ARENA_MAX=2` and 210 threads the PSS was the same.
- `libcrypto.so.3` takes 5 MiB of the PSS. Most of it is the file, which every container of this base shares. The image without the token check, in
  stage 2, had 11.8 to 14.7 MiB.
- The event loops follow the CPU limit: one for one CPU. The plain pool does not, because D-30 and the header fix 200.

**Where the CPU goes.** `perf` shows most of the time in the kernel, and there in waking threads. A plain handler goes from the event loop to a thread,
and each statement goes from that thread to a loop and back. `strace -c` counted more calls of `futex` than of any other system call. A sampler that
takes no trace did not change the CPU visibly, so the traces cost little. The slice stands at 1.2 to 1.6 times Axum, and the limit is 1.5. **Not
measured:** what `discard all` adds (row 12), and a plain thread that talks to PostgreSQL itself without a loop.

**What the missing mark costs** (row 1). Three more structs beside `Fruit`, their lists, the choice between the four and the function for
the list are 37 lines of the service. The library writes each fruit, and the service writes the brackets and the commas of the list, because
one `std::vector` cannot hold four types. For the ten fruits of the start that is 11 of 5,485 bytes, or 0.2 percent. The library wrote the
other 99.8 percent. The route returns a `jumper::Response`, so the schema of the answer is lost, and `accept` is not looked at. Each fruit
is a text of its own that is copied into the answer. **Not measured** alone.

**What preparing again costs** (row 12). One client sent a `PUT` and a `GET` in turn, on one connection, to a release build on Linux. The
second program is a copy of the driver that sends the parts of `discard all` and keeps its plans. It is not in the repository. Each figure
is a median of 1,500 requests, from two rounds. PostgreSQL ran with `synchronous_commit` off, because the disk hides the difference
otherwise. Other programs ran at the same time.

| | `discard all`, as the header says | The copy that keeps its plans |
|---|---|---|
| `GET` after a `GET` | 0.75 and 0.78 ms | 0.76 and 0.73 ms |
| `PUT` | 4.05 and 4.22 ms | 2.62 and 2.77 ms |
| `GET` after a `PUT` | 1.28 and 1.29 ms | 0.75 and 0.79 ms |

With `synchronous_commit` on, the `PUT` of the slice took 20.8 ms. The copy was not measured that way. The cost in CPU is **not measured**.

D-54 sketches the wait for a client that is gone as `first(closed(), answer())` for each request. The slice has a callback on the
connection and one stop source for each request, because `first` makes two tasks more for each request. No text of a header depends on it.

What the headers of the later stages will not carry, found by reading:

- `telemetry.hpp` and D-82: 0.1 makes no span for a statement of the database. The reference service needs one for each. The service must
  wrap each call in `Telemetry::span`.
- `sql.hpp`: a struct of a row is flat, so the join of three tables gives one flat struct, and the service groups the rows. That is 9 lines.
- `ops.hpp`: `jumper.health.timeout` is 2 s by default, and the reference service wants 503 within 1 s. The service sets 800 ms.
- `app.hpp`: `jumper::run` takes no `Config`. The names of the environment that the reference service fixes, such as `DATABASE_URL`, must
  become settings of ours before `run`, or come as rows of `bench/services.json`. The service adds them to the arguments that it hands to
  `run`. That needs no change of a header.

**Tricks inside the library.** Each reaches past what a header offers, and each works on the four compilers:

- Three explicit template instantiations name a private member (rows 2 to 4). Stage 2 added none.
- The driver watches a second handle of the socket of libpq, because libpq may close its own in any call. On Windows it waits for an event
  of the system.
- `JUMPER-OPS` and the pool read the inner state of a context: a flag, and the cancellation of one statement.
- Stage 3 added no new kind. The context carries one pointer more, to the span that runs.

## 3. Libraries

| Choice | Licence | Why | Weighed against |
|---|---|---|---|
| Asio 1.38.2 | Boost 1.0 | D-01 names it. Headers only | 1.40.0 was 11 days old at the choice |
| libyaml 0.2.7 | MIT | It gives events with a line and a column, and builds from four C files. The settings stop at 64 nested levels themselves | yaml-cpp 0.9.0 and rapidyaml: both build a tree that the settings do not need |
| Own reader of HTTP/1.1, 351 lines | ours | S1 to S7 are exact refusals. With a library, a second pass over the same bytes would still have to check most of them | llhttp, picohttpparser |
| Own reader and writer of JSON, 520 lines | ours | It walks the field list at run time, and it names each field that failed. A parser would give a tree, and a second walk would do that work | Glaze, yyjson, simdjson |
| libpq 17.12, built from its source | PostgreSQL | The task names libpq. The source gives the same version on Linux and Windows, and nothing is installed. 17 has a cancel request that does not block and rows in chunks | The libpq of the system: another version on each machine, and none on Windows. libpqxx: it blocks, and it has a pool idea of its own. An own reader of the protocol: smaller, and all of its care would be ours |
| Own writer of OTLP, 118 lines | ours | One message of Protobuf with 20 fields, and nothing is read back. A test reads it with a reader of its own, and the collector of `bench/` takes it | opentelemetry-cpp: it brings Protobuf, Abseil and curl with it. protobuf, nanopb: a code generator for one message |
| Own sender of a batch, on Asio | ours | One `POST` for a batch, and of the answer only its first line. `HttpClient` is not in the slice | libcurl |
| OpenSSL 3.5.10, the package `3.5.10-1~deb13u1` of Debian | Apache 2.0 | For the token check in `bench/jumpercable/` alone. No library of ours links it. The image takes the one of its base, which is there already, with its licence | A build from the source, as for libpq: it needs Perl, and it would be the largest part of the build |

libpq has a build of its own for each system. The slice does not run it. CMake compiles the C files that the client needs, with four small
headers of ours, 103 lines, in place of what `configure` writes. It has no TLS, no Kerberos and no LDAP. Before a version change, the list
of the files and the values must be checked again.

Each archive is pinned to its version and its SHA-256 in `cmake/JumperDependencies.cmake`. `NOTICE` names all three. An image must carry the text of
the MIT licence: the image of stage 3 has it, with the others, in `/usr/share/doc/fruits`.

`FetchContent` downloads the archives when CMake configures. A machine without a network cannot build. The lane containers of the cloud have
none, so a cloud job cannot build this branch today.

**The image.** `Dockerfile` at the top of the repository builds it.

- The compiler is GCC 14.4 of the official image. Its libstdc++ is not newer than the one of the base.
- The flags are `-O3 -DNDEBUG -flto=auto -fno-fat-lto-objects -fPIE -ffunction-sections -fdata-sections -fstack-protector-strong`, and
  `_GLIBCXX_ASSERTIONS` is set. The linker gets `-pie -Wl,-z,relro,-z,now -Wl,--gc-sections`, and `strip` follows. The last two of the compiler
  are the flags of every build of ours, and they cost some time.
- Axum gets `opt-level = 3`, one unit of code with LTO, and `strip`. That is the same kind of optimisation.
- The base is the distroless image that Axum has, at the same digest. The program is 1.7 MB.
- It runs with a read-only file system, without rights and as no root user. `measure.py` starts it that way.

## 4. Lines of code

Counted with `wc -l`, comments and empty lines included.

| Module | Sources | Tests | Public headers, not ours |
|---|---|---|---|
| base | 908 | 205 | 1,326 |
| config | 608 | 171 | 146 |
| log | 338 | 127 | 252 |
| container | 321 | 180 | 874 |
| app | 733 | 329 | 398 |
| async | 905 | 362 | 937 |
| net | 289 | 128 | 0 |
| json | 520 | 165 | 301 |
| http | 1,016 | 509 | 357 |
| web | 454 | 436 | 827 |
| Together, after stage 1 | 6,092 | 2,612 | 5,418 |
| sql | 1,318 | 861 | 1,351 |
| postgres | 847 | 1,004 | 159 |
| ops | 434 | 269 | 355 |
| What stage 2 added to base and async | 5 | 19 | 0 |
| telemetry | 1,144 | 884 | 638 |
| What stage 3 added to base, http and web | 82 | 6 | 0 |

The reference service has 637 lines in C++, with the token and the traces. 211 of them are the token check. The rivals have 439 in Rust and 503 in
C++, and each takes its token check from a library.

## 5. Proof of stage 1

| Where | What ran | Result |
|---|---|---|
| Linux, GCC 15, from nothing | `scripts/lane.sh gcc-15 bash scripts/check.sh fast` | Passed, 15 of 15 tests |
| Windows, Visual Studio 2026, from nothing | `bash scripts/check.sh fast` | Passed, 15 of 15 tests |
| Linux, Clang 21, thread sanitizer | The 13 test programs of the ten modules | Clean |
| Linux, Clang 21, address and undefined behaviour sanitizers | The same | Clean |
| Linux, Clang 21, debug | The same | 12 of 13 passed. The fault was in the test of the program, and section 6 names it. Not run again without a sanitizer |
| Linux, GCC 15, the same sanitizers | The same, one check of the server test before the last state | Clean |
| Linux, GCC 15, release | The same | Passed. The program of this stage is 1.4 MB, not stripped |

`libs/web/tests/run_test.py` starts the program of this stage and asks it with the HTTP client of Python. It reads and writes JSON, asks
`/health/live`, and stops the program with a signal while a request is on its way. The request gets its answer, the program ends with 0, and
standard error is empty.

24 faults were planted in the reader, the server and the router, one at a time, on GCC 15. The tests caught 23. They missed a refusal that closes the
connection at once. A new check in `http-server-test` now catches that one too.

Build times, with every module, every test and every example:

| Where | Time |
|---|---|
| Linux, GCC 15, debug, 12 threads | The whole check took 167 s. The tests were 67 s of it |
| Windows, Visual Studio 2026, debug, 12 threads | The whole check took 302 s. The tests were 93 s of it |

### Stage 2

| Where | What ran | Result |
|---|---|---|
| Linux, GCC 15 | `scripts/lane.sh gcc-15 bash scripts/check.sh fast` | Passed at 041e5e2. 20 of 21 tests passed and one was skipped |
| Windows, Visual Studio 2026 | `bash scripts/check.sh fast` | The same |
| GitHub: GCC 14, GCC 15, Clang 21, Visual Studio 2026 | The workflow `check` | Passed at 041e5e2, all four |
| GitHub, Linux and Windows | The workflow `check the check` | Passed at 041e5e2, both. The job on Windows took 18 minutes, and its limit is 20 |
| Linux, GCC 15, address and thread sanitizers | The tests of async, sql, postgres, ops and web, and the database test | Clean |
| Linux, Clang 21, address and thread sanitizers | The tests of log, async, web, sql, postgres and ops, the run of the service, and the database test | Clean. After the last repairs, at 041e5e2, those of async, sql, postgres and ops and the database test ran again, and they are clean |
| Linux, Clang 21 and GCC 14, debug, at the end of stage 1 | The 13 tests on Clang, and the whole check on GCC 14 | Passed. Section 5 left these two out before |

The database test runs against a real PostgreSQL 17 with 13 cases, on Linux and on Windows. It needs `JUMPER_TEST_POSTGRES`. Without it the
test counts as skipped, and so it is on GitHub and in `scripts/check.sh fast`.

| What goes wrong | A real PostgreSQL | A server of the test that lies |
|---|---|---|
| Nonsense in the place of an answer | Not possible | Yes |
| A hang in the middle of the rows | Yes, the process of the session is stopped with a signal | Yes |
| The connection closes | Yes | Yes |
| The pool is empty | Yes | The pool test has it with a driver of its own |
| A transaction is left open | Yes | The same |
| Nobody knows if the cancel request still comes | No | The pool test has it with a driver of its own |
| The password in a log line or an error | Yes | Yes |

46 faults were planted in the modules sql, postgres and ops, one at a time, on GCC 15. The tests caught 35 in the first round and missed 2:
a quote that is written twice in a text with backslashes, and a caller that leaves the queue at the moment when its connection comes. New
tests catch both. 9 did not compile, and were written again. Of those, the tests caught 8. The last one took away one half of a double
guard, which changes nothing. With both halves away, the tests catch it. Two faults for the repaired places came after that, and the tests
caught both.

Build times, with every module, every test and every example:

| Where | Time |
|---|---|
| Linux, GCC 15, debug, 12 threads | The whole check took 206 s. The tests were 95 s of it |
| Windows, Visual Studio 2026, debug | The whole check took 260 s, on the folder of earlier builds and not from nothing. The tests were 155 s of it |

The limit for the processor holds in part. On Windows `start /affinity 3F` reaches the new processes. MSBuild keeps its workers of an
earlier build, and those helped with all threads. `MSBUILDDISABLENODEREUSE=1` should prevent that, and it was not tried. On Linux `docker
update --cpus 6` came at the end of the check, after the build.

### Stage 3

| Where | What ran | Result |
|---|---|---|
| Linux, GCC 15 | `scripts/lane.sh gcc-15 bash scripts/check.sh fast` | Passed at 7f79f21. 22 of 23 tests passed, and the database test was skipped. It took 352 s |
| Windows, Visual Studio 2026 | `bash scripts/check.sh fast` | Passed at 7f79f21. 21 of 22 tests passed, and the database test was skipped. It took 492 s with other work beside it |
| The image, under 1 CPU and 128 MiB, read-only | `python bench/measure.py --services jumpercable --tests-only` | It refuses to start without any one of the 9 settings. `acceptance.py` passes with 71 checks, and `--database-down` with 2 |
| The same service | `bench/tests/faults.py` | 85 of 85 faults caught, and 4 of 4 with `--database-down`. A script that is not in the repository started it as `measure.py` does |
| Linux, GCC 15, address and undefined behaviour sanitizers | The tests of telemetry, web and the token, the run of the service, and the database test | Clean |
| Linux, GCC 15, thread sanitizer | The tests of telemetry, web and http at ee5a209 | Clean |
| GitHub | The workflows `check` and `check the check` | `check` did not end in its time. At 7f79f21 GCC 15 and Visual Studio 2026 passed. GCC 14 and Clang 21 passed the debug build, the release build and the address sanitizer. With the thread sanitizer every test up to `wrong-uses` passed, and there the limit of 20 minutes cut both off. See section 6 |

On Windows the build finds no OpenSSL, and nothing was installed. The service builds there without its token check and refuses to start. The test
of the run expects that. The token check itself was not tested on Windows by hand. The lane of Clang has no headers of OpenSSL either.

60 faults were planted in the telemetry, the parts of base, http and web that it touches, and the token check, one at a time, on GCC 15. The
tests caught 44 when each ran first. For 11 of the others new tests were written or old ones made sharper, and now they are caught. Among them: a batch
without a time limit, a refused batch that is sent again, an answer that never ends, and a key that is no plain RSA key. One fault
did not compile and one could change nothing, and both were written again. The last three were in code that did nothing, and that code is gone. Two more faults
for the stop came after that, and the tests caught both.

What a collector does in the tests: it takes everything, it answers 503 and then closes and then takes the batch, it never answers, it answers late,
it is gone, its name is unknown, it sends nonsense in 12 forms, among them an answer without an end. In each case the requests are answered
with 200, and no span and no request of the tests waits for the collector.

## 6. Faults and retries

- `distance(...)` found `std::distance` by its argument. It is now `letters_apart`.
- A friend function in a class template was not emitted for other files. A declared function now stands before it.
- `<windows.h>` made macros of `min` and `max`. The build of Asio now sets `NOMINMAX`.
- The compilers refuse a name that hides another one in different places. Visual Studio warned about `bytes`, GCC about `part`, and Clang about
  neither. So one lane alone does not show that a change builds.
- The first JSON reader ended the process at 1000 nested levels, on Windows in a debug build. Its functions held too much on the stack.
  Two small functions now hold a level.
- The first test of the web module took 7.7 s. The cause was the test: a request that waits for an hour is cancelled one second before the stop
  limit, and the test had the default limit.
- A test took a port that the program before had just left. On Linux that needs `SO_REUSEADDR`. The test sets it now.
- One commit, 84a266b, holds sources of `jumper-web` that do not compile. The commit after it repairs them. A search by halves through the history
  must skip it.
- The tests of the http, net and web modules were written together with the code and not before it. Section 5 says how it was
  checked that they can fail.

Stage 2:

- **The pool hung at its stop.** A statement waited for the cancel request, the stop cancelled that wait, and the caller was never told. A
  test found it.
- **A request that the server answers with nonsense could pass as success.** libpq drops a row that comes before its columns and gives no
  result at all. The driver took that for a statement without rows. A test with a server that lies found it.
- **On Windows the driver could not wait for a socket.** Asio cannot take a duplicate of a socket that is not made for overlapped use. The
  driver now waits for an event of the system. The first test run on Windows hung, and it was ended after 150 s.
- **The wrong header on Windows.** vcpkg puts its folder into every project of Visual Studio on a machine where it is integrated. An older
  `libpq-fe.h` came first. Our projects now switch that off for themselves.
- **The thread sanitizer reported a race in the tests of the pool.** A failure was thrown on one thread while the waiter still held it on
  another. The count inside `std::exception_ptr` is in the standard library, which the sanitizer does not see. The waiter now hands the
  failure over.
- **"Check the check" on GitHub failed in six runs of this branch.** Two causes are known. Its fault `no-tests` deletes the tests of one
  module. First our own `target_include_directories` for a test failed before the check did. Then the test of the log still named
  `jumper::base`, so `base` counted as tested. Both were faults of the slice.
- Three more runs of it were cut off, because the job on Windows did not end in its 20 minutes. It plants its faults into a tree that grows
  with each module. The limit in `.github/workflows` needs to go up, or the job needs to be split. That file is not ours to change.
- One commit, b52bb29, does not compile: the test of the log lacked a header. The commit after it, 61e5667, repairs that. A search by halves
  must skip it. So 84a266b and b52bb29 are the two commits that do not compile.
- **A cancelled call lost its connection for good.** Awaiting a task is a wait too, so a cancellation can come after the pool gave the
  connection and before the statement began. The connection then counted as in use for ever, and a kept one stayed busy. A pool of one was
  dead after that. The first tests passed. A planted fault that they missed led to a test with 1,200 calls and short limits, and that test
  found it.
- **`with_timeout` let `jumper::Cancelled` out.** A task can see at the clock that its time is over before the timer of the loop has run.
  The caller then got `jumper::Cancelled` and not `jumper::DeadlineExceeded`, against the text of `async.hpp`. It was a fault of stage 1.
  The same test found it.
- The tests of the scanner of statements were written together with the code. They were not seen failing before the planted faults. For the
  other tests of stage 2 no record says which failed first, except the one for `with_timeout`, which did.

Stage 3:

- The first planted faults showed that five promises had no test that could fail. See section 5.
- A run of the planted faults gave false results, because the file of the fault before was still there. The run was repeated from nothing.
- `perf` gave no samples of a use at first. With a fixed period of the clock it did.
- **GitHub cut off `check` three times**: GCC 15 at 633c92f, GCC 14 at 3348645, and GCC 14 and Clang 21 at 7f79f21. No test failed. A Linux lane
  builds and tests the project four times, and that takes 12 to more than 20 minutes, by the machine that it gets. The limit is 20. The test
  `wrong-uses` takes 90 to 110 seconds in each of the four builds, and it only compiles. Once for each lane would be enough, and would save about
  five minutes. Those files are not ours to change.

**What the stages took.** The tokens are the size of the agent's working memory at the end of the stage. They are not a sum.

| Stage | Time | Tool calls | Working memory at its end |
|---|---|---|---|
| 1 | about 93 minutes | 184 | 224 thousand tokens |
| 2 | about 123 minutes | 188 | 166 thousand tokens |

## 7. What is not there

Functions that a public header declares, and that stay undefined because the path does not use them. A program that calls one does not link:

- base: the constructors of `TestClock` and `TestClock::advance`.
- log: `Logs::set_level` and `Logs::levels`.
- container: the writer's `default_for` and `order`.
- app: `Application::provide`, `replace`, `graph`, `conditions`, `schema` and `config`.
- json: every member of `jumper::Json`.
- http: `url_encoded`, the constructor of `Request` for a call, `Request::query`, `client_address`, `scheme`, `with_header` and `with_body`,
  `Response::header` and `Response::body`, `HttpServer::url`, `HttpClient`, `AwaitingHttpClient` and their starter.
- web: a parameter of the path that is a number, `jumper::Query<T>`, `jumper::Json` as the body of a handler, `Problem` made from a
  `jumper::Error`, the accessors of `Problem`, and its `with_title`, `with_type` and `with_error`.

- sql: a moment in time and bytes in a row and in a value.
- postgres: `SqlSession::run_script`, `try_lock` and `unlock` keep the default bodies, which refuse.
- ops: the endpoints `loggers`, `metrics`, `info` and `conditions`.

These answer with an error that says "not in the thin slice":

- In JSON: a moment in time, bytes, and writing a duration.
- In a field list: a moment in time and bytes as a text.
- In a statement and in a row: a moment in time and bytes. Every dialect but the one of PostgreSQL.
- An endpoint of `jumper-ops` other than `health`.
- A condition with `jumper::present` or `jumper::missing`.
- `--jumper-graph`, `--jumper-conditions`, `--jumper-schema`, `--jumper-config` and `--jumper-check` end the program with 2.

`server.trusted-proxies` is no setting yet, so a program that sets it does not start.

- telemetry: `Telemetry::counter`, `Telemetry::histogram`, `Counter` and `Histogram`. The slice sends no metrics.

What `jumper-telemetry` leaves out, and says so here alone:

- `tracestate` of a caller is not kept, because nothing in the slice calls another service.
- A collector that takes a part of a batch says how many spans it refused. The slice reads only the status line, so those are not counted.
- `retry-after` is not read.
- Only the server and the program make spans. `jumper-sql` makes none.

**Not measured in stage 1:** memory, CPU for each request, and requests per second. Stage 4 does that. The build with GCC 14 was not
run. The tests with a real slow network were not run: every test uses the loopback address.

## 8. The numbers of stage 4

These figures are a first look. The full run on a quiet PC comes later.

### The quick run

`python bench/measure.py --services jumpercable axum userver --repeats 8 --no-build`, on 2026-12-31, with the images of 7f79f21. The libraries and the
service did not change after that commit. The limits are 1 CPU, 128 MiB and a pool of 10 connections. The load is 1,000 requests per second for 2 s of
warming up and 4 s of measuring. The three services took turns, and each had 8 rounds. The tests of `bench/` ran first, and all three services
passed them. The processor has 6 cores with 12 threads. The service, the database and the load had cores of their own. Other programs and
containers used about 1 core.

Each cell has the median and, in brackets, the lowest and the highest round. The ratio is that of the medians, and in brackets the lowest and
the highest of one round.

| | Axum | The slice, as signed | Ratio to Axum | userver | Ratio to Axum |
|---|---|---|---|---|---|
| `memory_peak`, MiB | 9.1 (8.3 to 10.5) | 20.1 (17.5 to 20.9) | **2.21** (1.86 to 2.42) | 41.3 (36.2 to 48.7) | 4.54 (3.97 to 5.24) |
| `memory_pss`, MiB | 13.0 (12.6 to 13.5) | 23.7 (22.1 to 23.9) | **1.82** (1.70 to 1.89) | 63.7 (60.6 to 65.9) | 4.89 (4.66 to 5.05) |
| CPU for each request, µs | 373 (362 to 424) | 503 (428 to 576) | **1.35** (1.15 to 1.56) | 531 (460 to 553) | 1.43 (1.25 to 1.53) |
| Latency, median, ms | 0.93 (0.91 to 1.04) | 1.18 (0.99 to 1.42) | 1.27 (1.06 to 1.53) | 1.09 (0.95 to 1.11) | 1.17 (1.02 to 1.22) |
| Latency, 99th percentile, ms | 21.3 (19.2 to 51.2) | 24.1 (21.5 to 28.4) | 1.13 (0.44 to 1.22) | 21.8 (19.7 to 30.4) | 1.02 (0.59 to 1.20) |
| 99th percentile of the warm-up, ms | 94 (82 to 119) | 169 (139 to 208) | 1.81 (1.32 to 2.32) | 304 (203 to 373) | 3.25 (2.26 to 4.11) |
| Refused or failed requests | 0 of 31,999 | 0 of 32,000 | | 0 of 31,998 | |
| First answer, ms, with about 173 ms of Docker | 188 (157 to 229) | 199 (170 to 225) | 1.06 (0.88 to 1.37) | 402 (307 to 489) | 2.14 (1.68 to 2.88) |
| Memory before the load, MiB | 3.0 (2.7 to 3.2) | 3.0 (2.7 to 3.6) | 1.01 (0.89 to 1.20) | 23.9 (23.4 to 24.2) | 8.06 (7.38 to 8.69) |
| Image, packed, MB | 13.8 | 11.5 | 0.83 | 41.7 | 3.02 |
| Image, unpacked, MB | 36.6 | 30.9 | 0.84 | 108.7 | 2.97 |

### The same on 2026-12-30

Two series ran the day before with other programs beside them. No table mixes the days.

| 2026-12-30, 11 rounds, other programs used about 2 cores and more | Axum | The slice, as signed | Ratio to Axum |
|---|---|---|---|
| `memory_peak`, MiB | 10.6 (9.7 to 25.2) | 23.0 (19.4 to 35.7) | 2.16 (1.42 to 2.75) |
| `memory_pss`, MiB | 13.7 (13.0 to 21.8) | 25.6 (23.4 to 33.1) | 1.88 (1.41 to 2.15) |
| CPU for each request, µs | 425 (369 to 737) | 592 (515 to 918) | 1.39 (0.91 to 2.06) |
| Latency, 99th percentile, ms | 23.7 (21.2 to 279) | 34.1 (26.3 to 1,244) | 1.44 (0.18 to 52) |
| Requests with 503 in the measured part | 0 of 44,000 | 673 of 44,000, all in one round | |
| Requests with 503 in the warm-up | 0 | 346, all in one round | |

- userver had a peak of 47.7 MiB (36.1 to 128.1), a share of 67.2 MiB (60.7 to 113.0) and 578 µs (485 to 767) in these rounds.
- In the round with 503 a request cost 912 µs, because the processor was slowed by the other work. The service then needs more than its one CPU
  has. 200 threads and 100 places in the queue were full, and the rest got 503. Axum has no such limit. Its requests waited longer.
- The memory of all three services grows when requests wait. So a memory figure without the latency beside it says little.

### The setting with 20 plain threads and a queue of 1000

This is a variant, and not the default. It shows what a repair of row 21 could bring. The default stays the measure for STOP-1.

An image with two lines makes it: `FROM jumper-bench/jumpercable`, and `ENV JUMPER_ASYNC_PLAIN_THREADS=20 JUMPER_ASYNC_PLAIN_QUEUE=1000`. A copy of
`bench/` outside the repository has a row for it. It passes the tests of `bench/` there. This table comes from another session of 2026-12-31. The
five programs took turns in 8 rounds: the default, the variant, the two experiments below, and Axum. A script outside the repository used the classes
of `measure.py`. It waited before each service until the PC was less than 40 percent busy, and it never looked at a result for that.

| | Axum | The slice, as signed | Ratio to Axum | The variant | Ratio to Axum |
|---|---|---|---|---|---|
| `memory_peak`, MiB | 8.9 (7.7 to 12.8) | 20.0 (17.5 to 23.5) | **2.24** (1.54 to 2.91) | 9.8 (8.9 to 11.2) | 1.10 (0.87 to 1.33) |
| `memory_pss`, MiB | 13.0 (12.1 to 15.2) | 23.4 (21.7 to 25.9) | **1.80** (1.51 to 2.07) | 16.4 (15.6 to 17.3) | 1.26 (1.14 to 1.37) |
| CPU for each request, µs | 355 (294 to 380) | 526 (483 to 582) | **1.49** (1.37 to 1.78) | 502 (470 to 559) | 1.41 (1.34 to 1.60) |
| Latency, median, ms | 0.90 (0.74 to 0.95) | 1.22 (1.12 to 1.45) | 1.36 (1.26 to 1.71) | 1.17 (1.10 to 1.37) | 1.31 (1.25 to 1.48) |
| Latency, 99th percentile, ms | 21.2 (19.8 to 22.0) | 27.6 (25.6 to 45.7) | 1.30 (1.20 to 2.31) | 26.8 (23.7 to 32.4) | 1.26 (1.09 to 1.60) |
| 99th percentile of the warm-up, ms | 95 (69 to 184) | 160 (134 to 219) | 1.69 (0.84 to 2.57) | 136 (121 to 192) | 1.43 (1.00 to 2.44) |
| Refused or failed requests | 0 of 32,000 | 0 of 32,000 | | 0 of 32,000 | |
| First answer, ms | 182 (152 to 205) | 207 (181 to 307) | 1.13 (0.91 to 1.74) | 182 (171 to 209) | 1.00 (0.89 to 1.17) |

The image of the variant has the size of the default. A series of the variant beside Axum on 2026-12-30 is no use for a ratio: the PC was so busy that
Axum itself had a median latency of 19.9 ms. The variant refused none of its 31,996 requests there.

### Two experiments on the CPU

Each is a copy of the sources outside the repository, and each passes the tests of `bench/`. They ran in the same 8 rounds as the table above, so
the CPU of the default is 526 µs and that of Axum 355 µs.

| | CPU for each request, µs | Ratio to Axum | Against the default, in the same round | Median latency, ms |
|---|---|---|---|---|
| A. The plain thread talks to PostgreSQL itself | 441 (400 to 459) | 1.24 (1.14 to 1.46) | 17 percent less (8 to 31) | 1.11 (1.02 to 1.17) |
| B. The return to the pool keeps the prepared statements | 440 (420 to 457) | 1.24 (1.11 to 1.54) | 16 percent less (10 to 26) | 0.99 (0.92 to 1.27) |

- Both used less CPU than the default in each of the 8 rounds, and in each of 5 rounds on 2026-12-30.
- Neither changes the memory. Their peaks are 18.0 and 20.7 MiB, against 20.0 MiB.
- Both together were **not measured**.
- B refused 206 requests in the warm-up of one round. It has the 200 threads of the default. A refused 109 in one round on 2026-12-30.

**A. The plain thread talks to PostgreSQL itself.** The copy runs the coroutine of the driver on the plain thread. Where the driver waits for its
socket, the thread waits in `poll`. That saves two changes of thread for each statement. An awaiting handler still uses the loop.

- What has to change: `driver.hpp`, "It calls every function of one session on one event loop, the destructor too". It would say that the functions of one
  session never run at the same moment, and that they may run on the thread of the caller. The sentence "No function of a driver holds the
  event loop" and the one about `jumper::Completion` need a form for a wait without a loop. D-72 has the same rule.
- What the copy leaves out: a statement with a time limit still goes by the loop, and nothing ends a statement of a plain thread early when
  its request is cancelled. `give_up` would have to come from another thread. So a complete form gives up a part of the gain. How much is **not
  measured**.

**B. The return to the pool keeps the prepared statements** (row 12). The copy sends the parts of `discard all` as one text, without `deallocate all` and
`discard plans`: `close all`, `set session authorization default`, `reset all`, `unlisten *`, `pg_advisory_unlock_all()`, `discard temp` and
`discard sequences`.

- What has to change: `postgres.hpp`, "A session is put back with `discard all`", and in `driver.hpp` at `reset` the words "PostgreSQL forgets the
  plans of the session".
- What it costs: a statement that a user prepared with SQL of his own stays in the session. The names of the driver begin with `jumper_`.
- It is the smaller change of the two. Every service gains from it that keeps a connection for a transaction.
