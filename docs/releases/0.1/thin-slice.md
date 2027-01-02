# The thin slice: a log for the decision in step 6

Issue #5. One agent builds one path through every tier, with the signed public headers as they stand. This file holds what was found, one
fact in each sentence. A sentence with **not measured** says that nobody took the figure.

| Stage | Holds | State |
|---|---|---|
| 1. The skeleton | Base, settings, container, application, log, async, the server, routes with JSON, `/health/live`, a clean stop | Done on 2026-12-30 |
| 2. The database | The pool, the driver, a read, an insert, a transaction, the readiness probe | Done on 2026-12-30 |
| 3. The token, the traces, the image | The acceptance tests of `bench/`, and the planted faults | Done on 2026-12-30 |
| 4. The numbers | A quick run against `axum` and `userver`, one other setting, two experiments | Done on 2026-12-31 |
| The full run | `measure.py --full` on a quiet PC, userver with three batch delays, and a pause of the database, section 8 | Done on 2027-01-02 |
| The first review | The repairs of what three reviewers found, section 9 | Done on 2027-01-01 |
| The second review | The repairs of what it found in the first ones, section 9 | Done on 2027-01-01 |

## For the decision in step 6

The full run of 2027-01-02 on a quiet PC counts (section 8, "The full run"). The earlier figures come from a busier PC of another kind. The
owner decided on the same day: D-84.

| Rule | The full run, as a ratio to Axum | The earlier first look | Under the rule |
|---|---|---|---|
| STOP-1, `memory_peak`, limit 1.5 | **1.34**. Single rounds 0.79 to 3.76, and 2 of 10 over the limit | 2.21 in the quick run. 1.68 to 2.24 in five sessions | Under the limit, and not in each round |
| STOP-1, `memory_pss`, limit 1.5 | **1.39**. Single rounds 1.12 to 2.43, and 1 of 10 over the limit | 1.82 in the quick run. 1.56 to 1.88 in five sessions | Under the limit, and not in each round |
| STOP-1, CPU for each request, limit 1.5 | **1.40**. Single rounds 1.36 to 1.55, and 1 of 10 over the limit | 1.35 in the quick run. 1.35 to 1.49 in four sessions | Under the limit, and not in each round |
| STOP-2, footprint | userver has 3.85 times the peak of Axum, 4.73 times the share and 1.54 times the CPU | 4.5, 4.9 and 1.43 times | userver does not match the slice in memory. It uses 10 percent more CPU than the slice |
| STOP-2, agents build on it equally well | **Not measured** | **Not measured** | Open |

- **By the medians of the full run, STOP-1 does not strike.** In the first look both memory figures were over the limit.
- **One of the ten runs of the slice refused 1,397 of its 60,000 requests with 503.** No run of Axum or userver failed a request. The script
  counts a failed request as a problem, so the full run ended with code 1. A pause of the database gives refusals of the same kind at will:
  section 8, "When the database stops for a moment". What held up that run is not known.
- What refuses is the signed default of 200 plain threads and 100 places (row 21). By the first look it also moves the memory. Each thread
  that a burst makes costs about 100 kB of the peak and 72 kB of the share, and stays. The end of section 8 shows where that goes.
- A variant with 20 plain threads and a queue of 1000 had 1.10 times the peak and 1.26 times the share of Axum in the first look. It lost no
  request in a pause of 500 ms, where the default refused about 235 of 12,000, and 20, 0 and 10 in a pause of 1,000 ms, where the default
  refused about 730. It is not the default, and no figure of it stands for the default. It did not take part in the full run.
- Two changes would each save about 16 percent of the CPU: rows 12 and 27. Together they were not measured.
- The design held. No public header was changed in four stages. The slice went around a header in three places (rows 2, 3 and 4).
- The figures of the first look belong to the images before the first review. The review found 17 faults in the behaviour, and our tests had
  found none of them (section 9). They are repaired, and those repairs moved no figure. On a quieter PC the repaired service had 1.74 times
  the peak, 1.61 times the share and 1.34 times the CPU of Axum (end of section 8).
- A second review found more, in the repairs too. The full run measured the slice with all repairs, at 370001a.
- **25 requests with a name of 1 MB, sent at once and without a token, ended the process that the full run measured, in its container of 128 MiB.**
  Issue #24 repaired that after the full run. Many small bodies with full lists still end it. "The limits of issue #24" in section 9 has
  the figures.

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

- `sql.hpp`, `driver.hpp`, `postgres.hpp` and `ops.hpp` kept their signed text. A pool, a driver on libpq and the health endpoints fit under
  them.
- The contract between the pool and a driver (D-72) works. The pool never reads the state of a transaction from a text, and it knew it after each
  statement of the tests.
- `give_up` on a connection of its own works with libpq 17 without blocking a loop. 20 statements were given up in a row on one connection,
  and none of the cancel requests hit a later statement.
- The transaction of the reference service is `begin`, four statements and `commit` on a kept connection (D-71). Six writers on one fruit,
  five rounds, gave 30 answers with 200 and one of the six lists each time.
- A failed insert leaves the old prices, because the kept connection goes back without a `commit` and the pool sends `rollback`.
- While the database is paused, readiness answers 503 after 0.80 s, and liveness answers at once. When the database goes on, the next probe
  is 200.
- The values travel beside the text (D-68). Seven texts that try to be SQL came back as they went in.
- On Linux, `bench/tests/acceptance.py --public-only` passes with 34 checks, and `--database-down` with 2. The 15 checks for `PUT` pass with
  the token left out. A script that is not in the repository ran them. The checks of the token and the traces wait for stage 3.

### What held in stage 3

- `telemetry.hpp` kept its signed text. The spans, the sampler, the batches and the last send fit under it.
- A span is a context (D-75). So `Span::current()` finds it on whichever thread the work goes on, also in `jumper::blocking`.
- The stop order of D-43 gives the last send its place by itself. The exporter belongs to the phase `infrastructure`, so it stops after the
  server and the pool, and the spans of requests that the stop cancelled still leave.
- `jumper::Middleware` carries a login. It sees the name of the route before anybody reads the body, so 401 comes before 400.
- `jumper-web` and `jumper-http` know nothing of `jumper-telemetry`. The server has a small inner list of observers, and telemetry is one.
- `jumper::from_json` reads the claims of a token. A struct that lacks a member skips it, and a number in a text is no number.

### What held in stage 4

- The three services pass the tests of `bench/` in the run that was measured, and none refused a request at 1,000 per second on a PC with little
  other work. In the full run, one run of ten did (section 8).
- The image is 0.83 times that of Axum, and the memory before the load is the same.
- The start is as fast as that of Axum: 199 ms against 188 ms, and about 173 ms of both are Docker.
- The contract between the pool and a driver holds when the driver runs on another thread. The copy of experiment A needed no change in the
  driver, except in its wait for the socket.

## 2. Where a header was wrong or too narrow

All findings of the four stages and of the first review in one list, the most serious first. No header was changed. Each row says what the
slice does in its place. The number of a row is the one that it got when it was found, because the text and the messages of the commits use
it. Stage 4 measured the rows 12 and 21, and added row 27. The review added the rows 28 to 31.

- Rows 21, 12 and 27 cost memory and CPU, and STOP-1 is about both.
- Row 1 makes a user write three structs more.
- Rows 14, 15, 23 and 28 leave a promise of a header open, or a limit.
- Rows 2, 3 and 4 are the only places where the slice went around a header.
- Rows 13, 16, 19, 18, 29, 8, 26, 7, 30, 31, 9, 10 and 11 ask for a sentence or a small addition.
- Rows 22, 24, 20, 17, 25, 5 and 6 need no change of a header.

