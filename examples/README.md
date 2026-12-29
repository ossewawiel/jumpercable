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

- A program includes `<jumper/jumper.hpp>`: the five foundation modules in one include.
- A program that awaits also includes `<jumper/async/async.hpp>`, and lists `jumper::starters::async` in `main`.
- A program that serves routes also includes `<jumper/web/web.hpp>`, and lists `jumper::starters::web`. That header brings `<jumper/http/http.hpp>`
  and `<jumper/json/json.hpp>` with it. A program that only calls other services includes `<jumper/http/http.hpp>` and lists `jumper::starters::http_client`.
- `shop/` is the domain that the examples share. It includes no `jumper` header (P-02). Its field lists sit beside it, in `shop_fields.hpp`.
- `sketches/` holds the short sketches from which the headers were derived (AG-01), one file for each module.
- `wrong/` holds one file for each likely mistake. Each must fail to compile, in the line that ends with `// wrong`, with the words of its first
  line (AG-06). `wrong/check.py` tests that.
- `checks/` holds two build checks: the headers beside everyday global names and the `min` and `max` macros, and the domain without the framework.

`scripts/check.sh fast` type-checks every file here against the public headers. Nothing is linked, because no module is built yet. So the examples
compile, and they do not run yet.
