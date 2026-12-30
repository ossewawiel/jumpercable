# The thin slice: a log for the decision in step 6

Issue #5. One agent builds one path through every tier, with the signed public headers as they stand. This file holds what was found, one
fact in each sentence. A sentence with **not measured** says that nobody took the figure.

| Stage | Holds | State |
|---|---|---|
| 1. The skeleton | Base, settings, container, application, log, async, the server, routes with JSON, `/health/live`, a clean stop | Done on 2026-12-30 |
| 2. The database | The pool, the driver, a read, an insert, a transaction, the readiness probe | Done on 2026-12-30 |
| 3. The token, the traces, the image | The acceptance tests of `bench/` | Not started |
| 4. The numbers | A quick run against `axum` and `userver` | Not started |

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

## 2. Where a header was wrong or too narrow

The most serious first. No header was changed. Each row says what the slice does in its place.

| # | Header | What was needed | Smallest change | What the slice does |
|---|---|---|---|---|
| 1 | `json.hpp`, "What is written" | A field that is null, or a text or a list that is empty, is left out of the answer. The reference service asks for that (`bench/README.md`, section 1). The writer always writes `null`, `""` and `[]` | A mark `omit_empty` for a field in `describe.hpp`, and a line about it in `json.hpp` | The service has a struct for each of the four forms of a fruit. See "What the missing mark costs" |
| 2 | `config.hpp`, class `Config` | The container and the application read values through a `Config` that they get. Its state is private, and no friend and no function "for the library" reaches it, as `EventLoops::state()` does | A function `state()` "for the library" | An explicit template instantiation that names the private member. C++ allows it, and it is a trick |
| 3 | `app.hpp`, `detail::run` and `Application` | `run` gets a list whose length is known at run time. The constructor of `Application` that takes such a list is private, and `run` is no friend | `friend int detail::run(...)` in `Application` | The same trick |
| 4 | `async.hpp`, class `TaskScope` | A connection must live on the loop of its socket. `start` picks the loop itself, and the state of a scope is private | A function `state()` "for the library", as `EventLoops` has | The same trick |
| 5 | `web.hpp`, an empty `std::optional` | The reference service gives 404 without a body. The header always gives a problem document | None. It is Spring's own difference, and the header is clear | The handler returns `jumper::Response{404}` |
| 6 | `ops.hpp`, the paths of the probes | The reference service has `/health/live` and `/health/ready`. The header has fixed paths below `/actuator` | None. `bench/services.json` can hand other paths to the tests | In stage 1 a route of the program asks `jumper::Availability` |
| 7 | `json.hpp`, rule 4 | The header does not say what `null` as an item of a list is | One sentence | It is `wrong_kind` |
| 8 | `json.hpp`, `JsonLimits::nesting` | A struct that holds itself costs thread stack for each level. A setting far above 1000 can end the process | One sentence at `server.max-json-nesting`: how far it is tested | Tested to 1000 levels on a stack of 1 MB, in a debug build on Windows |
| 9 | `http.hpp`, S3 | It does not say what `transfer-encoding: chunked, chunked` is | One sentence | 400 |
| 10 | `http.hpp`, S2 | It does not say what an empty `host` is | One sentence | 400 |
| 11 | `http.hpp`, L3 | It does not say if the one empty line before a request starts the time for its header lines | One sentence | It does not, so the idle time still counts |

Found in stage 2, the most serious first:

