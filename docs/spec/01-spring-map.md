# 01. Map from Spring to Jumpercable

Status: interrogated 2026-12-24. Behaviour source: `research/01`. The section column points into that file.

## 1. How to use this map

Spring's documented behaviour is the default. When a contract in `03-contracts.md` is silent, do what the Spring
reference documents, and add the missing contract. Each row carries one verdict:

| Verdict | Meaning | Naming rule |
|---|---|---|
| Keep | The observable behaviour is the same | Use Spring's term |
| Change | The need is the same and the behaviour differs | Use a new term, and list it in the "differs from Spring" page |
| Drop | Not offered | The documentation names the replacement |

The owner closed the naming rule in D-28. It protects agents. A model already knows what `@Transactional` does. If our `transactional` behaved
differently, the agent would write code from memory and the compiler would accept it.

## 2. Core

| Spring | Section | Verdict | Jumpercable |
|---|---|---|---|
| `BeanRegistrar`, `@Bean` | 3.1 | Keep | Explicit registration in ordinary C++ functions |
| `@ComponentScan`, stereotypes | 3.1 | Drop | Nothing registers itself. A module function lists its components |
| Constructor injection | 3.1 | Keep | The only injection form |
| Field and setter injection | 3.1 | Drop | Constructor injection |
| `@Qualifier`, `@Primary` | 3.1 | Change | A qualifier is a type tag. Two candidates without a tag are an error; no implicit winner |
| Singleton scope | 3.2 | Keep | Default |
| Prototype scope | 3.2 | Change | Inject a factory. The caller owns the result |
| Request and session scope | 3.2 | Change | Request data travels in the context carrier, not in the container |
| `@PostConstruct`, `@PreDestroy` | 3.2 | Drop | Constructor and destructor |
| `SmartLifecycle` phases | 3.2, 3.6 | Keep | Phased start and stop. Destructors cannot say "stop accepting, then drain" |
| Auto-configuration, conditions | 3.3 | Keep | Conditions run at startup over linked modules. Order of evaluation never changes the result |
| Condition report | 3.3 | Keep | Always recorded, JSON first |
| Starters | 3.4 | Keep | One link target adds one capability |
| BOM | 3.4 | Change | A release pins sources, toolchain and flags together |
| `application.yaml`, environment, arguments | 3.5 | Keep | Same order of precedence, minus JNDI and servlet sources |
| Relaxed binding | 3.5 | Keep | Same mapping for environment variable names |
| Unknown configuration keys are ignored | 3.5 | Change | An unknown key under a known prefix is an error with a suggestion. An environment variable that nothing knows is ignored (CFG-04) |
| Profiles, profile groups | 3.5 | Keep | |
| `@ConfigurationProperties`, metadata JSON | 3.5 | Keep | One field description feeds binding, validation and metadata |
| `@RefreshScope` (Cloud) | 3.5 | Change | A typed snapshot value that updates. No component is rebuilt |
| Application events | 3.6 | Keep | Synchronous by default, typed, listed in the wiring graph |
| Graceful shutdown, availability states | 3.6 | Keep | |
| AOP proxies, AspectJ | 3.10 | Drop | Decorators composed in source |
| SpEL | 3.19 | Drop | Typed predicates and callables |

## 3. Web

| Spring | Section | Verdict | Jumpercable |
|---|---|---|---|
| Functional routes | 3.7 | Keep | The main routing form |
| `@RestController` mappings | 3.7 | Change | Typed routes. The compiler checks path parameters and body types |
| Argument binding, content negotiation | 3.7 | Keep | JSON in release 1 |
| Bean Validation | 3.7 | Keep | The constraint names in common use. Constraints sit in the field description |
| `ProblemDetail` | 3.7 | Keep | The same members as Spring sends when its switch is on. The wording of `detail` is ours |
| Error format by default | 3.7 | Change | RFC 9457 on every framework error, with no switch. Spring sends an older JSON body, an HTML page or nothing unless the switch is on, and in some cases also then (D-36) |
| Interceptors and filters | 3.7 | Change | One ordered middleware chain in place of two mechanisms |
| Spring for GraphQL | | Keep, read-only at first, optional module | Built for proof 2 on cppgraphqlgen, behind our own interface. Our own engine later if needed (D-33) |
| API versioning | 3.7 | Keep | Tier 3 |
| WebFlux beside MVC | 3.18 | Change | One web module with two call styles: plain by default, `co_await` where needed (D-30) |
| `RestClient`, HTTP interface clients | 3.7 | Keep | A typed client. Generated clients from OpenAPI come in tier 3 |

## 4. Data

| Spring | Section | Verdict | Jumpercable |
|---|---|---|---|
| `JdbcClient` | 3.9 | Keep | A fluent, parameterised SQL client |
| JDBC driver interface | 3.9 | Change | C++ has no equivalent, so this spec defines one (`DATA` contracts) |
| `DataAccessException` hierarchy | 3.9 | Keep | A small set of error kinds. The vendor code is retained |
| Connection pool | 3.9 | Keep | |
| `@Transactional` | 3.8 | Change | `tx.execute(options, callable)`. The callable receives a handle, and nothing is thread-bound. See `TX` contracts |
| Propagation values | 3.8 | Keep | Release 1: `required`, `requires_new`, `mandatory`, `nested` |
| Rollback skips checked exceptions | 3.8 | Change | Every exception and every returned error rolls back |
| Repositories by method name | 3.9 | Drop | SQL files checked against a test database, then a typed query builder (D-08) |
| Spring Data JDBC aggregates | 3.9 | Keep | Tier 3 |
| Flyway, Liquibase | 3.9 | Keep | An embedded runner for versioned SQL files |

## 5. Security, operations, tests