| Row | Stage | Header | What was needed | Smallest change | What the slice does |
|---|---|---|---|---|---|
| 21 | 3 | `async.hpp`, `jumper.async.plain.threads`, 200, and D-30 | STOP-1 allows 1.5 times the memory of Axum. A burst of requests makes up to 200 plain threads, and they stay. The service was at 2.2 times the peak and 1.8 times the share in the first look, and at 1.34 and 1.39 in the full run. See section 8 | A default that follows the CPU limit, with a longer queue. For example 20 threads for each CPU, 200 at most, and a queue of 1000. The header calls its numbers a proposal until the first measurements. The owner decides | The default of the header |
| 12 | 2 | `postgres.hpp`, "What the driver does for the pool", and `driver.hpp`, `reset` | The reference service prepares each statement once for each connection. A session goes back with `discard all`, and PostgreSQL then forgets every prepared statement. So after each kept connection the next requests prepare again | In `postgres.hpp`: the parts of `discard all` without `deallocate all` and `discard plans`, sent as one text. In `driver.hpp`: "a driver may keep what it has prepared" | `discard all`, as the header says. It costs a `PUT` about 1.5 ms and the read after it about 0.5 ms. It also costs 16 percent of the CPU of the whole load. See "What preparing again costs" and experiment B in section 8 |
| 27 | 4 | `driver.hpp`, "It calls every function of one session on one event loop", and D-72 | A plain thread that sends a statement wakes a loop, and the loop wakes the thread. That costs 17 percent of the CPU | "The functions of one session never run at the same moment. They may run on the thread of the caller", and a form of the wait that needs no loop | The loop does it, as the header says. See experiment A in section 8 |
| 1 | 1 | `json.hpp`, "What is written" | A field that is null, or a text or a list that is empty, is left out of the answer. The reference service asks for that (`bench/README.md`, section 1). The writer always writes `null`, `""` and `[]` | A mark `omit_empty` for a field in `describe.hpp`, and a line about it in `json.hpp` | The service has a struct for each of the four forms of a fruit. See "What the missing mark costs" |
| 14 | 2 | `container.hpp`, `StarterRegistry` | `sql.hpp`, `ops.hpp` and `postgres.hpp` promise that `--jumper-check` finds JUMPER-SQL-0016 and JUMPER-OPS-0001 without building a component. A starter can list components and settings, and no check | A line `starter.check(function)` that gets the settings and gives faults | The faults come at the start, from a start function, below a fault JUMPER-APP-0002 |
| 15 | 2 | `sql.hpp` and `driver.hpp` | No limit for the size of an answer. A driver reads an answer whole, so one statement can take the memory of the process | A setting, and a line in `driver.hpp` that the driver keeps to it. A second sentence about one huge row, which libpq hands over whole | A fixed limit of 64 MB in the driver, as `statement_refused`. The connection is then closed. The driver counts after every 16 rows. An answer of 500 MB took the process to 131 MB with rows of 2 MB, to 70 MB with rows of 10 kB and to 120 MB with rows of 20 bytes. A row costs 24 bytes of the limit itself, so rows without a column end too, after 2.8 million. While the list of the rows grows, it can take three times that for a moment, and the limit does not count it. **One row has no limit** |
| 23 | 3 | `telemetry.hpp`, `otel.bsp.max.queue.size` | The queue counts spans. A span may hold 128 texts of 1024 bytes, so 2,048 spans can take 256 MB, in a container of 128 MB | A sentence: "and no more than 8 MB of texts. What is over that is dropped as `queue_full`" | Exactly that |
| 28 | Review | `json.hpp`, `JsonLimits` | No limit for the number of values in a list. A list of `{}` for a field is the worst that we measured: 40 bodies of 1 MB at the same moment took the process to 336 MB, and the bodies are 40 MB of that | `JsonLimits::values`, and a setting beside `server.max-json-nesting` | **Nothing for a list that a field has.** Each of its values keeps 20 bytes, and each `{}` in it also the size of its struct, for 3 bytes of text. A rule `size` for the list does not help, because the rules come after the reading. Without a list the reader needs at most the size of the text once more. Issue #24 added the limit, as `JsonLimits::list_items` (D-87). What no field has is checked and not kept, a member that comes again replaces the one before, and a list stops after 100 wrong items |
| 2 | 1 | `config.hpp`, class `Config` | The container and the application read values through a `Config` that they get. Its state is private, and no friend and no function "for the library" reaches it, as `EventLoops::state()` does | A function `state()` "for the library" | An explicit template instantiation that names the private member. C++ allows it, and it is a trick |
| 3 | 1 | `app.hpp`, `detail::run` and `Application` | `run` gets a list whose length is known at run time. The constructor of `Application` that takes such a list is private, and `run` is no friend | `friend int detail::run(...)` in `Application` | The same trick |
| 4 | 1 | `async.hpp`, class `TaskScope` | A connection must live on the loop of its socket. `start` picks the loop itself, and the state of a scope is private | A function `state()` "for the library", as `EventLoops` has | The same trick |
| 13 | 2 | `driver.hpp` | It does not say who prepares, for how long, and what happens when the server has lost a plan | "A driver may prepare a text on its first use and keep it for the session. The caller never notices: when the database says that the plan is gone, and no transaction is open, the driver prepares again and sends the statement once more" | Exactly that. 256 texts for each connection, and more go out unprepared |
| 16 | 2 | `driver.hpp`, `SqlFailure`, `SqlColumn`, `SqlAddress`; `sql.hpp`, `SqlValue` | The header tells the author of a driver to fill these by the names of the fields. GCC warns then about each text that is left out (`-Wmissing-field-initializers`), and our own build stops there | `std::string said{};` for each text | A function that fills them |
| 22 | 3 | `telemetry.hpp`, spans of our own, and D-82 | A statement of the database is a span of the kind CLIENT. `Telemetry::span` makes only INTERNAL, and no call gives another kind | None in the header. `jumper-sql` makes the span itself, as D-82 plans for later | The service wraps each statement. Its span has `db.system.name` and `db.query.text`, and the kind INTERNAL |
| 19 | 2 | `web.hpp`, `routes(starter, ...)` | `ops.hpp` says that an endpoint which the settings do not name has no route. `routes` takes no condition, and its function gets no settings | `routes(...)` gives the row back, so that `.when(...)` fits | Only `health` is built, and a list without it stops the start |
| 18 | 2 | `ops.hpp`, `HealthCheck` and `Health::down` | One says that the log gets a line "with its name and the code". The sentence of the other says that the log gets the exception | One of the two | The line has the name, the code and the text of the exception |
| 29 | Review | `json.hpp`, rule 4 | An absent member and a member that is `null` read the same, and `jumper::Json` says that too. A token with `"crit": null` must be refused, and one without `crit` is good | A way to ask whether a member was there | The token check looks for the name and `null` in the text. A name with an escape, such as `"\u0063rit"`, still passes |
| 8 | 1 | `json.hpp`, `JsonLimits::nesting` | A struct that holds itself costs thread stack for each level. A setting far above 1000 can end the process | One sentence at `server.max-json-nesting`: how far it is tested | Tested to 1000 levels on a stack of 1 MB, in a debug build on Windows |
| 26 | 3 | `bench/measure.py`, line 65, and `bench/README.md` | `measure.py` gives Docker one folder and expects the `Dockerfile` in it. This service is built from `libs/` and `cmake/`, which stand outside of `bench/jumpercable/` | A key `dockerfile` in `services.json`, so that the folder and the file can differ | `Dockerfile` and `.dockerignore` stand at the top of the repository, and the row says `"folder": ".."` |
| 7 | 1 | `json.hpp`, rule 4 | The header does not say what `null` as an item of a list is | One sentence | It is `wrong_kind` |
| 30 | Review | `http.hpp`, `Response`, the status 304 | The header says that a 304 has no body. It does not say what `content-length` is then. RFC 9110, section 8.6, allows only the length that the answer with 200 would have | One sentence: the server sends no `content-length` with a 304 | It sends the length of the body that the handler set, and 0 when it set none. Without the body that 0 is wrong, because the answer with 200 would have a length |
| 31 | Review | `json.hpp`, rule 5 | "Any number that fits" does not say what a number too small for a `double` is, such as `1e-400` | One sentence: it is 0, or it is refused | It is refused, with 400. Axum and userver read it as 0 |
| 9 | 1 | `http.hpp`, S3 | It does not say what `transfer-encoding: chunked, chunked` is | One sentence | 400 |
| 10 | 1 | `http.hpp`, S2 | It does not say what an empty `host` is | One sentence | 400 |
| 11 | 1 | `http.hpp`, L4 | It does not say if the one empty line before a request starts the time for its header lines | One sentence | It does not, so the idle time still counts |
| 24 | 3 | `telemetry.hpp`, `Telemetry::dropped_spans` | After the last send nobody can ask any more, because components are destroyed inside `stop()` | None. The log line of the stop has the counts | A test reads the number in the destructor of a component |
| 20 | 2 | `async.hpp`, `plain_handler` | A health check runs at once or not at all, and never waits in the queue | None. It is work for the library alone | A flag in the inner context, which the pool reads |
| 17 | 2 | `postgres.hpp`, `sslmode` | The default is `prefer`. The slice has no TLS | None. The full build needs OpenSSL in libpq | The address must say `sslmode=disable`. Every other value, and silence, stop the start |
| 25 | 3 | `telemetry.hpp`, `otel.metrics.exporter` | The default is `otlp`. The slice sends no metrics | None. It is work that waits | The setting must say `none`. Every other value, and silence, stop the start |
| 5 | 1 | `web.hpp`, an empty `std::optional` | The reference service gives 404 without a body. The header always gives a problem document | None. It is Spring's own difference, and the header is clear | The handler returns `jumper::Response{404}` |
| 6 | 1 | `ops.hpp`, the paths of the probes | The reference service has `/health/live` and `/health/ready`. The header has fixed paths below `/actuator` | None. `bench/services.json` can hand other paths to the tests | In stage 1 a route of the program asks `jumper::Availability` |