| # | Header | What was needed | Smallest change | What the slice does |
|---|---|---|---|---|
| 12 | `postgres.hpp`, "What the driver does for the pool", and `driver.hpp`, `reset` | The reference service prepares each statement once for each connection. A session goes back with `discard all`, and PostgreSQL then forgets every prepared statement. So after each kept connection the next requests prepare again | In `postgres.hpp`: the parts of `discard all` without `deallocate all` and `discard plans`, sent as one text. In `driver.hpp`: "a driver may keep what it has prepared" | `discard all`, as the header says. It costs a `PUT` about 1.5 ms and the read after it about 0.5 ms. See "What preparing again costs" |
| 13 | `driver.hpp` | It does not say who prepares, for how long, and what happens when the server has lost a plan | "A driver may prepare a text on its first use and keep it for the session. The caller never notices: when the database says that the plan is gone, and no transaction is open, the driver prepares again and sends the statement once more" | Exactly that. 256 texts for each connection, and more go out unprepared |
| 14 | `container.hpp`, `StarterRegistry` | `sql.hpp`, `ops.hpp` and `postgres.hpp` promise that `--jumper-check` finds JUMPER-SQL-0016 and JUMPER-OPS-0001 without building a component. A starter can list components and settings, and no check | A line `starter.check(function)` that gets the settings and gives faults | The faults come at the start, from a start function, below a fault JUMPER-APP-0002 |
| 15 | `sql.hpp` and `driver.hpp` | No limit for the size of an answer. A driver reads an answer whole, so one statement can take the memory of the process | A setting, and a line in `driver.hpp` that the driver keeps to it | A fixed limit of 64 MB in the driver, as `statement_refused`. The connection is then closed |
| 16 | `driver.hpp`, `SqlFailure`, `SqlColumn`, `SqlAddress`; `sql.hpp`, `SqlValue` | The header tells the author of a driver to fill these by the names of the fields. GCC warns then about each text that is left out (`-Wmissing-field-initializers`), and our own build stops there | `std::string said{};` for each text | A function that fills them |
| 17 | `postgres.hpp`, `sslmode` | The default is `prefer`. The slice has no TLS | None. The full build needs OpenSSL in libpq | The address must say `sslmode=disable`. Every other value, and silence, stop the start |
| 18 | `ops.hpp`, `HealthCheck` and `Health::down` | One says that the log gets a line "with its name and the code". The sentence of the other says that the log gets the exception | One of the two | The line has the name, the code and the text of the exception |
| 19 | `web.hpp`, `routes(starter, ...)` | `ops.hpp` says that an endpoint which the settings do not name has no route. `routes` takes no condition, and its function gets no settings | `routes(...)` gives the row back, so that `.when(...)` fits | Only `health` is built, and a list without it stops the start |
| 20 | `async.hpp`, `plain_handler` | A health check runs at once or not at all, and never waits in the queue | None. It is work for the library alone | A flag in the inner context, which the pool reads |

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

## 3. Libraries

| Choice | Licence | Why | Weighed against |
|---|---|---|---|
| Asio 1.38.2 | Boost 1.0 | D-01 names it. Headers only | 1.40.0 was 11 days old at the choice |
| libyaml 0.2.7 | MIT | It gives events with a line and a column, and builds from four C files. The settings stop at 64 nested levels themselves | yaml-cpp 0.9.0 and rapidyaml: both build a tree that the settings do not need |
| Own reader of HTTP/1.1, 351 lines | ours | S1 to S7 are exact refusals. With a library, a second pass over the same bytes would still have to check most of them | llhttp, picohttpparser |
| Own reader and writer of JSON, 520 lines | ours | It walks the field list at run time, and it names each field that failed. A parser would give a tree, and a second walk would do that work | Glaze, yyjson, simdjson |
| libpq 17.12, built from its source | PostgreSQL | The task names libpq. The source gives the same version on Linux and Windows, and nothing is installed. 17 has a cancel request that does not block and rows in chunks | The libpq of the system: another version on each machine, and none on Windows. libpqxx: it blocks, and it has a pool idea of its own. An own reader of the protocol: smaller, and all of its care would be ours |

libpq has a build of its own for each system. The slice does not run it. CMake compiles the C files that the client needs, with four small
headers of ours, 103 lines, in place of what `configure` writes. It has no TLS, no Kerberos and no LDAP. Before a version change, the list
of the files and the values must be checked again.

Each archive is pinned to its version and its SHA-256 in `cmake/JumperDependencies.cmake`. `NOTICE` names all three. An image must carry the text of
the MIT licence: that is work for stage 3.

`FetchContent` downloads the archives when CMake configures. A machine without a network cannot build. The lane containers of the cloud have
none, so a cloud job cannot build this branch today.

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

The reference service has 372 lines in C++, without the token and the traces. The rivals have 439 in Rust and 503 in C++, with both.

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
  must skip it.
- **A cancelled call lost its connection for good.** Awaiting a task is a wait too, so a cancellation can come after the pool gave the
  connection and before the statement began. The connection then counted as in use for ever, and a kept one stayed busy. A pool of one was
  dead after that. The first tests passed. A planted fault that they missed led to a test with 1,200 calls and short limits, and that test
  found it.
- **`with_timeout` let `jumper::Cancelled` out.** A task can see at the clock that its time is over before the timer of the loop has run.
  The caller then got `jumper::Cancelled` and not `jumper::DeadlineExceeded`, against the text of `async.hpp`. It was a fault of stage 1.
  The same test found it.
- The tests of the scanner of statements were written together with the code. They were not seen failing before the planted faults. For the
  other tests of stage 2 no record says which failed first, except the one for `with_timeout`, which did.

**What stage 1 took:** about 93 minutes, 184 tool calls, and 224 thousand tokens in the agent's count at its end.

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

**Not measured in stage 1:** memory, CPU for each request, and requests per second. Stage 4 does that. The build with GCC 14 was not
run. The tests with a real slow network were not run: every test uses the loopback address.