| Spring | Section | Verdict | Jumpercable |
|---|---|---|---|
| Filter chain, first match wins | 3.11 | Keep | |
| One user chain disables every default | 3.11 | Change | Defaults are switched off by name, one at a time |
| Deny by default | 3.11 | Keep | An endpoint without a rule answers 401 or 403 |
| Method security | 3.11 | Change | A typed predicate passed to a decorator |
| OAuth2 resource server | 3.11 | Keep | Release 1 |
| OAuth2 login | 3.11 | Keep | Tier 3 |
| Actuator | 3.12 | Keep | Health groups, info, metrics, conditions, configuration, wiring, loggers |
| Heap dump, thread dump | 3.12 | Change | Task dump and a crash report |
| Micrometer Observation | 3.13 | Change | OpenTelemetry names and types directly |
| `@SpringBootTest` | 3.14 | Keep | Start the application on a random port with replaced components |
| Test slices | 3.14 | Keep | Start a named subset of modules |
| `@MockitoBean` | 3.14 | Change | Replace a component at registration. There is no patching at run time |
| Testcontainers, `@ServiceConnection` | 3.14 | Keep | |
| DevTools restart | 3.15 | Drop | Fast incremental builds. A build-time gate protects them |
| Initializr | 3.15 | Keep | `jumper new` |
| Ahead-of-time processing | 3.16 | Drop | The program is already native |
| `@Retryable`, `@ConcurrencyLimit` | 3.10 | Keep | Decorators |
| `@Cacheable` | 3.10, 3.17 | Change | A decorator with a typed key |
| `@Scheduled` | 3.17 | Keep | Adds a cluster lock, which core Spring does not have |
| Kafka and AMQP listeners | 3.17 | Keep | Tier 3 |

## 6. Traps that must not cross over

Each trap becomes an acceptance test in `03-contracts.md`.

| Trap in Spring | What a user sees | Our rule |
|---|---|---|
| Self-invocation | A method calls its neighbour on the same object, and no transaction starts | Decorators wrap callables, so the call site shows them |
| Checked exceptions commit | An `IOException` leaves half an order in the database | Any failure rolls back |
| `REQUIRES_NEW` pool deadlock | All threads hold one connection and wait for a second | The pool detects the pattern and fails with a code |
| Bean conditions depend on order | A bean appears or vanishes after an unrelated change | Conditions see the complete set of user components |
| A custom filter chain removes defaults | The team adds one rule, and the management endpoints open | Defaults go off by name |
| A misspelt key is ignored | `sever.port` does nothing, and the service listens on 8080 | Startup fails and suggests `server.port` |

## 7. Rows proposed with the foundation headers

Issue #13 proposed these rows. On 2026-12-28 the owner decided the main point of four of them:

- A property or a profile may switch a user's own component.
- `false`, `off`, `no` and `0` switch off a condition on a property.
- Two defaults for one type stop the start.
- The whole stop has 8 seconds, and each program can change that.

In those rows, `yields_to`, `wins_over` and `jumper.stop.delay` are still proposals. Every other row is a proposal too. A proposal is no rule until the
owner closes it. A row that is refused leaves this table again.

Issue #14 proposed the rows with the records D-49 to D-53, on 2026-12-28, with the headers of jumper-async, the request context and the clock.
The owner signed those headers the same day, and decided that a cancellation is no `std::exception`, that the test clock is in jumper-base, and
that the names are `EventLoops` and `TaskScope`.
Everything else in these rows is a proposal. A row with † describes Spring from the designer's memory of its reference documentation: `docs/research/01-spring-anatomy.md`
does not cover it yet. Check such a row against the documentation before the owner closes it.

| Spring | Section | Verdict | Jumpercable | Record |
|---|---|---|---|---|
| `@Min`, `@Max` | 3.7 | Change | `at_least(1)`, `at_most(99)`, both bounds allowed. `min` and `max` are macros of `<windows.h>` | D-38 |
| `@NotNull` | 3.7 | Change | `required`: some source must give the value. A C++ field is never null, so it keeps its default without the rule | D-38 |
| `Environment.getProperty`, `@Value` | 3.5 | Drop | A struct with a field list, bound to a prefix. No key is read by its name | D-39 |
| Keys that start with `spring.` | 3.5 | Change | The same key with `jumper.` as its first word: `jumper.profiles.active`. Every other key keeps its name | D-39 |
| `@Order`, `Ordered` | 3.1 | Change | A collection and the listeners come in the order in which their components were built. An interface that needs an order carries a number, and whoever takes the collection sorts by it | D-40 |
| `@Profile`, `@ConditionalOnProperty` on a user's own component | 3.3 | Keep | `.when(jumper::profile("dev"))`, `.when(jumper::property("key"))` | D-41 |
| The values that switch off `@ConditionalOnProperty` | 3.3 | Change | `jumper::property("key")` holds when the key is set and is not `false`, `off`, `no` or `0`, in small or capital letters, whatever the source. Spring compares with `false` only, ignoring capitals. In a YAML file an unquoted `off` or `no` is false there too, because the YAML reader turns it into false first. In the environment and on the command line `off` stays a text and counts as set | D-41 |
| `@ConditionalOnBean`, `@ConditionalOnMissingBean` on a user's own component | 3.3 | Change | Only a starter's component may ask about another component | D-41 |
| The order of auto-configurations, `@AutoConfigureBefore`, `@AutoConfigureAfter` | 3.3 | Change | `yields_to("other")` and `wins_over("other")` between two starters. Two defaults for one type without one of them stop the start | D-41 |
| `spring.autoconfigure.exclude` | 3.3 | Drop | Take the starter out of `main`. A starter has a switch only when its author gave it one | D-41 |
| Profile expressions: `!a`, `a & b`, `a \| b` | 3.5 | Change | `!jumper::profile("a")`. Two conditions mean "and". There is no "or" | D-41 |
| The phase of a `SmartLifecycle` is a number | 3.2, 3.6 | Change | Four phases with names, and one phase for each component | D-43 |
| `spring.lifecycle.timeout-per-shutdown-phase`, 30 seconds for each phase | 3.6 | Change | `jumper.stop.timeout`, 8 seconds for the whole stop, and `jumper.stop.delay` before it | D-43 |
| `ApplicationRunner`, `CommandLineRunner` | 3.6 | Change | `.on_start(&T::function)`. The application is ready after it has returned. In Spring the web server is up while the runners run. Here no port is open during the startup tasks, so a liveness probe gets no answer until jumper-ops opens a probe port before them (D-64) | D-43 |
| `AvailabilityChangeEvent.publish` | 3.6 | Change | `jumper::Availability::broken(reason)`. A component cannot set readiness in 0.1 | D-43 |
| A listener also hears events of a derived class | 3.6 | Change | A listener hears exactly the type that it names | D-44 |
| A static logger for each class | 3.13 | Change | A component takes a `jumper::Logger&` in its constructor, and gets one with the name of its class | D-45 |
| `{}` placeholders in a log message | 3.13 | Keep | The compiler counts them. `{name}` also makes the value a field of the line | D-45 |
| `@Async` on a method † | 3.17 | Drop | No work without an owner. A component holds a `jumper::TaskScope` and calls `scope.start(task)`. The scope ends its tasks before the component is destroyed | D-49 |
| `TaskExecutor.execute`, `AsyncTaskExecutor.submit` † | 3.17 | Drop | `jumper::EventLoops` has neither. Each name gives a sentence that points to `jumper::TaskScope` | D-49 |
| `spring.task.execution.shutdown.await-termination`: whether a stop waits for running tasks † | 3.17 | Change | It always waits. `TaskScope::stop` returns after its last task, and the limit of the stop ends the wait | D-49, D-50 |
| A `SmartLifecycle` that reports the end of its stop through a callback † | 3.2, 3.6 | Change | A stop function is plain, and returns when its work has ended. It may take the time that it has: `void stop(std::chrono::milliseconds limit)` | D-50 |
| `SecurityContextHolder`, `RequestContextHolder` and the MDC hold their data for each thread | 3.11, 3.13 | Change | `jumper::Context::current()` holds it for the work. It follows a task from wait to wait and onto the pools. A task of a scope starts with none, unless the caller hands its context on | D-51 |
| Thread interruption and `InterruptedException` † | 3.18 | Change | A wait throws `jumper::Cancelled`, which is no `std::exception`. A call that blocks is never interrupted | D-51 |
| A `java.time.Clock` that the program defines as a bean of its own † | 3.14 | Change | Every application has `jumper::Clock`. In a test, `jumper::TestClock` replaces it and also moves every wait | D-52 |
| The keys `spring.task.execution.*` † | 3.17 | Change | `jumper.async.loops`, `jumper.async.blocking.*`, `jumper.async.plain.*`. Two pools with two jobs, where Spring has one executor | D-53 |

