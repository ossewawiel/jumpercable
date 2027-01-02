# 07. Decisions

Status: every design question from before the headers is closed. Of the records of the first headers, D-38, D-39, D-40, D-41, D-43, D-44 and D-45 are
closed in part, and D-37, D-42, D-46 and D-47 are still proposals. Of those of jumper-async, D-48 to D-52, D-54, D-56 and D-57 are closed in part,
and D-53 and D-55 are still proposals. Of those of the web modules, D-58 to D-64 and D-66 are closed in part, and D-65 is still a proposal. Those
of the data modules, D-67, D-68 and D-70 to D-74 are closed in part, and D-69 is still a proposal. Those of the operations and test
modules, D-75 to D-82, D-83 on a time and bytes, and D-84 on what follows after the thin slice are closed: see section 1. D-85 to D-90, on the header changes
after the thin slice, are proposals. This file is the index.
Each decision has one record in `docs/adr/`, with the owner's words, the reason, what it rules out and what would reopen it. Only the owner closes or
reopens a decision.

## 1. Closed

| ID | Question | Answer |
|---|---|---|
| [D-01](../adr/D-01-own-runtime-or-userver.md) | Own runtime, or userver? | Our own runtime, on Asio |
| [D-02](../adr/D-02-which-platforms-from-the-first-day.md) | Which platforms from the first day? | Windows and Linux, both fully supported |
| [D-03](../adr/D-03-who-is-it-for-first.md) | Who is it for first? | Own projects first, then C++ houses, then agents starting new services |
| [D-04](../adr/D-04-where-do-type-descriptions-come-from.md) | Where do type descriptions come from? | A field list beside each type. Reflection later |
| [D-05](../adr/D-05-how-are-components-wired.md) | How are components wired? | A list that the compiler checks |
| [D-06](../adr/D-06-how-are-failures-reported.md) | How are failures reported? | Exceptions by default. A returned result when the caller must decide |
| [D-07](../adr/D-07-rust-behind-a-c-interface.md) | Rust behind a C interface? | No, for now |
| [D-08](../adr/D-08-how-does-a-user-query-data.md) | How does a user query data? | Plain SQL, then a check of every query, then a typed builder |
| [D-09](../adr/D-09-who-signs-public-headers.md) | Who signs public headers? | The owner signs risky headers. A fresh agent reviews the rest |
| [D-10](../adr/D-10-how-is-spending-controlled.md) | How is spending controlled? | A budget per release, with a hard stop |
| [D-11](../adr/D-11-how-old-a-compiler-and-c-version-must-it-accept.md) | How old a compiler and C++ version must it accept? | C++20 outside, C++23 inside, Visual Studio 2026 on Windows |
| [D-12](../adr/D-12-modules-or-headers.md) | Modules or headers? | Headers |
| [D-13](../adr/D-13-what-do-we-promise-on-upgrades.md) | What do we promise on upgrades? | Source compatibility within a major version |
| [D-14](../adr/D-14-names.md) | Names | Jumper is the family, Jumpercable its Spring Boot part |
| [D-15](../adr/D-15-how-are-starters-chosen.md) | How are starters chosen? | Linked, and named in `main` |
| [D-16](../adr/D-16-which-libraries-sit-behind-our-own-interfaces.md) | Which libraries sit behind our own interfaces? | The first choices in `research/02`, section 4, confirmed by the thin slice |
| [D-17](../adr/D-17-licence.md) | Licence | Apache-2.0 with the LLVM exception |
| [D-19](../adr/D-19-who-owns-jumpercable.md) | Who owns Jumpercable? | The owner, as a person |
| [D-20](../adr/D-20-which-other-coding-agents-do-we-test.md) | Which other coding agents do we test? | One from another vendor in every release gate |
| [D-21](../adr/D-21-when-is-the-outside-security-audit.md) | When is the outside security audit? | Before 1.0, with the report public and its cost in the 1.0 budget |
| [D-22](../adr/D-22-is-a-transaction-a-visible-handle.md) | Is a transaction a visible handle? | Yes. The caller passes it along |
| [D-23](../adr/D-23-a-test-lane-on-c-26.md) | A test lane on C++26? | Yes, for testing only |
| [D-24](../adr/D-24-when-does-the-repository-become-public.md) | When does the repository become public? | Before the thin slice, from a new repository with a clean history. The first answer was after it |
| [D-25](../adr/D-25-what-does-the-documentation-and-work-system-look.md) | What does the documentation and work system look like? | Lasting documents in files, daily work in GitHub Issues |
| [D-26](../adr/D-26-how-small-is-release-1.md) | How small is release 1? | One release per proof: 0.1, 0.2, 0.3, then 1.0 |
| [D-27](../adr/D-27-which-real-service-proves-it.md) | Which real service proves it? | timewarp, then a private GraphQL service, then a small private C++ service |
| [D-28](../adr/D-28-how-close-to-spring-do-names-stay.md) | How close to Spring do names stay? | A Spring name only for the same behaviour |
| [D-29](../adr/D-29-where-do-the-building-agents-run.md) | Where do the building agents run? | Claude's cloud builds, the owner's machine compares, GitHub tests |
| [D-30](../adr/D-30-what-does-asynchronous-code-look-like-to-a-user.md) | What does asynchronous code look like to a user? | Plain calls by default, `co_await` where many requests wait |
| [D-31](../adr/D-31-can-a-house-adopt-one-module-inside-its-existing.md) | Can a house adopt one module inside its existing program, or does Jumpercable own `main`? | Both. Guest mode leads to a full port |
| [D-32](../adr/D-32-which-database-comes-first.md) | Which database comes first? | PostgreSQL, then MariaDB |
| [D-33](../adr/D-33-is-graphql-part-of-the-first-releases.md) | Is GraphQL part of the first releases? | Read-only, as an add-on for proof 2 |
| [D-34](../adr/D-34-when-the-old-code-has-a-bug-what-does-an-accurat.md) | When the old code has a bug, what does an accurate port do? | Copy it first and fix it after. Security holes at once |
| [D-35](../adr/D-35-when-is-jumpercable-functionally-complete.md) | When is Jumpercable functionally complete? | When a real application exercises every kept Spring feature |
| [D-36](../adr/D-36-which-error-format-must-a-port-match.md) | Which error format must a port match? | The standard format, `application/problem+json` |
| [D-75](../adr/D-75-how-does-code-make-a-span-and-a-metric-of-its-own.md) | How does code make a span and a metric of its own? | A span is the scope of its code, with one form for plain code and one for a task, and no span in a variable. A counter and a histogram, and no timer. Names are texts in quotes that the compiler checks |
| [D-76](../adr/D-76-which-names-and-settings-does-telemetry-use-and-what-does-it-send.md) | Which names and settings does telemetry use, and what does it send? | OpenTelemetry's stable names, and its environment variables as the settings. Its defaults too: every trace is sampled. No query, no caller's address, no text of a fault, and no endpoint shown whole. A wrong value stops the start. A list of propagators with `tracecontext` is followed with one warning |
| [D-77](../adr/D-77-what-does-telemetry-do-when-nobody-takes-its-data-and-whose-trace-does-it-trust.md) | What does telemetry do when nobody takes its data, and whose trace does it trust? | Drop at once and count. Send the metrics and the spans once at the stop, with a tenth of a second in reserve. Follow the caller's trace by default, as Spring Boot does: `jumper.telemetry.follow-caller: false` starts a new trace for every request |
| [D-78](../adr/D-78-what-is-a-health-check-and-what-do-liveness-and-readiness-answer.md) | What is a health check, and what do liveness and readiness answer? | The two states of the application. Liveness never runs a check. Readiness follows the checks that Spring Boot's setting names. A check runs on the plain pool, one run at a time, with a time limit, and shows a code and never a text. While no thread of the pool is free, the check keeps its last answer for 30 s. jumper-sql gives the check `db` |
| [D-79](../adr/D-79-what-is-open-on-the-management-endpoints-and-who-may-call-them.md) | What is open on the management endpoints, and who may call them? | Only `health`. One port: `management.server.port` and `management.server.address` stop the start. The log level is read-only until a setting allows the change. `*` is refused. The owner signs `ops.hpp` and `telemetry.hpp` |
| [D-80](../adr/D-80-which-management-endpoints-does-0-1-have-and-what-do-they-answer.md) | Which management endpoints does 0.1 have, and what do they answer? | `health`, `info`, `loggers`, `metrics` and `conditions`, at Spring Boot's paths with its JSON, which the header shows whole. OpenTelemetry's metric names |
| [D-81](../adr/D-81-what-does-a-test-get-from-jumper-test.md) | What does a test get from jumper-test? | `jumper::TestApplication`: an application with a free port, a client, and a record of log lines, spans and sums. `app.request` makes a request with the application's address. A failed start names its faults in `what()`. A slice is a shorter list. No test framework |
| [D-82](../adr/D-82-what-is-not-in-the-operations-and-test-headers-and-what-do-they-need.md) | What is not in the operations and test headers, and what do they need? | Seven sentences in signed headers, which the owner signed: `sql.hpp`, `config.hpp`, `web.hpp`, `log.hpp`, and two sentences of the compiler in `container.hpp` and `app.hpp`. Nothing else there changes. 26 things are left out, each with what a user does today |
| [D-83](../adr/D-83-how-does-a-struct-hold-a-moment-in-time-and-raw-bytes.md) | How does a struct hold a moment in time and raw bytes? | `std::chrono::system_clock::time_point` as RFC 3339 text, and `std::vector<std::byte>` as Base64. No date yet. Digits below a microsecond are cut off, and nothing is rounded |
| [D-84](../adr/D-84-what-follows-after-the-thin-slice.md) | What follows after the thin slice? | Go on. Repair the headers and measure again before step 7. A budget in two parts, the first up to the fifth module |

