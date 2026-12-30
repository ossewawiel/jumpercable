# The thin slice: a log for the decision in step 6

Issue #5. One agent builds one path through every tier, with the signed public headers as they stand. This file holds what was found, one
fact in each sentence. A sentence with **not measured** says that nobody took the figure.

| Stage | Holds | State |
|---|---|---|
| 1. The skeleton | Base, settings, container, application, log, async, the server, routes with JSON, `/health/live`, a clean stop | Done on 2026-12-30 |
| 2. The database | The pool, the driver, a read, an insert, a transaction, `/health/ready` | Not started |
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

## 2. Where a header was wrong or too narrow

The most serious first. No header was changed. Each row says what the slice does in its place.

| # | Header | What was needed | Smallest change | What the slice does |
|---|---|---|---|---|
| 1 | `json.hpp`, "What is written" | A field that is null, or a text or a list that is empty, is left out of the answer. The reference service asks for that (`bench/README.md`, section 1). The writer always writes `null`, `""` and `[]` | A mark `omit_empty` for a field in `describe.hpp`, and a line about it in `json.hpp` | Open until stage 2. The plain way is a struct for each shape of the answer, or text that the service writes itself |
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

D-54 sketches the wait for a client that is gone as `first(closed(), answer())` for each request. The slice has a callback on the
connection and one stop source for each request, because `first` makes two tasks more for each request. No text of a header depends on it.

What the headers of the later stages will not carry, found by reading:

- `telemetry.hpp` and D-82: 0.1 makes no span for a statement of the database. The reference service needs one for each. The service must
  wrap each call in `Telemetry::span`.
- `sql.hpp`: a struct of a row is flat, so the join of three tables gives one flat struct, and the service groups the rows.
- `driver.hpp`: it does not say that a statement is prepared once for each connection. The reference service asks for that.
- `ops.hpp`: `jumper.health.timeout` is 2 s by default, and the reference service wants 503 within 1 s. The setting must be set.
- `app.hpp`: `jumper::run` takes no `Config`. The names of the environment that the reference service fixes, such as `DATABASE_URL`, must
  become settings of ours before `run`, or come as rows of `bench/services.json`.

## 3. Libraries

| Choice | Licence | Why | Weighed against |
|---|---|---|---|
| Asio 1.38.2 | Boost 1.0 | D-01 names it. Headers only | 1.40.0 was 11 days old at the choice |
| libyaml 0.2.7 | MIT | It gives events with a line and a column, and builds from four C files. The settings stop at 64 nested levels themselves | yaml-cpp 0.9.0 and rapidyaml: both build a tree that the settings do not need |
| Own reader of HTTP/1.1, 351 lines | ours | S1 to S7 are exact refusals. With a library, a second pass over the same bytes would still have to check most of them | llhttp, picohttpparser |
| Own reader and writer of JSON, 520 lines | ours | It walks the field list at run time, and it names each field that failed. A parser would give a tree, and a second walk would do that work | Glaze, yyjson, simdjson |

Each archive is pinned to its version and its SHA-256 in `cmake/JumperDependencies.cmake`. `NOTICE` names both. An image must carry the text of
the MIT licence: that is work for stage 3.

`FetchContent` downloads both archives when CMake configures. A machine without a network cannot build. The lane containers of the cloud have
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
| Together | 6,092 | 2,612 | 5,418 |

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

## 7. What is not there

Functions that a public header declares, and that stay undefined because the path does not use them. A program that calls one does not link:

- base: the constructors of `TestClock` and `TestClock::advance`.
- log: `Logs::set_level` and `Logs::levels`.
- container: the writer's `default_for` and `order`.
- app: `Application::provide`, `replace`, `graph`, `conditions`, `schema` and `config`.
- json: every member of `jumper::Json`.
- http: `url_encoded`, the constructor of `Request` for a call, `Request::query`, `client_address`, `scheme`, `with_header` and `with_body`,
  `Response::header` and `Response::body`, `HttpServer::url`, `HttpClient`, `AwaitingHttpClient` and their starter.
- web: a parameter of the path that is a number, `jumper::Query<T>`, `jumper::Json` as the body of a handler, `Problem` made from a `jumper::Error`, the
  accessors of `Problem`, and its `with_title`, `with_type` and `with_error`.

These answer with an error that says "not in the thin slice":

- In JSON: a moment in time, bytes, and writing a duration.
- In a field list: a moment in time and bytes as a text.
- A condition with `jumper::present` or `jumper::missing`.
- `--jumper-graph`, `--jumper-conditions`, `--jumper-schema`, `--jumper-config` and `--jumper-check` end the program with 2.

`server.trusted-proxies` is no setting yet, so a program that sets it does not start.

**Not measured in stage 1:** memory, CPU for each request, and requests per second. Stage 4 does that. The build with GCC 14 was not
run. The tests with a real slow network were not run: every test uses the loopback address.