Stage 2 of issue #14 proposed the rows with the records D-58 to D-66, on 2026-12-28, with the headers of jumper-web, jumper-http and jumper-json.
On 2026-12-29 the owner signed those headers and decided some of these points: the records D-58 to D-66 say which. Everything else in these rows
is a proposal. A row with † describes Spring from the designer's memory, as above. The rows that the first judge has measured
say so: `tests/acceptance/timewarp/answers/problem-details.json`.

| Spring | Section | Verdict | Jumpercable | Record |
|---|---|---|---|---|
| `@GetMapping("/orders/{id}")` on a method, `@RequestMapping` on a class | 3.7 | Change | `r.route<"GET /orders/{id}">(&OrderApi::find)` in `jumper::routes`. The route is a template argument, so the compiler checks the handler against it. There is no prefix for a class | D-58 |
| `@PathVariable Long id`, matched by name | 3.7 | Change | A `std::string` or a whole number, matched by its place in the route. A handler has no names that the compiler can read | D-58, D-59 |
| `@RequestBody`, `@Valid` | 3.7 | Keep | A struct with a field list as a parameter. The rules of the list are always checked | D-59 |
| `@RequestParam`, `@ModelAttribute` | 3.7 | Change | `jumper::Query<T>`: one struct with a field list for the whole query | D-59 |
| A list parameter reads `a,b` as two items † | 3.7 | Change | A list takes one item for each time the name comes. A comma stays in the value | D-59 |
| A parameter that comes twice, for a text | 3.7 | Keep | The values joined with `,`. Measured by the judge | D-59 |
| `ResponseEntity<T>` | 3.7 | Change | `jumper::Response{201}.with_header(...).with_json(value)`. One type for every status, and the same type that a client receives | D-59, D-63 |
| `Optional<T>` as a return value † | 3.7 | Change | An empty `std::optional` is 404. Spring answers 200 with an empty body | D-59 |
| 406 after the handler has run † | 3.7 | Change | 406 before the handler runs, for a route that returns a struct | D-59 |
| 405 with `Allow`, HEAD for a GET route, OPTIONS with `Allow` | 3.7 | Keep | The same. `Allow` lists the methods of the routes for 405, and adds HEAD and OPTIONS for OPTIONS. Measured by the judge | D-60 |
| Two handlers that match equally fail the request with 500 † | 3.7 | Change | They stop the start, with JUMPER-WEB-0002 | D-58 |
| A path with `..`, `//` or a slash at the end | 3.7 | Keep | 404. Measured by the judge | D-64 |
| `ProblemDetail`, `ErrorResponseException` | 3.7 | Keep | `jumper::Problem`, thrown or returned in a `jumper::Result` | D-60 |
| `MethodArgumentNotValidException`: the problem names no field by default | 3.7 | Change | The member `errors`, with `field` and `rule` for every value that was refused, and never the value (WEB-11) | D-60 |
| `@ExceptionHandler`, `@ControllerAdvice`, `@ResponseStatus` | 3.7 | Change | A middleware reads `Response::failure()` and answers. The domain throws its own types | D-61 |
| An uncaught exception of a time limit gives 500 † | 3.7 | Change | `jumper::DeadlineExceeded` from a handler gives 504 | D-60 |
| `Filter`, `HandlerInterceptor` | 3.7 | Change | `jumper::Middleware`, awaiting only. `next` returns an answer for a failure too | D-61 |
| `@Order` on a filter | 3.7 | Change | `int order() const noexcept` on the middleware | D-61 |
| `ObjectMapper` | 3.7 | Change | `jumper::to_json`, `jumper::from_json`. No object to configure | D-62 |
| An unknown member is ignored; the last of two members counts; a number is read into a text | 3.7 | Keep | The same. Measured by the judge | D-62 |
| Jackson reads `"5"` into a number, and `1.0` into a whole number † | 3.7 | Change | Both are faults | D-62 |
| `JsonNode` | 3.7 | Change | `jumper::Json`, for reading only | D-62 |
| `@JsonProperty("event_id")` | 3.7 | Change | `json_name{"event_id"}` in the field list. Without it a name is camelCase | D-66 |
| An enum as a word in JSON | 3.7 | Change | Not in 0.1: the field is a `std::string`, and the compiler says so | D-62, D-66 |
| `RestClient` throws for 4xx and 5xx | 3.7 | Change | Every status is an answer. The caller reads `status()` | D-63 |
| `RestClient` and `WebClient` | 3.7, 3.18 | Change | `jumper::HttpClient` and `jumper::AwaitingHttpClient`, with the same functions (D-30) | D-63 |
| `RestClient` follows redirects with some request factories † | 3.7 | Change | No redirect is followed | D-63 |
| `server.port`, `server.address`, `server.max-http-request-header-size` | 3.7 | Keep | The same keys and defaults | D-64 |
| No limit on a JSON body † | 3.7 | Change | `server.max-request-body-size`, 1MB, then 413 | D-64 |
| `server.tomcat.connection-timeout`, `server.tomcat.keep-alive-timeout` † | 3.7 | Change | `server.header-timeout`, `server.body-timeout`, `server.idle-timeout`, `server.answer-timeout`. A slow request gets 408 | D-64 |
| `spring.mvc.async.request-timeout`, and no limit for a plain handler † | 3.7 | Change | `server.request-timeout`, 30s, for every request, then 503 | D-64 |
| A limit can be switched off with `-1` † | 3.7 | Change | No limit can be switched off | D-64 |
| `server.forward-headers-strategy` † | 3.7 | Change | `server.trusted-proxies`: forwarded headers count only from an address in the list. Empty by default | D-64 |
| `server.shutdown=graceful` † | 3.6 | Keep | Always: the server lets requests finish within the time of the stop. There is no `immediate` | D-64 |
| A `;` in a path, and what follows it in that part, is cut off: `/summary;v=1` is `/summary`. Measured by the judge | 3.7 | Change | 400. A proxy and the server must not read one path in two ways | D-64 |
| `%2F` and a bad escape in a path give 400 from Tomcat itself, in its own format | 3.7 | Change | 400 as a problem. Measured by the judge, which lists the cases as stricter | D-64 |
| A bean of the type `Filter` is in the chain by itself | 3.7 | Change | `.as<jumper::Middleware>()` puts it there. Without it the start fails with JUMPER-WEB-0003. The code names four rare kinds of object that the start does not find | D-61 |
| A returned `ProblemDetail` or `ResponseEntity` with an error status commits a transaction: only an exception rolls back † | 3.7, 3.9 | Change | A returned `jumper::Problem` rolls back, as a thrown one does (TX-02). A returned `jumper::Response{409}` commits | D-60, D-61 |
| A handler runs to its end for a client that closed its connection † | 3.7 | Change | The request is cancelled, also when the client only ended its sending side, and no answer is sent (CTX-03) | D-64 |
| A line break in a query value, `%0A` † | 3.7 | Change | 400. A form with a text area is sent with POST | D-64 |
| `RestClient` has no time limit unless one is set † | 3.7 | Change | `jumper.http.client.timeout`, 10s | D-63 |
| The client keeps connections and uses them again † | 3.7 | Change | A connection for each call in 0.1 | D-63 |
| A controller without the web starter on the class path: the program starts and serves nothing † | 3.7 | Change | Routes without `jumper::starters::web` stop the start with JUMPER-CTR-0001 | D-58 |