## 2. Waiting for the owner

| Open | Who | Due |
|---|---|---|
| The other points of D-37 to D-47. The four headers that follow them are signed | The owner | Before step 7 builds them |
| Trademark search for "Jumper" and "Jumpercable" (D-18). The first check is done | The owner | No date is set. The repository opens without waiting for it (D-24) |
| The other points of D-48 to D-57. The headers that follow them are signed | The owner | Before step 7 builds them |
| The other points of D-58 to D-66. The headers that follow them are signed | The owner | Before step 7 builds them |
| The other points of D-67 to D-74. The headers of jumper-sql are signed | The owner | Before step 7 builds them |

Issue #14 proposed these records on 2026-12-28, with the headers of stage 1. The owner signed the headers. These two are still proposals:

| ID | Question | Recommended |
|---|---|---|
| [D-53](../adr/D-53-which-threads-run-what-and-which-may-wait-for-which.md) | Which threads run what, and which may wait for which? | Event loops, a blocking pool and a plain pool. The waits go one way, and the other way is refused with a code |
| [D-55](../adr/D-55-how-does-something-outside-the-library-end-a-wait.md) | How does something outside the library end a wait? | `jumper::Completion<T>`: a shared handle, one value, no failure |

Stage 2 of issue #14 proposed D-58 to D-66 on 2026-12-28, with the headers of jumper-web, jumper-http and jumper-json. The owner signed the headers
on 2026-12-29. This one is still a proposal:

| ID | Question | Recommended |
|---|---|---|
| [D-65](../adr/D-65-does-jumper-net-have-a-public-header-in-0-1.md) | Does jumper-net have a public header in 0.1? | No. D-54 binds its builder |

Stage 1 of issue #1 proposed D-67 to D-74 on 2026-12-29, with the headers of jumper-sql, jumper-postgres and jumper-migrate. The owner signed
the two headers of jumper-sql the same day. `docs/research/08-data-access-facts.md` has the facts. This one is still a proposal:

| ID | Question | Recommended |
|---|---|---|
| [D-69](../adr/D-69-what-is-a-row-and-what-is-a-value.md) | What is a row, and what is a value? | A struct by the names of its fields, one value, or a row function. Nothing is converted, and a result is checked once. The C++ type of a whole number decides its width. Every session counts in UTC. A field list holds a time and bytes with D-83 |

Issue #26 proposed D-85 to D-90 on 2027-01-02, with the header changes after the thin slice that D-84 allowed it to prepare. Each changes a signed
header, so the owner sees the exact words in its record before signing (D-09). All six are proposals:

| ID | Question | Recommended |
|---|---|---|
| [D-85](../adr/D-85-how-many-threads-does-the-plain-pool-have-by-default.md) | How many threads does the plain pool have by default? | 20 for each processor that the program may use, 200 at most, and a queue of 1000. Measured on one CPU only |
| [D-86](../adr/D-86-what-may-a-driver-keep-and-which-thread-calls-a-session.md) | What may a driver keep, what is a session reset to, and which thread calls a session? | A reset keeps what the driver prepared, at most 256 statements. After a `prepare` of a caller it is the whole `discard all`. The header no longer promises one event loop for a session, and the pool stays as it is until a complete form is measured |
| [D-87](../adr/D-87-what-keeps-large-requests-and-answers-out-of-memory.md) | What keeps large requests and answers out of memory? | 8MB for all request bodies together, counted as the bytes arrive, with 64 bytes for each item of a list, then 503 with `retry-after`. 10,000 items in the lists of one body, then 400. 10MB for the answer to a statement, with 64 bytes for each column. 8MB of texts in the span queue |
| [D-88](../adr/D-88-how-does-a-starter-check-its-settings-before-anything-is-built.md) | How does a starter check its settings before anything is built? | `starter.check(jumper::deps<Settings>{}, function)`: bound settings in, faults out, also in `--jumper-check` |
| [D-89](../adr/D-89-how-does-a-field-stay-out-of-json-when-it-is-empty.md) | How does a field stay out of JSON when it is empty? | The mark `omit_empty`, for a `std::optional`, a text and a list. On a text or a list it is Jackson's `NON_EMPTY`, and on a `std::optional` its `NON_NULL` |
| [D-90](../adr/D-90-how-does-the-library-reach-the-inside-of-three-public-classes.md) | How does the library reach the inside of three public classes? | A function `state()` "for the library" in `Config` and `TaskScope`, and `jumper::run` as a friend of `Application` |