**Where the memory and the CPU go** (rows 21, 12 and 27). Section 8 has the figures. A first look in stage 3 stood here. It said that the
number of arenas of `malloc` does not matter, and that the rows of 200 requests at the same moment fill the memory. The first half was wrong,
and stage 4 shows what does. The first look also found:

- `perf` shows most of the CPU time in the kernel, and there in waking threads. `strace -c` counted more calls of `futex` than of any other
  system call.
- A sampler that takes no trace did not change the CPU visibly, so the traces cost little.
- The event loops follow the CPU limit: one for one CPU. The plain pool does not, because D-30 and the header fix 200.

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

With `synchronous_commit` on, the `PUT` of the slice took 20.8 ms. The copy was not measured that way. Section 8 has the cost in CPU.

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
| Own reader of HTTP/1.1, 352 lines | ours | S1 to S7 are exact refusals. With a library, a second pass over the same bytes would still have to check most of them | llhttp, picohttpparser |
| Own reader and writer of JSON, 577 lines | ours | It walks the field list at run time, and it names each field that failed. A parser would give a tree, and a second walk would do that work | Glaze, yyjson, simdjson |
| libpq 17.12, built from its source | PostgreSQL | The task names libpq. The source gives the same version on Linux and Windows, and nothing is installed. 17 has a cancel request that does not block and rows in chunks | The libpq of the system: another version on each machine, and none on Windows. libpqxx: it blocks, and it has a pool idea of its own. An own reader of the protocol: smaller, and all of its care would be ours |
| Own writer of OTLP, 125 lines | ours | One message of Protobuf with 20 fields, and nothing is read back. A test reads it with a reader of its own, and the collector of `bench/` takes it | opentelemetry-cpp: it brings Protobuf, Abseil and curl with it. protobuf, nanopb: a code generator for one message |
| Own sender of a batch, on Asio | ours | One `POST` for a batch, and of the answer only its first line. `HttpClient` is not in the slice | libcurl |
| OpenSSL 3.5.10, the package `3.5.10-1~deb13u1` of Debian | Apache 2.0 | For the token check in `bench/jumpercable/` alone. No library of ours links it. The image takes the one of its base, which is there already, with its licence | A build from the source, as for libpq: it needs Perl, and it would be the largest part of the build |

libpq has a build of its own for each system. The slice does not run it. CMake compiles the C files that the client needs, with four small
headers of ours, 103 lines, in place of what `configure` writes. It has no TLS, no Kerberos and no LDAP. Before a version change, the list
of the files and the values must be checked again.

Each archive is pinned to its version and its SHA-256 in `cmake/JumperDependencies.cmake`. `NOTICE` names all three. An image must carry the
text of the MIT licence: the image of stage 3 has it, with the others, in `/usr/share/doc/fruits`.

Ten files of PostgreSQL that the build compiles have terms of their own, and its `COPYRIGHT` leaves them out. The review found that.
`NOTICE` names them now, two of them for Windows alone, and the image has the text of each in `postgresql-parts.txt`. The build of the image
fails when one is missing. Every file of Asio and libyaml that the build compiles has the licence of its archive. The base of the image has
the licence of OpenSSL, in `/usr/share/doc/libssl3t64` and `/usr/share/common-licenses`.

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
| What the repairs after the first review added to seven modules | 125 | 444 | 0 |
| What the repairs after the second review added to seven modules | 29 | 218 | 0 |

The reference service has 649 lines in C++, with the token and the traces. 223 of them are the token check, 12 of those since the review. The
rivals have 439 in Rust and 503 in C++, and each takes its token check from a library.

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

24 faults were planted in the reader, the server and the router, one at a time, on GCC 15. The tests caught 23. They missed a refusal that
closes the connection at once. A new check in `http-server-test` now catches that one too.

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
| GitHub, Linux and Windows | The workflow `check the check` | Passed at 041e5e2, both. The job on Windows took 18 minutes, and its limit was 20 then |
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
| GitHub | The workflows `check` and `check the check` | `check` did not end in its time. At 7f79f21 GCC 15 and Visual Studio 2026 passed. GCC 14 and Clang 21 passed the debug build, the release build and the address sanitizer. With the thread sanitizer every test up to `wrong-uses` passed, and there the limit, 20 minutes then, cut both off. See section 6 |

On Windows the build finds no OpenSSL, and nothing was installed. The service builds there without its token check and refuses to start. The test
of the run expects that. The token check itself was not tested on Windows by hand. The lane of Clang has no headers of OpenSSL either.

60 faults were planted in the telemetry, the parts of base, http and web that it touches, and the token check, one at a time, on GCC 15. The
tests caught 44 when each ran first. For 11 of the others new tests were written or old ones made sharper, and now they are caught. Among
them: a batch without a time limit, a refused batch that is sent again, an answer that never ends, and a key that is no plain RSA key. One
fault did not compile and one could change nothing, and both were written again. The last three were in code that did nothing, and that code
is gone. Two more faults for the stop came after that, and the tests caught both.