Issue #1, stage 1, proposed these rows with the records D-67 to D-74, on 2026-12-29, with the headers of jumper-sql, jumper-postgres and
jumper-migrate. The owner signed the headers of jumper-sql the same day and decided some of these points then, and one of D-72 on 2026-12-30: the records say which. Everything else in
these rows is a proposal. The same day a fact checker read the code of Spring, HikariCP, Flyway and PostgreSQL at their
release tags: `docs/research/08-data-access-facts.md` has what was read, with its links. A row cites it as 08 with the number of a fact.
A row with † is still from the designer's memory. Check such a row before the owner closes it.

| Spring | Section | Verdict | Jumpercable | Record |
|---|---|---|---|---|
| `JdbcClient`: `sql`, `param`, `paramSource`, `query`, `list`, `single`, `optional`, `update` (08, S-1, S-2) | 3.9 | Keep | The same calls, with the same meaning, except where a row below says otherwise: `param_source` for `paramSource`. `jumper::SqlClient` in plain code, `jumper::AwaitingSqlClient` in awaiting code | D-67 |
| `single` throws for a null value, and `optional` is empty for one (08, S-2) | 3.9 | Change | The type says whether a null may come. `query<std::string>()` throws `JUMPER-SQL-0002` (`why` is `null`) for a null value with either call, so `optional()` is empty only when there is no row. `query<std::optional<std::string>>()` reads a null value as an empty one, also with `single()` | D-67 |
| `JdbcTemplate`: `query`, `queryForObject`, `update`, `execute` | 3.9 | Drop | One client. None of those calls compiles, and for `query`, `update` and `execute` the sentence gives the chain | D-67 |
| `sql(String)`: the text may be built while the program runs | 3.9 | Change | `jumper::Sql` is made from text in quotes only. A `std::string` does not compile (DATA-01) | D-68 |
| A value without a name, for `?` | 3.9 | Drop | Names only | D-68 |
| A filter that is not always there is joined as a `String` | 3.9 | Change | `jumper::Sql::when(condition, " and city = :city")`, and the value is given in every case | D-68 |
| A value whose name the text does not hold is passed over (08, S-5) | 3.9 | Change | A `param` whose name stands in no part of the text, on or off, is `JUMPER-SQL-0001`: a filter that was forgotten is found. `param_source` passes a field over, as Spring does | D-68 |
| A name without a value throws, unless no value at all was given: then the text goes to the database with its names (08, S-5) | 3.9 | Change | A name without a value is `JUMPER-SQL-0001` in every case, before anything is sent | D-68 |
| A collection for `in (:ids)` becomes a list of markers | 3.9 | Keep | A `std::vector` does the same. An empty one is `JUMPER-SQL-0001`: Spring sends `in ()`, and the database refuses it (08, S-4) | D-68 |
| `update()` for a statement that returns rows fails with PostgreSQL's driver † | 3.9 | Change | `update()` runs any statement and drops its rows. Its number is the rows that an `insert`, an `update` or a `delete` added, matched or removed | D-67 |
| `KeyHolder` for the id that the database made | 3.9 | Drop | `insert ... returning id`, and `.query<long long>().single()` | D-67 |
| A row becomes a class by the names of its columns. A property with setters and no column keeps its default, and a parameter of a constructor with no column throws (08, S-3) | 3.9 | Change | Every field needs its column. A fault names the column, the field and the struct (DATA-02), and is found once for a result, also with no row | D-69 |
| A column is converted to the type of the property where a conversion exists † | 3.9 | Change | Nothing is converted. A column of another kind is a fault, and the statement casts | D-69 |
| `LocalDate`, `LocalDateTime`, `UUID`, arrays and JSON as values | 3.9 | Change | Text in 0.1, with a cast in the statement. A moment in time is `std::chrono::system_clock::time_point` and `timestamptz` | D-69 |
| `setInt` sends `integer` and `setLong` sends `bigint`, with PostgreSQL's driver † | 3.9 | Keep | The C++ type decides: a whole number of at most 32 bits is `integer`, and a wider one is `bigint` | D-69 |
| A session has the time zone of the JVM, with PostgreSQL's driver † | 3.9 | Change | Every session counts in UTC, so a moment becomes the same day on every machine | D-69 |
| A failure is caught by its class: `DuplicateKeyException`. The class follows from the SQLSTATE (08, S-6) | 3.9 | Change | By its code: `error.code() == jumper::codes::duplicate_key`. The database's code is the detail `sqlstate` | D-70 |
| A broken reference, `23503` or `23001`, is a `DataIntegrityViolationException`, like every other broken rule (08, S-6) | 3.9 | Change | `broken_reference` is a kind of its own, for both codes (DATA-03) | D-70 |
| A value that the database cannot take, with a code that begins with `22`, is a `DataIntegrityViolationException` † | 3.9 | Change | `value_refused`, a code of its own. A handler answers 400 where it knows which value it is, and `sqlstate` tells the case | D-70 |
| `40001` is `CannotAcquireLockException`, `40P01` is `PessimisticLockingFailureException`, and `55P03` has no class of its own (08, S-6) | 3.9 | Change | `serialization_failure`, `deadlock` and `statement_timeout` | D-70 |
| A statement of a request whose client went away runs to its end † | 3.9 | Change | The database is asked to give it up (DATA-05) | D-70 |
| `JdbcTemplate.setQueryTimeout`, in seconds, and `spring.jdbc.template.query-timeout` | 3.9 | Change | `timeout(...)` on one statement. The limit of the request holds for every statement (CTX-05) | D-70 |
| `spring.datasource.url`, `username`, `password` (08, H-4) | 3.9 | Keep | `jumper.datasource.*`. The address is read with `jdbc:` before it and without. A user or a password inside the address is a fault | D-70 |
| `spring.datasource.hikari.maximum-pool-size`, 10, and `connection-timeout`, 30s (08, H-1) | 3.9 | Keep | `jumper.datasource.hikari.*`, with the same defaults. `connection-timeout` is also the limit for opening one connection. The owner decided on 2026-12-29 that the word `hikari` stays | D-70 |
| HikariCP opens one connection when the pool is made, and fills the pool in the background (08, H-2) | 3.9 | Change | One at the start, the others when they are needed. One that nobody used for 10 minutes is closed | D-70 |
| The pool is made when the first connection is asked for, so a service that asks for none at its start starts without its database (08, H-2) | 3.9 | Change | Every start without a database fails, with `JUMPER-SQL-0015` | D-70 |
| The other settings of HikariCP | 3.9 | Drop | Not in 0.1 | D-74 |
| `TransactionTemplate` and `@Transactional`, in 0.1 | 3.8 | Change | Until jumper-tx: `db.connection()`, with `begin` and `commit` as statements. A connection that comes back with a transaction open is undone | D-71 |
| `commit()` of a transaction that failed returns normally with PostgreSQL's driver, and nothing is saved (08, P-10) | 3.8 | Change | On a kept connection whose transaction failed, every statement but `rollback` throws `JUMPER-SQL-0004`, and is not sent | D-71 |
| `spring.flyway.enabled`, and `spring.flyway.locations` with `classpath:db/migration` (08, F-18) | 3.9 | Change | `jumper.flyway.enabled`, and `jumper.flyway.locations` with `db/migration`: a folder on the disk. `filesystem:` is read, `classpath:` is a fault | D-73 |
| Flyway's table `flyway_schema_history`, its checksum and its lock (08, F-3, F-7, F-9) | 3.9 | Keep | The same table, the same checksum and the same lock. A database of a Spring service goes on, and a Flyway that runs at the same moment is kept out. Decided by the owner on 2026-12-29 | D-73 |
| Flyway reads rows of the types `SCHEMA`, `BASELINE`, `DELETE`, `JDBC` and `SQL_BASELINE` (08, F-6) | 3.9 | Keep | Each is read as Flyway reads it, and no row is changed. The library writes rows of the type `SQL` only | D-73 |
| A changed file, a file that is gone, a new file below the highest version, and a failed row each stop Flyway. A version above every file does not (08, F-16) | 3.9 | Keep | The same | D-73 |
| Flyway tries for its lock once a second, 50 times (08, F-10) | 3.9 | Keep | The same. Then the start fails with `JUMPER-MIGRATE-0009` | D-73 |
| Flyway goes on without a location that is not there (08, F-15) | 3.9 | Change | It stops the start, and the fault gives the whole path | D-73 |
| Flyway passes over a file whose name does not fit (08, F-15) | 3.9 | Change | A `.sql` file in the folder that is no versioned migration stops the start | D-73 |
| Flyway replaces `${name}` in a file (08, F-17) | 3.9 | Drop | No word is replaced. A file that is about to run and holds `${` stops the start | D-73 |
| Flyway saves a file and its row one after the other, on two connections, by default (08, F-12) | 3.9 | Change | One transaction on one connection: a file that fails leaves nothing, and no change is without its row | D-73 |
| Flyway runs a file with `create index concurrently` outside a transaction (08, F-13) | 3.9 | Drop | Not in 0.1. The statement fails in the database, and the start stops | D-73 |
| Repeatable and undo migrations, callbacks, a baseline, settings for one script | 3.9 | Drop | Not in 0.1. Such a file stops the start, and is never passed over | D-73 |
| PostgreSQL's JDBC driver uses `sslmode=prefer` unless the address says otherwise (08, P-1) | 3.9 | Keep | The same default | D-72 |
| The password goes as plain text when the server asks for it: PostgreSQL's client library does so (08, P-2), and its JDBC driver too † | 3.9 | Change | Only with `sslmode=verify-full`, or to this computer. Decided by the owner on 2026-12-29 | D-72 |
| The address, the user and the password of a connection come from the settings † | 3.9 | Keep | The same, and nothing beside them: no variable of the environment that PostgreSQL's client library reads decides a connection (08, P-3). `PGSERVICE` set is a fault | D-72 |

