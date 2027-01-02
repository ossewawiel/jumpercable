# Examples

Each file is one task, written as a user writes it. Start from the file whose name is your task.

| Task | File | Shows |
|---|---|---|
| Wire a service | `wire-a-service.cpp` | The common case: a module, `jumper::deps`, `jumper::run` |
| Bind settings to a struct | `bind-settings.cpp` | A field list with rules, a secret and a required value |
| Return an error, or throw one | `return-an-error.cpp` | `jumper::Result`, `jumper::Error`, a code of your own |
| Start and stop in order | `start-and-stop-in-order.cpp` | A startup task, a component with a thread, a readiness listener |
| Run inside a program with its own `main` | `run-inside-a-host.cpp` | **A failure:** a start that throws, what the report says, and a stop that did not end in time |
| Test a module with one component replaced | `test-with-a-replaced-component.cpp` | **A test:** settings of its own, a fake, a look at the fake |
| Write a starter | `write-a-starter.cpp` | A default that steps aside, and conditions |
| Check the settings of a starter | `check-the-settings-of-a-starter.cpp` | `starter.check`: what no rule of one field can say. **A failure:** what `--jumper-check` prints. **A test:** `check()` with no start |
| Choose a component by profile | `choose-by-profile.cpp` | PetClinic REST's repositories |
| Write log lines with fields | `log-with-fields.cpp` | A logger as a dependency, named values, levels |
| Do work in the background | `do-work-in-the-background.cpp` | The common case of `co_await`: a `jumper::TaskScope`, a wait, a call that blocks, and the stop |
| Wait for two slow services, with a time limit | `await-with-a-time-limit.cpp` | **A failure:** `jumper::all` under `jumper::with_timeout`, and what `jumper::DeadlineExceeded` says |
| Test work that waits | `test-with-a-moved-clock.cpp` | **A test:** `jumper::TestClock` in place of `jumper::Clock`, and `advance` |
| Serve routes | `serve-routes.cpp` | The common case of the web: `jumper::routes`, typed values from the path, the query and the body, in plain code |
| Refuse a request | `refuse-a-request.cpp` | **A failure:** the 400 that names every field, `jumper::Problem`, and what a client never sees |
| Test a route over HTTP | `test-a-route.cpp` | **A test:** a free port, one component replaced, and a call of the route |
| Run code around every request | `run-code-around-every-request.cpp` | `jumper::Middleware`: a header, a login that gives an identity, a transaction |
| Call another service | `call-another-service.cpp` | `jumper::HttpClient` and its awaiting form: a status is a value, and the call ends with its request |
| Read and write JSON yourself | `read-and-write-json.cpp` | `jumper::to_json`, `jumper::from_json` with every fault, and `jumper::Json` for a free form |
| Leave an empty field out of JSON | `leave-an-empty-field-out.cpp` | The mark `omit_empty`. **A failure:** a field with a default that is not empty does not read back. **A test:** a struct that reads back as it was |
| Raise a limit for a large request | `raise-a-limit-for-a-large-request.cpp` | The three limits that count what a body takes, and their settings. **A failure:** the 400 and the 503, and the log line. **A test:** one item over the limit |
| Query a database | `query-a-database.cpp` | The common case of SQL: `jumper::SqlClient` and its awaiting form, values under names, rows as structs, a filter that is not always there, one connection for several statements |
| Handle a failure of the database | `handle-a-database-failure.cpp` | **A failure:** a duplicate key that becomes a 409, a statement with a time limit, and what the report says when no connection is free |
| Test code that uses the database | `test-against-a-database.cpp` | **A test:** a check with no database, a test database with the real migrations, work that leaves no row behind, and an edited migration that stops the start |
| Trace and measure work of your own | `trace-and-measure-your-own-work.cpp` | The common case of telemetry: what the starter records with no code, and a span, a counter and a duration of the program's own |
| Test what a request left behind | `test-what-was-traced-and-counted.cpp` | **A test:** the span and the duration of a request, a caller's trace that goes on. **A failure:** a collector that is not there |
| Report health | `report-health.cpp` | The common case of operations: the probes with no code, a health check of the program's own, and the settings that put it into readiness |
| Take a service out of traffic | `refuse-traffic-while-a-dependency-is-down.cpp` | **A failure:** a declared dependency is down, readiness answers 503, liveness stays 200, and the caller learns no reason |
| Change a log level while the service runs | `change-a-log-level-while-running.cpp` | **A test:** the one action of the management endpoints, what switches it on, and what a wrong call gets |
| Test a service over HTTP, in ten lines | `test-a-service-in-ten-lines.cpp` | **A test:** `jumper::TestApplication`: a free port, one component replaced, a call, and the log line of the handler |
| Test one layer alone | `test-a-slice.cpp` | **A test:** a shorter list of modules, and `provide` for what they need. **A failure:** a slice that lacks a component |
| Test two services together | `test-two-services-together.cpp` | **A test:** two applications in one process, a stand-in for a called service, and one trace across both |
| Keep a time and bytes in a struct | `keep-a-time-and-bytes.cpp` | A moment in time and raw bytes in a field list: one struct from a row and as JSON, a time in a query, both in settings. **A failure:** a time without an offset and bytes that are no Base64. **A test:** a struct that reads back |

- A program includes `<jumper/jumper.hpp>`: the five foundation modules in one include.
- A program that awaits also includes `<jumper/async/async.hpp>`, and lists `jumper::starters::async` in `main`.
- A program that serves routes also includes `<jumper/web/web.hpp>`, and lists `jumper::starters::web`. That header brings `<jumper/http/http.hpp>`
  and `<jumper/json/json.hpp>` with it. A program that only calls other services includes `<jumper/http/http.hpp>` and lists `jumper::starters::http_client`.
- A program that uses a database includes `<jumper/sql/sql.hpp>` and the header of its driver, `<jumper/postgres/postgres.hpp>`, and lists
  `jumper::starters::sql` and `jumper::starters::postgres`. With `<jumper/migrate/migrate.hpp>` and `jumper::starters::migrate`, the start applies the SQL files
  in `db/migration`. Only the author of a driver includes `<jumper/sql/driver.hpp>`.
- A program that sends traces and metrics includes `<jumper/telemetry/telemetry.hpp>` and lists `jumper::starters::telemetry`. A program that
  serves the probes and the other management endpoints includes `<jumper/ops/ops.hpp>` and lists `jumper::starters::ops`.
- A test includes `<jumper/test/test.hpp>` and builds a `jumper::TestApplication` from the list of `main`. It needs no test framework and brings none.
- `shop/` is the domain that the examples share. It includes no `jumper` header (P-02). Its field lists sit beside it, in `shop_fields.hpp`.
- `sketches/` holds the short sketches from which the headers were derived (AG-01), one file for each module.
- `wrong/` holds one file for each likely mistake. Each must fail to compile, in the line that ends with `// wrong`, with the words of its first
  line (AG-06). `wrong/check.py` tests that.
- `checks/` holds five build checks: the headers beside everyday global names and the `min` and `max` macros, the domain without the framework,
  what a field does with a moment in time that its type cannot hold exactly, which structs a row of a database fills, and a field list that is handed over by reference.

`scripts/check.sh fast` type-checks every file here against the public headers. Nothing is linked, because no module is built yet. So the examples
compile, and they do not run yet.