What a collector does in the tests: it takes everything, it answers 503 and then closes and then takes the batch, it never answers, it
answers late, it is gone, its name is unknown, it sends nonsense in 12 forms, among them an answer without an end. In each case the requests
are answered with 200, and no span and no request of the tests waits for the collector.

### After the first review

| Where | What ran | Result |
|---|---|---|
| Linux, GCC 15 | `scripts/lane.sh gcc-15 bash scripts/check.sh fast` | Passed at 640a3f2. 22 of 23 tests passed, and the database test was skipped. It took 257 s |
| Windows, Visual Studio 2026 | `bash scripts/check.sh fast` | Passed at 1884996. 21 of 22 tests passed, and the database test was skipped. It took 212 s |
| Linux, GCC 15, thread sanitizer | The tests of async, config, app, json, http, web, sql, postgres, ops, telemetry and the token, and the database test | Clean. After the last repair, at 16225b3, the tests of eight modules and the database test ran again with both sanitizers, and they are clean |
| Linux, Clang 21, thread sanitizer | Every test but the database test | Clean at 16225b3, 21 tests. The first run failed twice. Section 9 says why |
| Linux, GCC 15, address and undefined behaviour sanitizers | The same as with GCC and the thread sanitizer | One report, in a test. It replaced two of the three forms of `new` that the library uses. That is repaired at 640a3f2, and the test ran again. The rest is clean |
| A real PostgreSQL 17 | The database test, with both sanitizers | Passed, 13 of 13 cases |
| The image, under 1 CPU and 128 MiB, read-only | `python bench/measure.py --services jumpercable --tests-only` | `acceptance.py` passes with 71 checks, and `--database-down` with 2 |
| The reader of JSON, before and after | 300,000 damaged texts, each read into two types | The same results |
| GitHub | The workflows `check` and `check the check` | The pull request shows them |

### After the second review

| Where | What ran | Result |
|---|---|---|
| Windows, Visual Studio 2026 | `bash scripts/check.sh fast` | Passed at cf4fc96. 21 of 22 tests passed, and the database test was skipped. It took 386 s, beside a job in a container |
| Linux, GCC 15 | `scripts/lane.sh gcc-15 bash scripts/check.sh fast` | Passed at cf4fc96. 22 of 23 tests passed, and the database test was skipped |
| Linux, GCC 15, thread sanitizer, and address and undefined behaviour sanitizers | The 12 test programs of base, config, app, json, http, web, sql, postgres, telemetry and ops | Clean with each |
| Linux, Clang 21, thread sanitizer | Every test but the database test | Clean, 21 tests. The two cases that replace `new` are left out there, and now a third one of the exporter |
| A real PostgreSQL 17 | The database test, with both sanitizers of GCC | Passed, 13 of 13 cases |
| The reader of JSON, before and after | 300,000 damaged texts, and 300,000 that were built from members in any order and number, each read into two types and with two limits for the nesting | The same results |
| The image, under 1 CPU and 128 MiB, read-only | `python bench/measure.py --services jumpercable --tests-only` | `acceptance.py` passes with 71 checks, and `--database-down` with 2 |
| The same image | 40 bodies of 1 MB at once, of 14 kinds | Section 9. Five kinds with a long text ended it |
| GitHub | The workflows `check` and `check the check` | The pull request shows them |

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
- One commit, 84a266b, holds sources of `jumper-web` that do not compile. The commit after it repairs them. A search by halves through the
  history must skip it.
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
  with each module. That file is not ours to change. The limits have gone up since: 40 minutes for Linux and for Windows in `check`, 30 and 45
  in `check the check`, and 5 for the small jobs.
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
  builds and tests the project four times, and that takes 12 to more than 20 minutes, by the machine that it gets. The limit was 20, and it is
  40 now. The test `wrong-uses` takes 90 to 110 seconds in each of the four builds, and it only compiles. Once for each lane would be enough,
  and would save about five minutes. Those files are not ours to change.

**What the stages took.** The tokens are the size of the agent's working memory at the end of the stage. They are not a sum.

| Stage | Time | Tool calls | Working memory at its end |
|---|---|---|---|
| 1 | about 93 minutes | 184 | 224 thousand tokens |
| 2 | about 123 minutes | 188 | 166 thousand tokens |
| 3 | about 264 minutes | 324 | 316 thousand tokens |
| 4 | about 170 minutes, without the break between the two days | about 145 | about 270 thousand tokens |
| The first review, the repairs alone | about 190 minutes, with the checks | about 200 | **not measured** |
| The second review, the repairs alone | about 90 minutes, without the wait for GitHub | about 80 | **not measured** |

Stage 4:

- **A script of the agent ran wild.** A line that was left over in a command started a second Python, which wrote errors without an end and
  used a processor core. The first series of 2026-12-31 ran beside it. That series counts for nothing, and it was run again. In it the PC was
  more than 75 percent busy. The default refused requests in the measured part of 3 of its 8 rounds, and in the warm-up of 2.
- One series of 2026-12-30 broke off in its third service, because the container of userver was gone in the middle of the load. The cause is
  **not known**. It counts for nothing.
- A series with a busy PC says little. One round of the same image, at the same rate, cost from 316 to 918 µs for each request on 2026-12-30.
- The first look of stage 3 named the wrong cause for the memory. A count of the threads and a look at each mapping would have shown it at once.
- The first build of each experiment passed the tests of `bench/`.

GitHub ran `check` and `check the check` green at 27cdd73, ba490ee, 76f6fa8 and 4593774. The pull request shows the commits after that.

## 7. What is not there

Functions that a public header declares, and that stay undefined because the path does not use them. A program that calls one does not link:

- base: the constructors of `TestClock` and `TestClock::advance`.
- log: `Logs::set_level` and `Logs::levels`.
- container: the writer's `default_for` and `order`.
- app: `Application::provide`, `replace`, `graph`, `conditions`, `schema` and `config`.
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

The full run comes first. The rest of this section is the first look, from another PC and before the full run. All of its tables but the
last belong to the images before the repairs of section 9. No absolute figure of the one PC may stand beside one of the other.

### The full run

`python bench/measure.py --full` on 2027-01-02, at 370001a, with no changed file. A laptop with an Intel i7-8550U, 4 cores and 8 threads,
Linux with Docker 29.10 and no virtual machine, on mains power. Each of the three groups had its own cores. Ten rounds, and in each run 60 s
without traffic, 15 s of warm-up and 60 s of load. The desktop and one small network test ran beside it. The processor did not slow itself
down for its heat: the counter of the kernel stood still. The ratio is the one of the medians. Behind it stand the lowest and the highest
ratio of a single round.

| | Axum | The slice, as signed | Ratio to Axum | userver | Ratio to Axum |
|---|---|---|---|---|---|
| `memory_peak`, MiB | 7.4 (7.2 to 7.6) | 9.9 (5.7 to 27.6) | **1.34** (0.79 to 3.76) | 28.5 (28.3 to 28.8) | 3.85 (3.74 to 3.93) |
| `memory_pss`, MiB | 11.5 (11.4 to 11.8) | 16.0 (12.9 to 28.0) | **1.39** (1.12 to 2.43) | 54.5 (54.3 to 54.7) | 4.73 (4.63 to 4.78) |
| CPU for each request, µs | 116 (109 to 120) | 162 (159 to 168) | **1.40** (1.36 to 1.55) | 178 (177 to 180) | 1.54 (1.50 to 1.64) |
| Latency, median, ms | 0.41 (0.40 to 0.42) | 0.52 (0.51 to 0.52) | 1.27 (1.25 to 1.30) | 0.45 (0.44 to 0.45) | 1.10 (1.07 to 1.12) |
| Latency, 99th percentile, ms | 3.6 (3.6 to 3.7) | 4.7 (4.6 to 547) | 1.30 (1.27 to 153) | 3.7 (3.7 to 3.7) | 1.02 (1.01 to 1.03) |
| 99th percentile of the warm-up, ms | 3.7 (3.5 to 3.8) | 4.7 (4.5 to 4.9) | 1.27 (1.18 to 1.34) | 3.6 (3.5 to 3.6) | 0.96 (0.94 to 1.01) |
| Refused or failed requests | 0 of 600,000 | 1,397 of 600,000, all in round 4 | | 0 of 600,000 | |
| First answer, ms | 112 (105 to 117) | 114 (112 to 124) | 1.02 (0.98 to 1.10) | 196 (193 to 206) | 1.74 (1.70 to 1.87) |
| Image, packed, MB | 13.8 | 11.5 | 0.83 | 41.7 | 3.02 |