Issue #1, stage 2, proposed these rows with the records D-75 to D-82, on 2026-12-29, with the headers of jumper-telemetry, jumper-ops
and jumper-test. The owner closed those records on 2026-12-30, so every row is decided. Four fact checkers read the pages of OpenTelemetry, W3C and Spring Boot 4 the same day:
`docs/research/09-operations-and-test-facts.md` has what was read, with its links. A row cites it as 09 with the number of a fact.
A row with † is still from the designer's memory. Check such a claim before somebody builds on it.

| Spring | Section | Verdict | Jumpercable | Record |
|---|---|---|---|---|
| `Observation` and `@Observed` around a method † | 3.13 | Change | `telemetry.span("name", code)`, and the same with a task. No mark on a method | D-75 |
| A span that is started and ended by hand † | 3.13 | Drop | Not in 0.1. A span is the scope of its code | D-75 |
| Micrometer's `Timer` † | 3.13 | Change | `jumper::Histogram` with the unit `s`, and `record` with a duration (09, SC-12) | D-75 |
| Micrometer's `Counter.increment()` † | 3.13 | Change | `counter.add()` | D-75 |
| Micrometer's `Gauge` † | 3.13 | Drop | Not in 0.1 | D-75 |
| A tag with any text as its key and value † | 3.13 | Change | The name of an attribute is a text in quotes, checked by the compiler | D-75 |
| `http.server.requests` as the metric of a request, and OpenTelemetry's names as an option since 4.2 (09, AC-33) | 3.13 | Change | `http.server.request.duration` and the other stable names, always | D-76 |
| `management.tracing.sampling.probability`, a tenth by default (09, AC-39) | 3.13 | Change | `otel.traces.sampler` and `otel.traces.sampler.arg`. Everything is sampled unless the caller says no | D-76 |
| `management.opentelemetry.*` and `management.otlp.*` (09, AC-41) | 3.13 | Change | OpenTelemetry's own names, as `otel.*` | D-76 |
| A part of the `OTEL_` variables is mapped to Spring Boot's settings (09, AC-42) | 3.13 | Change | Each variable is the setting itself | D-76 |
| A log line carries `traceId` and `spanId` (09, AC-40) | 3.13 | Change | `trace_id` and `span_id` (D-45; 09, SC-26) | D-76 |
| B3 headers are read beside W3C (09, AC-43) | 3.13 | Drop | W3C only | D-76 |
| Log lines over OTLP † | 3.13 | Drop | Not in 0.1 | D-76 |
| Baggage † | 3.13 | Drop | Not in 0.1. `otel.propagators` with `baggage` beside `tracecontext` gives one warning at the start | D-76 |
| A method that the server does not know is a tag as sent † | 3.13 | Change | `_OTHER`, and a span name that begins with `HTTP` (09, SC-7) | D-76 |
| A span processor with a queue; what is dropped is not counted in a documented place † | 3.13 | Change | A counted drop, with a reason: `Telemetry::dropped_spans()` and `jumper.telemetry.span.dropped` | D-77 |
| An exporter over TLS † | 3.13 | Drop | Not in 0.1. An address with `https` stops the start | D-77 |
| W3C `traceparent` and `tracestate` are passed on (09, AC-43) | 3.13 | Keep | The same | D-77 |
| The trace of a caller is followed, with its flag "sampled" † | 3.13 | Keep | The same by default. `jumper.telemetry.follow-caller: false` starts a new trace for every request | D-77 |
| `OTEL_PROPAGATORS` with names that the program does not have † | 3.13 | Change | A list with `tracecontext` is followed, with one warning that names the rest. A list without it stops the start | D-77 |
| The groups `liveness` and `readiness`, on by default, each with its own state (09, AC-16) | 3.12 | Keep | The same paths, the same statuses, the same codes | D-78 |
| `management.endpoint.health.group.readiness.include` (09, AC-17) | 3.12 | Change | The same key and the same default. A list without `readinessState` stops the start | D-78 |
| `management.endpoint.health.group.liveness.include` (09, AC-17) | 3.12 | Drop | No such setting. Liveness never includes a check (OPS-01) | D-78 |
| `HealthIndicator`, named by its component (09, AC-20) | 3.12 | Change | `jumper::HealthCheck`, named by its `name()` | D-78 |
| An indicator that throws: `DOWN` only with the usual base class, and the message of the exception as a detail (09, AC-21) | 3.12 | Change | Always `DOWN`. The detail is a code or one word, never a text | D-78 |
| Indicators run one after another, with no time limit and no cache (09, AC-22, AC-23, AC-24) | 3.12 | Change | Side by side on the plain pool, 2 s each, one run at a time. An answer is used again for 1 s, and for at most 30 s while no thread of the pool is free | D-78 |
| The indicator `db` with no code, with details of the database (09, AC-19) | 3.12 | Change | The check `db` from jumper-sql when `ops` is listed. No details | D-78 |
| `management.health.db.enabled` (09, R2-8 †) | 3.12 | Keep | The same | D-78 |
| Groups of the user's own, and a path for a group on the main port † | 3.12 | Drop | Not in 0.1 | D-78 |
| `show-details: when-authorized` (09, AC-13) | 3.12 | Drop | Not in 0.1: there is no login. `never` and `always` | D-78 |
| Only `health` is exposed by default (09, AC-1) | 3.12 | Keep | The same | D-79 |
| `management.endpoints.web.exposure.include: "*"` exposes everything (09, AC-1) | 3.12 | Change | `*` stops the start. Name each endpoint | D-79 |
| A list to exclude endpoints (09, AC-1) | 3.12 | Drop | Not in 0.1 | D-79 |
| `management.endpoint.loggers.access` is `unrestricted` by default (09, AC-3) | 3.12 | Change | `read-only` by default. A POST answers 405 until the settings say `unrestricted` | D-79 |
| An operation that the access forbids has no route; the status is not documented (09, AC-4) | 3.12 | Change | 405, with `allow: GET` | D-79 |
| The endpoints are on the application's port by default (09, AC-8) | 3.12 | Keep | The same | D-79 |
| `management.server.port` gives the endpoints a port of their own, and `-1` switches them off (09, AC-8) | 3.12 | Drop | 0.1 has one port. Any value stops the start with JUMPER-OPS-0001 | D-79 |
| `management.server.address` (09, AC-8) | 3.12 | Drop | It stops the start too | D-79 |
| A POST to a logger takes JSON † | 3.12 | Keep | 415 without `content-type: application/json` | D-79 |
| A level for any name of a logger † | 3.12 | Change | The same, for at most 1000 names that no code asked for. One more is 400 | D-79 |
| The Actuator passes the filters of the application (09, JU-7) | 3.12 | Keep | The endpoints pass the middleware of the application, on its port | D-79 |
| With Spring Security, every endpoint but `health` needs a login (09, AC-10) | 3.12 | Drop | 0.1 has no login. SEC-07 comes with 0.3 | D-79 |
| `/livez` and `/readyz` on the main port (09, AC-11) | 3.12 | Drop | Not in 0.1 | D-79 |
| The Actuator's media type (09, AC-7) | 3.12 | Change | `application/json` | D-80 |
| An unknown part of health, an unknown logger and an unknown metric answer 404 with no body (09, JU-3) | 3.12 | Change | A problem document (D-60) | D-80 |
| `loggers`: read, set and clear a level (09, AC-25, AC-26, AC-28) | 3.12 | Keep | The same paths, bodies and codes | D-80 |
| The level `FATAL` (09, AC-27) | 3.12 | Drop | 400. jumper-log has six levels | D-80 |
| Logger groups (09, AC-25) | 3.12 | Drop | Not in 0.1. `groups` is left out of the answer | D-80 |
| The top logger is `ROOT` (09, AC-28) | 3.12 | Change | `root`, and `ROOT` names it too | D-80 |
| `metrics`: names, one metric, the `tag` filter (09, AC-29, AC-30) | 3.12 | Keep | The same JSON, with OpenTelemetry's names. The values of a tag come in the order of first use | D-80 |
| `baseUnit` of a timer is `seconds` (09, R2-6 †) | 3.12 | Change | The unit as the instrument has it: `s` | D-80 |
| The statistic `MAX` of a timer (09, AC-32) | 3.12 | Drop | A histogram has `COUNT` and `TOTAL`, or `TOTAL_TIME` | D-80 |
| `info` shows every setting below `info.` when `management.info.env.enabled` is true, and the build and git facts (09, AC-34) | 3.12 | Change | Three settings under `info.app`, shown when set | D-80 |
| `conditions`: the report of the auto-configuration † | 3.12 | Change | The same path, with the report of `jumper::Application::conditions()` | D-80 |
| `env`, `configprops`, `beans`, `mappings`, `threaddump`, `heapdump`, `shutdown`, `prometheus`, the page at `/actuator` (09, AC-2, AC-35) | 3.12 | Drop | Not in 0.1. The command line has `--jumper-config`, `--jumper-graph` and `--jumper-schema` | D-80 |
| `Content-Disposition` on an answer whose path ends in a part with a dot (09, JU-6) | 3.12 | Drop | Not sent | D-80 |
| `@SpringBootTest` with a random port (09, TE-1, TE-2) | 3.14 | Change | `jumper::TestApplication`, a class and no annotation. The port is always free, also when the settings name one | D-81 |
| The mock web environment without a server, the default (09, TE-1) | 3.14 | Drop | Not in 0.1. A test listens on a free port | D-81 |
| `RestTestClient` with a path against the running server (09, TE-11) | 3.14 | Change | `app.get("/orders/7")` and `app.send(app.request("POST", "/orders"))`, which return a `jumper::Response`. No chain of expectations | D-81 |
| `@MockitoBean` replaces a component by its type (09, TE-5) | 3.14 | Change | `app.replace<Store>(fake)`, with an object that the test wrote. No mock library | D-81 |
| A test slice for each kind of test (09, TE-8) | 3.14 | Change | A shorter list of modules, and `app.provide<...>(...)` | D-81 |
| The context cache keeps applications alive between tests (09, TE-19) | 3.14 | Drop | One test, one application | D-81 |
| The capture of the standard output (09, TE-15) | 3.14 | Change | `app.log_lines()`: each line with its level, logger, message and values | D-81 |
| Metrics in memory, and no trace sent, in a test (09, TE-17) | 3.14 | Keep | The same, and `app.spans()` and `app.metric(...)` read them | D-81 |
| Annotations for JUnit (09, TE-21) | 3.14 | Change | No test framework. Values and exceptions | D-81 |
| `@ServiceConnection` and Testcontainers (09, TE-14) | 3.14 | Drop | Not in 0.1 (D-82) | D-81 |
| A transactional test that rolls back (09, TE-10, TE-13) | 3.14 | Drop | Not in 0.1 (D-82) | D-81 |