These records are closed in part. The owner decided these points on 2026-12-28, and those of D-58 to D-74 on
2026-12-29 and 2026-12-30. The record says what is still a proposal:

| ID | Question | Decided |
|---|---|---|
| [D-38](../adr/D-38-how-is-a-field-list-written.md) | How is a field list written: names, rules, and two lists for one struct? | Two lists for one struct are found at the start |
| [D-39](../adr/D-39-how-does-a-program-read-its-settings.md) | How does a program read its settings? | A misspelt environment variable is ignored |
| [D-40](../adr/D-40-how-does-a-module-name-what-a-constructor-takes.md) | How does a module name what a constructor takes, and what may a tag do? | Some faults show only after the first repair |
| [D-41](../adr/D-41-what-may-a-condition-ask-and-who-may-use-one.md) | What may a condition ask, and who may use one? | `off`, `no` and `0` count as false. Settings and profiles may switch a user's own component. Two defaults for one type stop the start |
| [D-43](../adr/D-43-how-does-a-component-take-part-in-start-and-stop.md) | How does a component take part in start and stop? | 8 seconds for the whole stop, and each program can change it. When a component refuses to stop, our own program reports it and ends. Inside another program it stays in memory |
| [D-44](../adr/D-44-are-events-part-of-the-first-headers.md) | Are events part of the first headers? | Yes, with a test: APP-07 is in 0.1 |
| [D-45](../adr/D-45-how-does-code-get-a-logger.md) | How does code get a logger? | Log lines go to the standard output only, in 0.1 |
| [D-48](../adr/D-48-what-is-an-awaiting-function-and-what-may-it-take.md) | What is an awaiting function, and what may it take? | No marks for Clang on the task type. TL-11 has new wording |
| [D-49](../adr/D-49-who-owns-work-that-nobody-awaits.md) | Who owns work that nobody awaits? | A scope that is destroyed while its tasks still run logs a warning and waits |
| [D-50](../adr/D-50-how-does-a-stop-wait-for-awaiting-work.md) | How does a stop wait for awaiting work? | Work that refuses to stop is reported by the name of its component, and what it uses stays alive. APP-03 has new wording |
| [D-51](../adr/D-51-what-is-the-request-context-and-what-is-a-cancellation.md) | What is the request context, and what is a cancellation? | A cancellation is no `std::exception` |
| [D-52](../adr/D-52-how-is-time-a-component.md) | How is time a component? | `jumper::TestClock` is in jumper-base |
| [D-54](../adr/D-54-what-is-not-in-jumper-async-yet.md) | What is not in jumper-async yet, and how does a web server stand on it? | A growing group of tasks, a limit on running tasks, a repeating task and a new trace wait until after 0.1 |
| [D-56](../adr/D-56-how-does-one-function-own-tasks-that-it-cannot-count.md) | How does one awaiting function own tasks that it cannot count, and who won? | `jumper::TaskGroup` waits until after 0.1. In `jumper::first`, the first in the list wins a tie, and the result of a loser is thrown away |
| [D-57](../adr/D-57-which-names-does-jumper-async-keep.md) | Which names does jumper-async keep? | `EventLoops`, `TaskScope`, `Completion` and `plain_handler` |
| [D-58](../adr/D-58-how-is-a-route-written-and-what-does-a-wrong-handler-say.md) | How is a route written, and what does a wrong handler say? | In 0.1, `--jumper-check` does not see two routes with one path. The start reports them |
| [D-59](../adr/D-59-what-does-a-handler-take-and-return.md) | What does a handler take and return, and what becomes of a value that a stranger sent? | 406 comes before the handler runs, for a route that returns a struct |
| [D-60](../adr/D-60-what-does-a-refused-or-failed-request-look-like.md) | What does a refused or failed request look like on the wire? | Every refused value stands in `errors`, with `field` and `rule` |
| [D-61](../adr/D-61-what-is-a-middleware.md) | What is a middleware, and what does it see of a failure? | A forgotten middleware stops the start. `container.hpp` and `app.hpp` tell the start where to look (issue #2) |
| [D-62](../adr/D-62-how-does-a-struct-become-json-and-what-does-the-reader-refuse.md) | How does a struct become JSON, and what does the reader refuse? | `\u0000` in a text is refused |
| [D-63](../adr/D-63-what-are-a-request-and-a-response-and-how-does-a-service-call-another.md) | What are a request and a response, and how does a service call another one? | Every status is an answer, and none throws |
| [D-64](../adr/D-64-what-does-the-server-refuse-and-limit-by-default.md) | What does the server refuse and limit by default? | A caller that hangs up ends its request. The five default limits, and a refused `;` in a path |
| [D-66](../adr/D-66-what-is-not-in-the-web-headers-and-what-do-they-need-from-the-foundation.md) | What is not in the web headers, and what do they need from the foundation? | `json_name` in `describe.hpp`. Four judge cases move to the list of stricter answers |
| [D-67](../adr/D-67-how-does-a-user-run-sql.md) | How does a user run SQL? | `single()` and `optional()` keep their names, although a null value is treated in another way than in Spring |
| [D-68](../adr/D-68-how-do-the-text-and-the-values-of-a-statement-stay-apart.md) | How do the text and the values of a statement stay apart? | A `param` that the text does not name is a fault |
| [D-70](../adr/D-70-what-does-a-failure-of-the-database-look-like-and-what-is-the-pool.md) | What does a failure of the database look like, and what is the pool? | The settings of the pool keep the word `hikari`. `set` through the client is refused |
| [D-71](../adr/D-71-what-of-a-transaction-is-in-jumper-sql-now.md) | What of a transaction is in jumper-sql now? | A kept connection with `begin` and `commit` as statements in 0.1. After a failure, only `rollback` |
| [D-72](../adr/D-72-what-does-the-author-of-a-driver-write.md) | What does the author of a driver write? | A plain-text password goes only to a server that was checked, or to this computer. Only the settings of the program decide a connection: `PGPASSWORD` and its like are ignored, and with `PGSERVICE` set the program does not start |
| [D-73](../adr/D-73-how-do-migrations-run.md) | How do migrations run? | Flyway's own table and rules |
| [D-74](../adr/D-74-what-is-not-in-the-data-headers-and-what-do-they-need.md) | What is not in the data headers, and what do they need? | A change to `describe.hpp` could be prepared, for a time and bytes. The owner signed it on 2026-12-30 (D-83) |

## 3. Assumptions to attack

None of these is proven. The planning phase and the thin slice should try to break them first.

1. Teams with C++ code want a framework, and not eight libraries of their own choice. That houses leave C++ for another platform is an assumption here, and so is that such a house would choose Jumpercable.
2. Spring's behaviour contracts are the right ones for C++ users who have never used Spring.
3. One owner can sign headers as fast as agents produce them.
4. Visible decorators are acceptable in place of one-line annotations.
5. A container and a condition engine can stay small enough to keep the footprint claim.
6. Agents write safe asynchronous C++ when the library removes detached work. No study tests this.