- Without round 4 the ratios are 1.26, 1.36 and 1.40. The table keeps the round.
- The quick run on the same PC, earlier that morning, had 1.41, 1.42 and 1.43, and no failure.
- The peak of the slice moves from round to round, and those of the rivals do not. By the first look, each small
  wait makes more plain threads, and they stay. The full run did not count the threads.
- In round 4 the slowest answer took 1,056 ms. One pause of that length refuses about 750 requests, as the next part shows, and this run refused
  1,397. About 600 answers took longer than 547 ms, and the slice holds 300 requests at once. So it was held up more than once, or slowed for
  a longer time without a full stop.
  The file has no times of single requests. The cause is **not known**: the log of the system names nothing. userver met a wait of about a
  second in the warm-up of one run with a batch delay of 5 s. It refused nothing, and its peak was 106 MiB.

**The batch delay of userver** moves its peak. Three runs each, with the times of the full run, just before it:

| `max-batch-delay` | `memory_peak`, MiB | `memory_pss`, MiB |
|---|---|---|
| 100 ms, the default of userver | 25.3 (25.2 to 25.4) | 51.6 (51.6 to 51.8) |
| 1.5 s, as in `bench/` | 28.6 (28.5 to 28.8) | 54.5 (54.5 to 55.0) |
| 5 s | 37.7 (36.9 to 106.0) | 61.2 (61.1 to 76.3) |

The comparison does not turn on it: with 100 ms userver still has more than twice the peak of the slice.

**The planted faults on userver**, run again with the delay of 1.5 s: 85 of 85 caught, and 4 of 4 with the database paused.

### When the database stops for a moment

A script outside the repository used the classes of `measure.py`. It paused the container of the database once, in the middle of 12 s of
load. Three rounds, on the same PC and day, after the full run and with one small container more beside it. The variant is the one with 20
plain threads and a queue of 1000. Each cell holds the medians of the peak in MiB, and the requests with 503 in each round, of 12,000.

| The pause | Axum | userver | The slice, as signed | The variant |
|---|---|---|---|---|
| None | 7.2. None refused | 28.4. None refused | 8.5. None refused | 7.2. None refused |
| 500 ms | 18.5. None refused | 60.9. None refused | 23.6. **235, 240 and 229** | 15.1. None refused |
| 1,000 ms | 30.4. None refused | 99.1. None refused | 24.1. **730, 741 and 732** | 23.4. 20, 0 and 10 |

- 1,000 requests come each second. So 200 threads and 100 places are full after about 300 ms, and the slice refuses the rest. Axum and userver
  let them wait.
- The slice stays at about 24 MiB from 500 ms to 1,000 ms, because it takes no more than 300 requests. Axum goes on to 30.4 MiB. The variant
  takes 1,020, with fewer threads, and has a peak like that of the slice.
- A pause of 200 ms, tried once, refused nothing. It took the slice to 22.6 MiB and Axum to 12.0 MiB.

### The quick run

`python bench/measure.py --services jumpercable axum userver --repeats 8 --no-build`, on 2026-12-31, with the images of 7f79f21. The
libraries and the service did not change after that commit. The limits are 1 CPU, 128 MiB and a pool of 10 connections. The load is 1,000
requests per second for 2 s of warming up and 4 s of measuring. The three services took turns, and each had 8 rounds. The tests of `bench/`
ran first, and all three services passed them. The processor has 6 cores with 12 threads. The service, the database and the load had cores
of their own. Other programs and containers used about 1 core.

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

### All sessions beside each other

Each line is the ratio of the medians of the signed default to those of Axum, in one session.

| Session | Rounds | Other work on the PC | `memory_peak` | `memory_pss` | CPU for each request |
|---|---|---|---|---|---|
| 2026-12-30, `measure.py` | 11 | 2 cores and more | 2.16 | 1.88 | 1.39 |
| 2026-12-30, five programs in turn | 5 | under 1 core, and two busy moments | 1.96 | 1.67 | 1.36 |
| 2026-12-31, `measure.py`, the quick run | 8 | about 1 core | 2.21 | 1.82 | 1.35 |
| 2026-12-31, five programs in turn | 8 | about 1 core | 2.24 | 1.80 | 1.49 |
| 2026-12-31, the look at the mappings | 4 | under 1 core | 1.68 | 1.56 | not taken |

The memory of the default depends on the burst at the start of the load. On a quiet PC the burst is shorter, fewer threads are made, and the
ratio is lower. The full run did give lower figures, on another PC. In these sessions the lowest single round had 1.38 times the peak and
1.41 times the share, both on 2026-12-30.

### The setting with 20 plain threads and a queue of 1000

This is a variant, and not the default. It shows what a repair of row 21 could bring. The default stays the measure for STOP-1.

An image with two lines makes it: `FROM jumper-bench/jumpercable`, and `ENV JUMPER_ASYNC_PLAIN_THREADS=20 JUMPER_ASYNC_PLAIN_QUEUE=1000`. A
copy of `bench/` outside the repository has a row for it. It passes the tests of `bench/` there. This table comes from another session of
2026-12-31. The five programs took turns in 8 rounds: the default, the variant, the two experiments below, and Axum. A script outside the
repository used the classes of `measure.py`. It waited before each service until the PC was less than 40 percent busy, and it never looked
at a result for that.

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

The image of the variant has the size of the default. A series of the variant beside Axum on 2026-12-30 is no use for a ratio: the PC was so
busy that Axum itself had a median latency of 19.9 ms. The variant refused none of its 31,996 requests there.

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

- What has to change: `driver.hpp`, "It calls every function of one session on one event loop, the destructor too". It would say that the
  functions of one session never run at the same moment, and that they may run on the thread of the caller. The sentence "No function of a
  driver holds the event loop" and the one about `jumper::Completion` need a form for a wait without a loop. D-72 has the same rule.
- What the copy leaves out: a statement with a time limit still goes by the loop, and nothing ends a statement of a plain thread early when
  its request is cancelled. `give_up` would have to come from another thread. So a complete form gives up a part of the gain. How much is **not
  measured**.

**B. The return to the pool keeps the prepared statements** (row 12). The copy sends the parts of `discard all` as one text, without
`deallocate all` and `discard plans`: `close all`, `set session authorization default`, `reset all`, `unlisten *`, `pg_advisory_unlock_all()`,
`discard temp` and `discard sequences`.

- What has to change: `postgres.hpp`, "A session is put back with `discard all`", and in `driver.hpp` at `reset` the words "PostgreSQL
  forgets the plans of the session".
- What it costs: a statement that a user prepared with SQL of his own stays in the session. The names of the driver begin with `jumper_`.
- It is the smaller change of the two. Every service gains from it that keeps a connection for a transaction.