Issue #14 of this repository proposed these rows with the record D-83, on 2026-12-29, with a moment in time and bytes as kinds of field in
`describe.hpp`. The owner closed the record on 2026-12-30, so every row is decided. Spring Boot 4.2.1 pins Jackson 3.1.9: the designer read Jackson, Spring Framework 7.1.1, Spring Boot
4.2.1, Jakarta Validation 3.1.1 and JDK 25 at those release tags, and D-83 has the links. A row cites a fact as D-83 with its number.
Nobody ran them: a behaviour that is read from code can differ when it runs. A claim with † is from memory, as above.

| Spring | Section | Verdict | Jumpercable | Record |
|---|---|---|---|---|
| An `Instant` is written to JSON as a text in UTC with `Z`, with seconds and 0, 3, 6 or 9 digits of a second (D-83, T-1, T-2) | 3.7 | Keep | The same text, for a `std::chrono::system_clock::time_point`, in the years 0000 to 9999 | D-83 |
| An `Instant` beyond the year 9999 is written with a sign, `+10000-…` (D-83, T-2) | 3.7 | Change | `null`, as for not-a-number. It reads back as the default of the struct, so a time that may be "never" is a `std::optional` | D-83 |
| Jackson reads an empty text, and one of white space only, for an `Instant` as null (D-83, T-6) | 3.7 | Change | A fault that names the field. `null`, or no member at all, says that there is no time | D-83 |
| Jackson reads an `Instant` from a text with `Z` or an offset, and also from a number, from digits in quotes and from a text with white space around it. A whole number counts seconds (D-83, T-3). Java reads the second 60 as 59, and the hour 24 as the next day (D-83, T-2) | 3.7 | Change | The date-time of RFC 3339 and nothing else. A number, a second 60, an hour 24 and a text without `Z` or an offset are faults | D-83 |
| An `Instant` in a setting is read from ISO text, from the form of an HTTP date, and from a whole number, which counts milliseconds there (D-83, T-4). A request parameter is read in the same way † | 3.7 | Change | The same text as in JSON, and nothing else | D-83 |
| An `Instant` holds nanoseconds in every program | 3.7 | Change | The C++ type of the field decides the unit. Digits below a microsecond that it cannot hold are cut off, toward the past. Everything else that it cannot hold is a fault, and nothing is rounded | D-83 |
| A `LocalDate` as a field: `"2010-09-07"` | 3.7 | Change | Not in 0.1: a `std::chrono::sys_days` or a `std::chrono::year_month_day` does not compile, and the sentence says to use a `std::string` | D-83 |
| A `byte[]` is written to JSON as Base64 with `+`, `/` and `=`, and with no line break (D-83, B-1) | 3.7 | Keep | The same text, for a `std::vector<std::byte>` | D-83 |
| Jackson reads a `byte[]` from Base64 with white space between its groups, from a last group with spare bits set, and from a list of numbers (D-83, B-2, B-3) | 3.7 | Change | Only the text that the writer makes. White space, spare bits and a list of numbers are faults | D-83 |
| A `byte[]` in a setting gets the bytes of the characters of the text (D-83, B-4). So does one in a request parameter † | 3.7 | Change | Base64 in a setting. A query reads no bytes: such a struct does not compile | D-83 |
| `@Size` and `@NotEmpty` on an array count its elements (D-83, V-1) | 3.7 | Keep | `size(1, 30)` and `not_empty` count the bytes of a `std::vector<std::byte>` | D-83 |
| `@Past`, `@Future` and their two relatives on an `Instant` (D-83, V-2) | 3.7 | Drop | No rule for a moment in time in 0.1. The handler compares with `jumper::Clock` | D-83 |