### Above the rate of the test

The default, the variant and Axum took turns at three higher rates, in 3 rounds, on 2026-12-31. The cells have the three rounds in their
order. In the first round everything cost more CPU than in the others. "Refused" is the part of the measured requests with 503.

| Requests per second | | Axum | The slice, as signed | The variant with 20 threads |
|---|---|---|---|---|
| 1,500 | Refused, percent | 0, 0, 0 | 0, 0.7, 0 | 0, 0, 0 |
| | Refused in the warm-up, percent | 0, 0, 0 | 10.2, 0, 0 | 0, 0, 0 |
| | 99th percentile, ms | 45, 39, 20 | 83, 227, 24 | 480, 59, 21 |
| | `memory_peak`, MiB | 13.0, 15.1, 8.9 | 36.2, 31.5, 16.6 | 23.0, 11.7, 10.4 |
| 2,000 | Refused, percent | 0, 0, 0 | 24.7, 0, 0 | 13.7, 0, 0 |
| | Refused in the warm-up, percent | 0, 0, 0 | 35.2, 4.3, 0.03 | 0, 0, 0 |
| | 99th percentile, ms | 73, 30, 44 | 296, 59, 43 | 1,093, 164, 37 |
| | `memory_peak`, MiB | 24.9, 12.2, 9.7 | 42.4, 30.5, 28.2 | 27.3, 16.0, 11.7 |
| 3,000 | Refused, percent | 0, 0, 0 | 68.0, 16.2, 19.3 | 24.3, 13.0, 18.0 |
| | Refused in the warm-up, percent | 0, 0, 0 | 68.0, 43.4, 38.3 | 0, 19.5, 17.2 |
| | 99th percentile, ms | 1,028, 76, 76 | 778, 212, 204 | 1,907, 581, 553 |
| | `memory_peak`, MiB | 41.4, 52.3, 17.6 | 43.9, 38.2, 36.9 | 31.9, 36.5, 46.0 |

- At the rate of the test the variant refused nothing, in 21 rounds on two days. The default refused in 3 of 32 rounds, not counting the two
  series that count for nothing.
- Above that rate the variant refuses less than the default, and later. Its queue is longer, so its requests wait longer: at 3,000 per second
  the median was 330 to 808 ms, against 7 to 102 ms for the default.
- At 3,000 per second the variant is no smaller than the default. The waiting requests take the memory.
- At 3,000 per second both need more than one CPU. Axum refused nothing in any round. In the first one it was so far behind that only 2,633
  requests per second were sent. The variant fell behind in that round too: it got 2,620 per second, 10,475 in all. At 2,000 per second its
  first round got 1,983.
- The CPU for each good request holds the work for the refused ones too. So it is no fair figure where requests were refused, and the table
  leaves it out.

### Where the memory goes

One look at every mapping of the process and at the counters of the container, at the end of the load of the quick run, on 2026-12-31 with
little other work. Each cell is a median of 4 rounds, in kB. The tools container of `measure.py` read them, with the one capability that
`measure.py` gives it.

| | Axum | The default | The variant |
|---|---|---|---|
| Threads | 7 | 79 (73 to 85) | 33 (32 to 33) |
| Memory of `malloc` in the arenas of threads | 3,014 | 6,108 | 3,142 |
| Memory of `malloc` in the main heap | 498 | 340 | 340 |
| Stacks of threads | in the next row | 1,050 | 486 |
| Other anonymous memory | 1,114 | 24 | 24 |
| OpenSSL, its file and what it writes | 0 | 4,870 | 4,964 |
| The program, its file and what it writes | 4,764 | 1,660 | 1,660 |
| The libraries of C and C++ | 2,652 | 4,832 | 4,872 |
| Together, the share (`memory_pss`) | 12,098 | 18,900 | 15,578 |
| Kernel stacks | 112 | 1,264 | 528 |
| Page tables and other kernel memory | 356 | 1,379 | 730 |
| The peak of the container (`memory_peak`) | 7,900 | 13,272 | 8,120 |

- **The threads are the cause.** Between 33 and 79 threads the share grows by 72 kB for each thread, and the peak by 112 kB. In a second look
  with 117 threads it was 72 kB and 96 kB.
- Of the 112 kB, about 64 kB are `malloc`, 12 kB the stack of the program, 16 kB the stack in the kernel, and 14 kB page tables and other
  kernel memory.
- The share does not count what the kernel holds for a thread, and the peak does. So the peak grows faster.
- **What `malloc` holds is a cache and an arena for each thread**, more than the rows of the requests. Three settings of the C library showed
  it, in 3 rounds:

| Setting | Threads | Memory of `malloc`, kB | For each thread, kB, with the stack | Share, kB | Peak, kB |
|---|---|---|---|---|---|
| The default | 117 (80 to 124) | 8,260 | 84 | 21,612 | 16,148 |
| No cache for a thread | 93 (69 to 127) | 5,448 | 72 | 18,280 | 12,648 |
| One arena for all | 92 (71 to 97) | 4,640 | 64 | 17,256 | 12,072 |
| Both | 77 (69 to 86) | 2,072 | 39 | 14,480 | 8,892 |

- The number of threads differs by the round, so the column for each thread is the one to compare. What these settings cost in CPU is **not
  measured**.
- The burst comes at the start. The database pool has ten connections, and each statement is prepared for the first time. The requests behind
  it each take a thread. The pool of threads then wakes any of its threads, and not the one that worked last. So each one can touch its memory
  again. No thread ends before the stop.
- OpenSSL takes 4.9 MB of the share, and 0.5 MB of the peak. The rest is the file, which the peak leaves out. Axum has its token check inside
  the program.
- The stack of a thread is small: 13 kB of 8 MB are touched.
- A calculation, and no measurement: with the figures above, about 50 plain threads for one CPU would keep both memory figures below 1.5 times
  Axum at this load.

### The service after the repairs

One short run on 2027-01-01, with the image of a8099c6. Other repairs came after it, and the last point below names them. Two services were
asked for, the repaired one and Axum. The image from before the repairs took part too, because only runs of one session can show whether a
repair moved a figure. The three took turns in 8 rounds, with the same script and the same load as the variant above. Other programs used
under 1 core, which is less than on the days before, so these figures do not stand beside the tables above.

| | Axum | Before the repairs | Ratio to Axum | After the repairs | Ratio to Axum |
|---|---|---|---|---|---|
| `memory_peak`, MiB | 7.6 (7.4 to 8.0) | 13.4 (12.5 to 16.0) | 1.77 (1.57 to 2.15) | 13.2 (11.2 to 15.6) | **1.74** (1.49 to 2.05) |
| `memory_pss`, MiB | 11.7 (11.6 to 11.9) | 19.0 (18.1 to 20.9) | 1.62 (1.54 to 1.79) | 18.8 (17.2 to 20.5) | **1.61** (1.47 to 1.76) |
| CPU for each request, µs | 226 (224 to 228) | 303 (300 to 322) | 1.34 (1.32 to 1.43) | 304 (299 to 333) | **1.34** (1.33 to 1.48) |
| Latency, median, ms | 0.58 (0.58 to 0.59) | 0.69 (0.68 to 0.73) | 1.18 (1.16 to 1.24) | 0.69 (0.67 to 0.74) | 1.18 (1.15 to 1.27) |
| Latency, 99th percentile, ms | 18.9 (18.3 to 30.3) | 23.3 (19.7 to 27.2) | 1.23 (0.74 to 1.43) | 20.8 (20.2 to 22.3) | 1.10 (0.69 to 1.15) |
| 99th percentile of the warm-up, ms | 43 (39 to 66) | 81 (71 to 109) | 1.90 (1.19 to 2.77) | 79 (61 to 107) | 1.83 (0.94 to 2.53) |
| Refused or failed requests | 0 of 31,999 | 0 of 32,000 | | 0 of 32,000 | |
| First answer, ms | 131 (112 to 198) | 124 (114 to 143) | 0.94 (0.62 to 1.19) | 127 (119 to 159) | 0.97 (0.60 to 1.33) |

- No repair moved a figure by more than the rounds differ among themselves.
- In this run both memory figures stayed over the limit of STOP-1. Single rounds came to 1.49 and 1.47 times. The CPU stays under the limit,
  in each round.
- The limit for an answer now counts after 16 rows and not after 256. In a test of the driver alone, a statement with 1, 10, 20 or 100 rows
  took 49.2, 52.4, 56.1 and 78.1 µs of CPU, against 49.4, 50.7, 55.3 and 77.2 µs before. These are the medians of 8 runs of each, in turn,
  with a program that is not in the repository. The runs differ among themselves by more than that.
- These repairs are not in that image: da92401, an own failure for each who waits for an attempt to connect, and every repair after the second
  review. The full run above has them all.

### What a proper library would do differently

- The plain pool follows the CPU limit, wakes the thread that worked last, and ends a thread that has nothing to do for a while.
- A request waits for a place with a limit in time, and not only behind a number of others. Otherwise a long queue answers late in place of
  refusing.
- The pool of connections keeps the prepared statements, and a plain thread talks to the database itself. Both need a sentence of a header
  first (rows 12 and 27).
- `jumper-sql` makes the span of a statement, with the kind CLIENT (row 22).
- The library has a door of its own to the inside of `Config`, `Application` and `TaskScope`, in place of the three tricks (rows 2, 3 and 4).
- Generated input runs for hours against the readers of HTTP, JSON, the token and the answers of a collector. The slice has 4,727 damaged
  requests and a list of hand-made cases.
- libpq gets TLS. Without it the database must stand in a network that is trusted (row 17).
- The answer is written straight into the buffer of the connection. The slice builds a text for each fruit, and copies it (row 1).
- The measurement runs from the first module on. Row 21 would have shown in stage 1.
- A value travels from the body to the database without a copy for each step, and a service has a limit for all bodies together (section 9,
  "What stays open").
- A fresh reviewer looks at each module, and not at the whole slice at its end. Section 9 shows what the tests of the builder miss.

## 9. What the reviews found

Three fresh reviewers looked at 088ab43, and the verdict was FAIL. Each claim was checked again before the repair, and none was wrong. They
found 17 faults in the behaviour, two checks that could not fail, one gap in the licences and six places in this log. At that time the tests
had passed on four compilers, with the sanitizers, and with more than 130 planted faults. Each repair of the behaviour has a test that failed
without it, with two limits. The race shows only in some runs, because two threads must meet, and the id of a stop function only on Linux.

| Fault | What it did | Why our tests did not find it |
|---|---|---|
| A race in the pool | One thread wrote the failure of a waiter while another one read it | No test had an attempt to connect that fails at the moment when the time of a caller ends |
| A driver that throws before it gives a task | The caller waited for ever, and the connection was lost | The driver of the tests never threw there, though `driver.hpp` allows it |
| A caller on the loop of another application | The pool opened a connection on that loop. When that application ended, the process crashed | Each test had one application |
| The limit for an answer | 64 MB counted only after 256 rows. 500 MB in rows of 2 MB took the process to 962 MB | The test had small rows |
| Variables that a platform sets | `ORDERS_PORT_8080_TCP` counted as a value for `orders.port`. It emptied lists, or stopped the start | The test had one variable with a name that no field begins |
| A client that leaves | An empty line in a packet of its own hid the end of the client, so the work went on | The test sent nothing after the request |
| JSON that no field has | 1 MB of `{"x":[0,0,...]}` took 10 MB. 40 of them to `POST /fruits`, without a token, **ended the process in its container of 128 MiB** | The tests looked at the results and never at the memory |
| A list with a gap in the settings | The items after the gap were lost, and nobody was told | No test had a gap |
| A text of a span that is replaced | Its bytes counted again for the 8 MB that the queue may hold. So spans were dropped as `queue_full` too early. No text was cut | No test replaced one |
| A batch without memory | The exception ended the sending for good | No test let an allocation fail |
| A refused `HEAD` | It got a body, which the client takes for the next answer | The refusals were tested with `GET` and `POST` |
| The warning of the time limit | It came twice | No test counted the lines of the log |
| `"crit": null` in a token | The token was accepted | Row 29. The list of bad tokens had no `null` |
| A commit that fails | After a `rollback to savepoint` that fails too, the pool took the transaction for healthy | No test had the two together |
| A statement that the driver refuses | It said `idle` in the middle of a transaction | The test asked outside of a transaction |
| A statement during the stop | It began after the stop had begun | The moment between the two is short |
| The id of a stop function that ended | A new thread can get the same id. Its call of `stop()` then came back too early | Linux gives ids again, and Windows did not in the tests |

Two checks could not fail. One took 200 and 0 alike for the request after a 503. The server was right, and the check now wants 200. The other one
threw its result away. Behind it was one more fault: a connection whose server had sent a message that nobody asked for went on being used.

Found near these places while repairing:

- The items of a list could come from two sources, a part of one item from a variable and the rest from a file. The code said that lists are
  never mixed. It is repaired, with a test.
- The program of the reviewers for the race gave no report on Linux. An earlier state of this log took that for a blind spot of the thread
  sanitizer. That was wrong, and the second review found it. See below.

What stays open, also after the second review:

- **Large bodies can still end the process.** This point and the next two are the state before issue #24: see the end of this section. One body may have 1 MB (`server.max-request-body-size`), and nothing limits all bodies together.
  The text of `http.hpp` says that 8,192 connections can hold 8 GB. So 128 bodies at once fill a container of 128 MiB, whatever is in them.
  None of the repairs changes that.
- **A long text in a field of `POST /fruits`, without a token.** The body stays, the field is a copy, and the client and the pool of
  `jumper-sql` and the driver copy the value again. 15 names of 1 MB at once took the process to 99 MiB. 20 of them ended it in its container
  of 128 MiB in 2 of 3 runs, and **25 of them in each of 3 runs**. In a container of 1 GiB, 40 of them took 252 MiB, and Axum took 117 MiB. A
  number of a million digits does the same, because a text field takes it.
  - The two others end this way too, but later. In 128 MiB userver lived with 25 names of 1,000,000 bytes (4 of 4 runs), and 40 ended it (3 of
    3 runs). Axum lived with 40, and 60 ended it (one run each). In 1 GiB, 40 of them took userver to 181 MiB.
  - The sum of all bodies counts, and not the size of one. 200 names of 100 kB at once, 20 MB together, ended our process in 128 MiB in 4 of 4
    runs. Axum took 56 to 59 MiB for them and userver 124 to 126 MiB, and both lived. So a smaller `server.max-request-body-size` helps little.
  - What helps today is a rule `size` for the field, because a refused field is never handed to the database. 40 names of 1 MB in blanks, which
    the rule `not_blank` refuses, took 57 MiB. The reference service has no rule `size`, because `bench/README.md` names none.
  - A repair would change how the library carries a value, or add a limit for all bodies together. Neither is a few lines. It is not made.
  - An earlier state of this log said that userver refuses such a body with 413. That was wrong, and the third review found it.