Issue #26 proposed these rows with the records D-85 to D-89, on 2027-01-02, with the header changes after the thin slice. Every row is a proposal
until the owner closes its record. The defaults of Tomcat are from Spring Boot's list of properties
(<https://docs.spring.io/spring-boot/appendix/application-properties/index.html>, read on 2027-01-02). A claim with † is from memory.

| Spring | Section | Verdict | Jumpercable | Record |
|---|---|---|---|---|
| `server.tomcat.threads.max`, 200: the threads that serve requests, on every machine | 3.7 | Change | `jumper.async.plain.threads`, 0: 20 for each processor that the program may use, and 200 at most. From 10 processors on it is Spring's number | D-85 |
| A request that finds every thread at work waits, and the queue of the pool has no bound: `server.tomcat.threads.max-queue-capacity`, 2147483647 | 3.7 | Change | `jumper.async.plain.queue`, 1000. One more gets 503. A request in the queue ends with `server.request-timeout` | D-85 |
| HikariCP puts a connection back without `discard all` †. PostgreSQL's JDBC driver keeps a statement prepared for the life of the connection, from its fifth use on † | 3.9 | Change | A connection that was kept goes back with every part of `discard all` but `deallocate all` and `discard plans`. So the settings, locks and temporary tables of a caller are gone, which Spring does not promise, and the statements that the driver prepared stay, at most 256, as in Spring. After a `prepare` of a caller the whole `discard all` is sent | D-86 |
| No limit for the bodies of all requests together † | 3.7 | Change | `server.max-total-request-body-size`, 8MB, counted as the bytes arrive. A body that does not fit gets 503 with `retry-after` | D-87 |
| Jackson does not limit the items of a list by default † | 3.7 | Change | `server.max-json-list-items`, 10000, for the lists of one body together. One more gets 400. It also holds for `from_json` on the answer of another service | D-87 |
| No limit for the size of the result of a statement. `spring.jdbc.template.max-rows` counts rows, and is off by default † | 3.9 | Change | `jumper.datasource.max-answer-size`, 10MB. A larger answer fails with JUMPER-SQL-0018. A row counts its values, 24 bytes, and 64 bytes for each column | D-87 |
| `otel.bsp.max.queue.size`, 2048, counts spans | 3.13 | Change | The same setting, and at most 8MB of texts of attributes in the queue. What is over is dropped and counted | D-87 |
| A starter checks its properties in a bean: a rule of Bean Validation on a properties class, or code in a constructor, with a `FailureAnalyzer` for the report †. It runs at the start | 3.3 | Change | `starter.check(...)`: a function from bound settings to faults. It runs before anything is built, also in `--jumper-check` | D-88 |
| `@JsonInclude(JsonInclude.Include.NON_EMPTY)` on a field: null, an absent `Optional`, an empty text and an empty collection are left out. A `String` that is null or `""` is left out in both cases (D-89, section 1) | 3.7 | Change | The mark `omit_empty` in the field list. On a `std::string` or a `std::vector` it leaves the empty one out. On a `std::optional` it leaves out only the one without a value, which is Jackson's `NON_NULL`: a `std::optional<std::string>` that holds `""` is written. On a number or a bool it does not compile, where Jackson writes the value | D-89 |
| `@JsonInclude` on a class, and `spring.jackson.default-property-inclusion` for every field † | 3.7 | Drop | Not in 0.1. Each field carries its own mark | D-89 |
| `NON_NULL` and `NON_ABSENT` | 3.7 | Change | A `std::optional` with the mark `omit_empty`: only the one without a value is left out. Without the mark it is written as `null` | D-89 |
| `NON_DEFAULT` | 3.7 | Drop | Not in 0.1 | D-89 |