- **A list of a field** (row 28). 40 bodies of 1 MB with a list of `{}` took a service of ours to 336 MB, and a larger struct takes more. In
  the reference service only `PUT /fruits/{name}/prices` has a list, and it asks for the token before it reads the JSON. A route with a list
  and without a login has no protection but `server.max-request-body-size`.
- So no route is safe from its bodies by itself. What the two reviews repaired is the cost of the reader of JSON for a struct without a list:
  it needs at most the size of the text once more.
- One huge row (row 15).
- **A value that its column cannot hold gives 500.** That is a name or a description of more than 255 letters, and a price of 10,000,000,000 or
  more. `bench/README.md` does not say what the answer should be. Axum and userver answer 500 to each of them too, so the
  slice did not change it. Only for a price of `1e300` do they differ: Axum answers 400, and the other two 500.
- `1e-400` and the `content-length` of a 304 (rows 30 and 31).
- The driver knows the message that nobody asked for by the English words of libpq. An ordinary notice, such as one from `raise notice`,
  leaves the connection usable. Another version of libpq could change the words. That a connection with a half-read answer is not used again,
  by `PQisBusy`, has no test.
- The mask for the password covers what a driver or a server says when a connection cannot be opened. It finds the exact letters, and no part
  of them and no other spelling.

**What the quality costs.** The repairs are 125 lines of the libraries, 12 of the service and 447 of tests, so a line of repair needed more
than three lines of test. Section 6 has the time. The time of the three reviewers is not in it. The sanitizers found three things more on the
way:

- Two new tests replace `new`. The address sanitizer refused the first form of that. The thread sanitizer of Clang refuses a second `new`
  altogether, and GitHub found that at b15d7d2. Two cases are left out there. The other builds run them, the one with the thread sanitizer of
  GCC too.
- The pool gave one exception object to all who waited for the same attempt, before the review too. The thread sanitizer of Clang reported the
  end of that object in 13 of 144 runs of the new test. The count of its owners is in the shared library of C++, which has no code of the
  sanitizer, so the report was wrong about the memory. But two callers could have changed one object on two threads. Now each gets its own,
  with a test. The same 144 runs then gave no report.

### The second review

Three fresh reviewers looked at e7d7d06, the state after the first repairs. The verdict was FAIL again, with seven points to repair and six
small ones. Each was checked first, and none was wrong. Three of the seven were wrong sentences of this log.

| Point | What it did | Why round 1 and our tests missed it |
|---|---|---|
| A member that comes again in JSON | 1 MB of `{"name":0,"name":0,...}` kept 40 bytes for each `"name":0,`. 40 of them took a service of the reviewers to 232 MB and ended it in 128 MiB | The first repair was made for the text that the first review had sent. The test of the cost had only members that no field has |
| The sentence of a broken rule in the settings | It said "breaks the rule ." One call used a value and moved it away | The test looked at the details of the fault and never at the sentence |
| `tags[x]`, `tags[01]`, `tags[]` in the settings | Nobody was told that the setting does nothing. `tags[-1]` was read as `tags[1]` | The first repair found a gap in a list. No test had an index that is no number |
| The thread sanitizer | This log said that it cannot see a race on `std::exception_ptr` | The sentence came from one program without a report, and nobody ran the new test on the old pool often enough |
| The 304, and the span that is replaced | This log described both otherwise than the code works | Nobody held the sentences against the code |
| The stop of the pool | It gave one exception object to all who waited | The same fault was repaired in one of its two places |
| Rows without a column | They counted as nothing for the limit of 64 MB | Each row of the tests had a value |
| No memory for the list of a batch | The exception ended the sending for good | The test let only the message fail, which is made later |
| A `HEAD` with a first line that cannot be read | The refusal had a body | The test had only refusals behind a good first line |

- **The worst text for a struct without a list** costs 1.00 bytes for each byte of the text. That is one long text in a field, or one long
  name with an escape, and the reader copies each once. The test reads 229 such texts: each of ten kinds of value for each of seven fields,
  again and again, at the top, in an object and behind one, then escaped names, long texts, long numbers, 999 levels, and all of them mixed.
  It looks at the most memory that is held at one moment, and the bound is the size of the text and 100 kB. With the same texts the old reader
  needed up to 7.9 bytes for each byte.
- Why it holds: when a member comes again, the reader removes what the one before had. So such a struct has a fixed number of tokens. The
  reader needs no more time for that. 1 MB of `"name":0,` takes 3.5 ms in place of 8.3 ms, in a release build.
- The image with these repairs, 1 CPU and 128 MiB, 40 bodies of 1 MB at once: the text of the first review took it to 47 MiB, and that of the
  second one to 49 MiB. 40 MiB of both are the bodies. It went on. The worst text, a long name, ended it, and the cause is behind the reader.
  See "What stays open".
- **What the thread sanitizer sees.** The new test ran on the pool from before the repair, with GCC 15 and its thread sanitizer. In 7 of 20
  runs it reported the race, at the two lines that the first review named. A reviewer saw it in 4 of 6 runs. So it sees the pointer. It does
  not see the count of the owners, whose functions are in the shared library of C++ and have no code of the sanitizer. A report about the end
  of an exception can thus be false, as in the two cases that this log names. One run without a report says little about a race.
- A search for the same pattern, a value used and moved in one call, found three more places: the faults for two different field lists, for
  the name of a profile and for a file that cannot be read. The first two had lost their sentence with GCC and with Visual Studio, and a test
  shows that. The third has the same form and no test, because a test cannot easily make such a file on both systems. `clang-tidy` with
  `bugprone-use-after-move` reports nothing in the libraries and the service now. In the old files of the settings it named two of the three
  places, so a reading by hand came beside it.
- Three tests were missing for code that was right: a list whose items come from two sources and lack a member, a list with 101 times `null`,
  and the password in a line of the log. Each fails with a planted fault.
- None of these repairs was in the image measured on 2027-01-01, and neither was da92401. The full run has them all.
- What it cost: 29 lines of the libraries, 218 of tests, and about 90 minutes with the checks of this PC. The three reviewers are not in that.

### The limits of issue #24

The server now counts the bodies of all requests together, 8 MB, and the reader of JSON counts the items of the lists of one text, 10,000
(D-87). `bench/limits/check.py` sends the loads of "What stays open" at the same moment to a container of 128 MiB with 1 CPU, three times each
without the limits and four times with them. It ran on 2027-01-02 on a PC that did other work too, with the 200 plain threads and 100 places of the slice.

| The load | The libraries of 3933883 | With the limits |
|---|---|---|
| 25, 40 and 60 names of 1 MB | Ended in 9 of 9 runs | Lives in 12 of 12, at 43 to 64 MiB |
| 200 names of 100 kB | Lived in 3 of 3, at 124 to 129 MiB. Above it is 4 of 4 ended, so this load stands at the edge | Lives in 4 of 4, at 62 to 66 MiB |
| A list of `{}` in 40 bodies of 1 MB, to a plain and to an awaiting handler | Ended in 6 of 6 | Lives in 8 of 8, at 19 to 21 MiB |

- **Many small bodies with full lists still end the service.** 400 bodies of 30 kB, each with 10,000 `{}`, ended it in 3 of 3 runs with an
  awaiting handler, and in 3 of 3 with a plain one on 200 threads. 100 of them took it to 109 to 110 MiB with the awaiting handler, and none was
  refused. With 20 plain threads and 1,000 places it lived at 75 MiB. An item had 104 bytes, and the handler kept its list for 500 ms. The hole
  was known, and its repair goes to the owner: D-87, section 6, point 1.
- The list loads ran against a small service of their own, `bench/limits/main.cpp`, because the reference service has no list without a login.
