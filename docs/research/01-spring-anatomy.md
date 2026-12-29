# 01. Spring anatomy: what Spring is, mechanism by mechanism

Research date: 2026-12-24. Baseline described: Spring Boot 4.2.1 on Spring Framework 7.1.1.
Purpose: give a specification author enough exact behaviour to define a C++23 counterpart.

**How to read this file**

- A statement with a link was read at that link.
- A line that starts with **Inferred:** is this author's conclusion. No source states it.
- "not found" means a search was made and nothing solid turned up.
- **Depends on JVM feature:** names the runtime facility that C++23 lacks or does differently. The mapping from mechanism to JVM feature is partly inferred.
- **Observable contract:** is what an application developer can rely on, whatever the implementation.
- Links are reference style. All URLs are at the end of the file.

**Contents:** 1 Versions, licence, names. 2 Project inventory. 3 Mechanisms (3.1 to 3.19). 4 Boot 4 modules. 5 Known pains. 6 Published numbers. 7 Documentation structure. 8 JVM-dependency summary. 9 Gaps.

---

## 1. Versions, support, licence, names

### 1.1 Current versions and support

| Line | Latest | First release | OSS support ends | Commercial ends | Source |
|---|---|---|---|---|---|
| Boot 4.2 | 4.2.1 | 2026-11 | 2027-12-31 | 2028-12-31 | [gen-boot] |
| Boot 4.1 | 4.1.4 | 2026-06 | 2027-07-31 | 2028-07-31 | [gen-boot] |
| Boot 4.0 | 4.0.11 | 2025-11 | **2026-12-31** | 2027-12-31 | [gen-boot] |
| Boot 3.5 | not checked | 2025-05 | **ended 2026-06-30** | 2032-06-30 | [gen-boot] |
| Framework 7.1 | 7.1.1 | - | 2027-12-31 | - | [gen-fw] |
| Framework 7.0 | 7.0.12 | - | 2027-07-31 | - | [gen-fw] |
| Framework 6.2 | not checked | - | **ended 2026-06-30** | - | [gen-fw] |

- Most tutorials and model training data describe Boot 2.x and 3.x. Both are outside OSS support. **Inferred:** pin the reference to 4.2 / 7.1 and cite versioned documentation, because 4.x moved packages, starters and defaults.
- Policy: a major version is supported for up to 3 years. A minor gets at least 13 months of OSS support and at least 25 months of commercial support. The last minor of a major gets 5 extra years for enterprise customers. [policy]
- Boot 4.2 needs Java 17 to 27, Framework 7.1 or later, Maven 3.6.3+ or Gradle 8.14+/9, and a Servlet 6.1 container (Tomcat 11, Jetty 12.1). Native images need GraalVM 25. [b-sysreq]
- Removed or on the way out: Undertow support went in 7.0 [fw70]. `RestTemplate` is officially being deprecated in favour of `RestClient` [httpclients]; 7.1 marks it deprecated, with removal planned for 8.0 [fw71]. Do not model a counterpart on `RestTemplate`.

### 1.2 Licence

- Framework, Boot, Security and Data code is Apache License 2.0. [fw-repo] [boot-repo]
- Both main repositories carry a `LICENSE` and a `NOTICE`. The Framework `NOTICE` lists repackaged ASM (BSD-3), CGLIB, JavaPoet and Objenesis (Apache-2.0). [fw-notice] [boot-notice]
- If code is copied or translated, Apache-2.0 section 4 applies: ship the licence, mark changed files, keep copyright notices, carry the relevant `NOTICE` text. [apache2]
- **Inferred:** writing new C++ from documented behaviour is not redistribution of Spring code. A line-by-line port of a Spring class is safer treated as a derivative work: keep the attribution and `NOTICE`. This is not legal advice.
- **Documentation licence is not uniform.** The Framework reference carries its own notice: copies are allowed for personal use and distribution, provided no fee is charged and each copy has the copyright notice. [f-index] About 20 other project references (Data modules, HATEOAS, LDAP, Web Services, Modulith, Vault) carry the same text. The same documentation source sits in an Apache-2.0 repository. No statement was found that says which terms win.
- **Inferred:** paraphrase and link. Do not paste reference prose into the product documentation or into agent skill files that may be sold.

### 1.3 Names and trademarks

Source for this section: [trademarks]. The owner is Broadcom. Listed marks include SPRING, SPRING FRAMEWORK, SPRING BOOT and SPRING CLOUD.

| Allowed | Not allowed |
|---|---|
| Plain-text reference to the real Spring products | "Spring" in a software product, company or domain name |
| "Foobar for Spring" for a tool that works with Spring | Combination marks such as "Spring Foobar" |
| "based on the Spring software" for modified Spring software | Variations and look-alikes. Their examples: SPRNG, MySpring, SpringDB, SpringHost |
| | The logo, or any hint of endorsement or affiliation |
| | Spring marks in meta tags for search ranking |

- First use needs the registered symbol, plus the line "Spring is a trademark of Broadcom Inc. and/or its subsidiaries". Use the word as an adjective.
- Apache-2.0 grants no trademark rights. [apache2]
- **Inferred:** the product name, repository, C++ namespace, macros, CLI and package names must not contain "spring" or a pun on it. Factual comparison in documentation is fine. Avoid "Spring for C++": it reads as a port or an official edition, and it is not a tool "for Spring".

---

## 2. Project inventory

Versions from [projects] and `https://api.spring.io/projects/<slug>/generations`. "Core" is this author's judgement of what a normal enterprise HTTP service uses.

| Project | Version | One line | Core? |
|---|---|---|---|
| Spring Framework | 7.1.1 | Container, AOP, transactions, JDBC, MVC, WebFlux, events, caching, scheduling, test support | **Core** |
| Spring Boot | 4.2.1 | Auto-configuration, external config, embedded server, Actuator, packaging, dependency BOM | **Core** |
| Spring Security | 7.2.1 | Authentication, authorization, exploit protection, OAuth2/OIDC, SAML. Also hosts Authorization Server and Kerberos docs | **Core** |
| Spring Data | 2026.1.1 | Repositories over JPA, JDBC, R2DBC, MongoDB, Redis, Cassandra, Elasticsearch, Neo4j, Couchbase, LDAP; also REST and Envers | **Core** (one or two modules) |
| Micrometer | - | Metrics and Observation facade | **Core** |
| Spring for Apache Kafka | 4.2.1 | Kafka templates and listener containers | Common |
| Spring AMQP | 4.2.1 | RabbitMQ / AMQP templates and listeners | Common |
| Spring Cloud | 2026.0.1 | Distributed-system patterns (see below) | Common, by part |
| Spring Batch | 6.1.1 | Chunked, restartable jobs with persisted state | Common |
| Spring Session | 4.2.0 | HTTP session in an external store | Common |
| Spring gRPC | 1.1.2 | gRPC servers and clients; Boot support since 4.1 [boot41rn] | Common |
| Spring Integration | 7.2.1 | Enterprise Integration Patterns: channels and adapters | Situational |
| Spring Modulith | 2.2.0 | Verified module boundaries inside one application; event publication log | Situational |
| Spring for GraphQL | 2.1.1 | GraphQL server and client | Situational |
| Spring AI | 2.1.1 | Model clients, vector stores, tool calling | Situational |
| Spring HATEOAS | 3.2.0 | Hypermedia representations | Situational |
| Spring REST Docs | 4.1.0 | API documentation generated from tests | Situational |
| Spring Vault, Spring CredHub | - | Secret-store clients | Situational |
| Spring LDAP | 4.2.1 | LDAP template | Niche |
| Spring Web Services | 5.1.1 | Contract-first SOAP | Niche |
| Spring Shell | 4.0.4 | Interactive command-line applications | Niche |
| Spring Web Flow | 4.0.3 | Stateful page flows | Niche |
| Project Reactor | - | Reactive Streams library under WebFlux | Niche unless reactive |

- **Spring Cloud parts:** Bus, Circuit Breaker, Commons, Config, Consul, Function, Gateway, Kubernetes, Netflix, Open Service Broker, OpenFeign, Stream, Task, Vault, Zookeeper, plus vendor trains for Azure, Alibaba, AWS and GCP. [cloud]
- **Gone or leaving:** Spring Statemachine is archived with the title "no longer maintained" [statemachine]. Boot 4.2 deprecates its Pulsar support, because the Pulsar integration moved to the Apache Software Foundation [boot42rn].
- **Scale:** Initializr offers 213 selectable dependencies in 23 groups. [initializr-meta] The Boot BOM manages about 1,880 artifact versions. [b-coords] The property appendix lists 1,958 properties. [b-props] (The three counts are this author's, taken from those pages.)
- **Inferred:** a first release that covers Framework core, Boot, web, one SQL path, security, Actuator and test support gives most of what a normal service touches. The 1,958 properties and 213 dependencies show the breadth of the ecosystem. They are not a first-release target.

---

## 3. Mechanisms

### 3.1 IoC container: definitions, injection, resolution

**Rules**

- The container holds *definitions* first and *instances* later. Post-processors for the factory change definitions before any ordinary bean exists. [f-extension]
- Three ways to register: annotated classes found by scanning [f-scanning]; `@Bean` methods in `@Configuration` classes [f-configuration]; and `BeanRegistrar`, new in 7.0, which registers in plain code with `if` and `for` [f-registrar].
- Resolution of one injection point [f-autowired] [f-primary] [f-qualifiers]:
  1. Collect candidates by type, generic arguments included.
  2. Narrow by `@Qualifier`.
  3. If several remain, take the single `@Primary`. Else take the one that is not `@Fallback` (6.2+).
  4. Else match the parameter or field name to a bean name.
  5. Else fail at startup.
- Injecting `List<T>`, `T[]` or `Map<String,T>` gives all candidates. The order follows `@Order`/`Ordered`/`@Priority`, else registration order. `@Order` does not change startup order. [f-autowired] [f-qualifiers]
- A class with one constructor needs no annotation. Dependencies are required by default. [f-autowired]
- Constructor cycles raise `BeanCurrentlyInCreationException`. [f-collaborators] Boot rejects all cycles by default since 2.6. [boot26rn]
- Singletons are created eagerly at refresh, so a wiring error stops startup. `@Lazy` defers one bean. `spring.main.lazy-initialization` defers all and is off by default. [f-lazy] [b-app]
- `@Configuration` classes are subclassed by CGLIB, so that one `@Bean` method calling another returns the shared instance. `proxyBeanMethods=false` turns this off. [f-configuration]

**Depends on JVM feature:** classpath scanning, annotation reflection, reflective construction, generics kept in signatures, parameter names kept by `-parameters`, runtime subclassing.

**Observable contract:** one instance per definition by default. Every missing, ambiguous or circular dependency is reported before the application serves traffic. Dependencies are fully built before their dependants.

**Inferred for C++:** `BeanRegistrar` is the right model: explicit registration, ordinary control flow, no scanning. Constructor parameter types can be deduced at compile time. Parameter-name matching cannot be done portably in C++23, so ambiguity needs an explicit qualifier type or tag.

### 3.2 Scopes and bean lifecycle

**Scopes** [f-scopes]

| Scope | Instance per | Note |
|---|---|---|
| singleton | container and definition | default |
| prototype | each request to the container | destruction callbacks are **not** run |
| request, session, application, websocket | web object | web context only |
| custom | defined by a `Scope` implementation | registered in code |

A short-lived bean injected into a longer-lived one needs a scoped proxy, or an `ObjectProvider`/`Provider` that looks it up each time. [f-scopes]

**Lifecycle order of one bean** [f-nature] [beanfactory-api]

1. Instantiate, then inject properties.
2. `*Aware` callbacks: name, class loader, factory, environment, then context-level ones.
3. `BeanPostProcessor.postProcessBeforeInitialization`. `@PostConstruct` runs here.
4. `afterPropertiesSet()`, then the custom init method.
5. `BeanPostProcessor.postProcessAfterInitialization`. The AOP proxy is applied here, so init methods run on the raw target.
6. On close: `@PreDestroy`, then `DisposableBean.destroy()`, then the custom destroy method. A public `close` or `shutdown` method is detected automatically for `@Bean` methods.

**Start and stop phases** [f-nature]

- `SmartLifecycle` beans start from the lowest phase to the highest and stop in reverse.
- A dependent bean starts after and stops before its dependency.
- Each stop phase has a timeout; the default is 30 seconds.
- Configuration written during initialization is safely visible to other threads. State changed by `start`/`stop` needs its own synchronisation.
- Initialization runs under the singleton lock. The documentation warns against heavy work there.

**Depends on JVM feature:** annotation reflection for callbacks; runtime proxies for scoped beans.

**Observable contract:** deterministic, dependency-ordered start; reverse-ordered stop; bounded shutdown time.

**Inferred for C++:** constructors and destructors replace most of steps 1 to 6 with a stronger guarantee than Spring gives. The part worth copying is the phase model for start and stop, because RAII alone does not express "stop accepting, drain, then destroy".

### 3.3 Auto-configuration

**Rules** [b-autoconf-dev] [b-autoconf]

- Each library lists its candidate classes, one per line, in `META-INF/spring/org.springframework.boot.autoconfigure.AutoConfiguration.imports`. Candidates are never found by component scanning.
- Candidates load **after** user beans. Order between them is set by `before`, `after`, `beforeName`, `afterName` or `@AutoConfigureOrder`. That affects definition order only, not creation order.
- An annotation processor writes `META-INF/spring-autoconfigure-metadata.properties`, so that non-matching candidates are dropped early.

| Condition | True when |
|---|---|
| `OnClass` / `OnMissingClass` | a class is present or absent; bytecode is read, so the class may be missing |
| `OnBean` / `OnMissingBean` | a bean is defined or not **among those processed so far** |
| `OnProperty` | property is present and not `false`; see `havingValue`, `matchIfMissing` |
| `OnBooleanProperty` | boolean property match |
| `OnResource` | a resource exists |
| `OnWebApplication` / `OnNotWebApplication` | the application type matches |
| `OnExpression` | a SpEL expression is true |

- `OnBean` conditions depend on evaluation order. The documentation recommends them only in auto-configuration classes.
- Opt out with `exclude`, `excludeName` or `spring.autoconfigure.exclude`.
- Every decision is recorded. See it with `--debug` or at `/actuator/conditions`, as positive matches, negative matches with reasons, and unconditional classes. [b-app-howto] [b-conditions-api]
- Test support: `ApplicationContextRunner` runs a small context, and `FilteredClassLoader` hides a library.

**Depends on JVM feature:** classpath introspection ("is this class present?"), resource lookup across jars, bytecode reading, reflection.

**Observable contract:** add a library and get a working default. Define your own bean of that type and the default backs off. Ask why, and get a reason per candidate.

**Inferred for C++:** "class present on the classpath" becomes "module linked into the target". That is known at build time. Property and bean conditions can still be evaluated at startup over the linked-in set. The condition report is the feature to copy first: it makes the mechanism explainable to a person and to an agent.

### 3.4 Starters and the BOM

- A starter is an empty jar whose only content is its dependency list. [b-autoconf-dev]
- Third-party starters are named `acme-spring-boot-starter`. They must not start with `spring-boot`. Each must use its own property namespace. [b-autoconf-dev]
- `spring-boot-dependencies` is a BOM: it pins mutually tested versions, so applications list dependencies without versions. [b-build]
- Since 4.0 each supported technology has a starter and a matching test starter. [modular]

**Depends on JVM feature:** none at run time. It depends on Maven/Gradle transitive resolution and on a stable binary format.

**Observable contract:** one line in the build adds a capability. One version number upgrades the whole tested set.

**Inferred for C++:** there is no common binary interface across compilers, standard libraries and flags. A C++ BOM must pin sources plus a toolchain and flag profile, not only version numbers. This is a larger task than Spring's.

### 3.5 Externalised configuration

Source unless noted: [b-config].

**Property source order.** Later entries override earlier ones.

| # | Source |
|---|---|
| 1 | Default properties (`SpringApplication.setDefaultProperties`) |
| 2 | `@PropertySource` (added too late for `logging.*` and `spring.main.*`) |
| 3 | Config data files (`application.properties` / `.yaml`) |
| 4 | `random.*` |
| 5 | OS environment variables |
| 6 | Java system properties |
| 7 | JNDI |
| 8 | `ServletContext` init parameters |
| 9 | `ServletConfig` init parameters |
| 10 | `SPRING_APPLICATION_JSON` |
| 11 | Command-line arguments |
| 12 | `properties` on test annotations |
| 13 | `@DynamicPropertySource` in tests |
| 14 | `@TestPropertySource` |
| 15 | Devtools global settings |

**Config data files, low to high**

1. `application` inside the package.
2. `application-{profile}` inside the package.
3. `application` outside the package.
4. `application-{profile}` outside the package.

**Locations, low to high:** classpath root, classpath `/config`, working directory, `./config/`, immediate children of `./config/`. At the same location `.properties` beats YAML.

**File rules**

- `spring.config.location` replaces the default locations. `spring.config.additional-location` adds to them and overrides them.
- A missing location stops startup, unless it has the `optional:` prefix or `spring.config.on-not-found=ignore` is set.
- `spring.config.import` inserts another source directly below the declaring document, and its values override that document. Each import is loaded once.
- Import types include files, `configtree:` (a directory where each file name is a key, as in Kubernetes secret mounts) and `env:`.
- One file can hold several documents, split by `---` or `#---`. `spring.config.activate.on-profile` and `on-cloud-platform` switch a document on.
- Placeholders: `${name:default}`. Use the kebab-case form inside them.

**Profiles** [b-profiles]

- `spring.profiles.active` follows the normal order: the highest source wins and *replaces* the others.
- `spring.profiles.include` *adds* profiles, placed before the active ones. `spring.profiles.group.<name>` expands one name into several.
- With several active profiles, the last one wins.
- If none is active, the profile `default` is active.
- These keys are invalid inside a profile-specific document.

**Relaxed binding**

- `my.main-project.person.first-name` also binds from `firstName`, `first_name`, and `MY_MAINPROJECT_PERSON_FIRSTNAME`.
- Environment rule: replace dots with `_`, delete dashes, convert to upper case. List index: `MY_SERVICE_0_OTHER`.
- Lists are replaced as a whole by the higher source. Maps are merged key by key.
- Map keys that come from environment variables are lower-cased. Keys with special characters need `[ ]`.

**Typed properties**

- `@ConfigurationProperties` binds a prefix to an object, by setters or by its single constructor.
- Conversions include `Duration` (a bare number is milliseconds), `Period` and `DataSize` (a bare number is bytes).
- `@Validated` applies constraint annotations; `@Valid` cascades to nested objects. A violation stops startup.
- `@Value` injects one value. It has limited relaxed binding and generates no metadata.

**Secrets:** Boot has no built-in encryption of property values. It points to the `EnvironmentPostProcessor` hook and to Spring Vault.

**Depends on JVM feature:** reflection for binding and for finding constraints; classpath resources; an annotation processor for metadata.

**Observable contract:** one artifact runs in every environment. The precedence is documented and total. A bad value or a missing required file stops startup with the property name and its origin.

**Inferred for C++:** this ports almost fully. Drop rows 7 to 9 (JNDI and servlet). Binding needs a field description from a macro, a code generator or aggregate decomposition, because C++23 has no reflection. The one description should also feed validation and the metadata file.

### 3.6 Application lifecycle, events, availability, shutdown

**Startup order** [b-app]

1. `ApplicationStartingEvent`
2. `ApplicationEnvironmentPreparedEvent`
3. `ApplicationContextInitializedEvent`
4. `ApplicationPreparedEvent`
5. `WebServerInitializedEvent` and `ContextRefreshedEvent`
6. `ApplicationStartedEvent`
7. `AvailabilityChangeEvent`: liveness `CORRECT`
8. `ApplicationRunner` and `CommandLineRunner` beans, in order
9. `ApplicationReadyEvent`
10. `AvailabilityChangeEvent`: readiness `ACCEPTING_TRAFFIC`

`ApplicationFailedEvent` is sent on an exception at any point.

**Application events** [f-context]

- Any object can be an event. `@EventListener` methods select by parameter type, optionally with a condition.
- Delivery is **synchronous** by default, in the publisher's thread and transaction. A slow listener blocks the publisher.
- A listener's return value is published as a new event. This does not work for asynchronous listeners.

**Graceful shutdown** [b-graceful]

- On by default. It runs in the earliest stop phase.
- The server stops accepting at the network layer and lets running requests finish, up to `spring.lifecycle.timeout-per-shutdown-phase`.
- `server.shutdown=immediate` turns it off.

**Failure analysis** [b-app-howto]

- A `FailureAnalyzer` turns a startup exception into a *description* and an *action*. Applications can add their own.

**Depends on JVM feature:** shutdown hooks; reflection for listener methods; type erasure limits generic event types.

**Observable contract:** readiness is reported only after all runners finish. On SIGTERM, running requests get a bounded time to finish. A known startup failure prints what is wrong and what to do.

### 3.7 Web layer (servlet MVC)

**Dispatch** [f-special] [f-sequence]

1. `HandlerMapping` picks the handler and its interceptors.
2. Interceptors run `preHandle`. Returning `false` stops processing.
3. `HandlerAdapter` resolves arguments, calls the method and handles the return value.
4. Interceptors run `postHandle`, then `afterCompletion`.
5. `HandlerExceptionResolver` beans handle exceptions, in order.

- For `@ResponseBody`, the response is already committed when `postHandle` runs. The documentation advises against using interceptors for security. [f-interceptor]
- Servlet filters wrap the whole dispatcher. Interceptors see the chosen handler.

**Arguments and returns** [f-args] [f-returns]

- Resolved by annotation or type: `@PathVariable`, `@RequestParam`, `@RequestHeader`, `@CookieValue`, `@RequestBody`, `@RequestPart`, `@ModelAttribute`, request/response objects, `Principal`, and more.
- Fallback: a simple type is treated as `@RequestParam`, anything else as `@ModelAttribute`.
- Bodies are converted by message converters, chosen by media type.
- Content negotiation uses only the `Accept` header by default. [f-conneg]

**Validation** [f-webvalid]: a bad `@Valid @RequestBody` raises `MethodArgumentNotValidException`. Constraints placed directly on parameters raise `HandlerMethodValidationException`. The documentation says to handle both, because the method signature decides which one is raised.

**Errors** [f-resterrors] [f-exhandler]

- `@ExceptionHandler` methods in the controller come before those in `@ControllerAdvice`.
- `ProblemDetail` models RFC 9457 `application/problem+json`. Boot turns it on with `spring.mvc.problemdetails.enabled`.
- Since 7.1, MVC can render *any* unhandled exception as a problem detail. This is opt-in, and the exception message is never exposed. [fw71]

**API versioning** (7.0+) [f-versioning]

- Version from a header, a query parameter, a path segment or a media-type parameter.
- A missing or unsupported version gives 400. The version is required by default.
- Deprecated versions can send `Deprecation`, `Sunset` and `Link` headers.

**Clients** [f-clients] [fw70]

- `RestClient` is the synchronous fluent client. A 4xx or 5xx raises an exception by default.
- An interface with `@HttpExchange` methods is implemented at run time by a proxy. `@ImportHttpServices` groups interfaces that share a host and settings.
- Boot 4.1 adds an address filter against server-side request forgery. [boot41rn]

**Depends on JVM feature:** reflection on method parameters and annotations; dynamic proxies for client interfaces; `-parameters` names; reflective JSON mapping.

**Observable contract:** a handler is a plain function with typed inputs and outputs. Bad input is rejected before the handler runs. Errors have one standard JSON shape. The same typed interface can serve and call an API.

**Inferred for C++:** route parameters, body types and validators can be checked at compile time, which is stronger than Spring. Spring also has a functional routing API ([f-functional]), which is closer to natural C++ than annotated controllers.

### 3.8 Transactions

**Mechanism** [f-tx-explained] [f-tx-annot]

- `@Transactional` puts a proxy around the bean. The interceptor opens, commits or rolls back.
- The transaction is bound to the current thread. It does not follow work into new threads.
- Defaults: `REQUIRED`, database-default isolation, read-write.
- **Rollback happens on `RuntimeException` and `Error`, not on checked exceptions.** Since 6.2 a global switch, `rollbackOn = ALL_EXCEPTIONS`, changes this. [f-tx-rollback]
- A call from one method to another on the same object does not go through the proxy, so no transaction starts.

**Propagation** [tx-propagation] [f-tx-prop]

| Value | Transaction exists | None exists |
|---|---|---|
| `REQUIRED` | join | create |
| `SUPPORTS` | join | run without |
| `MANDATORY` | join | throw |
| `REQUIRES_NEW` | suspend it, create a new one | create |
| `NOT_SUPPORTED` | suspend it, run without | run without |
| `NEVER` | throw | run without |
| `NESTED` | nested, by JDBC savepoint | create |

- If an inner `REQUIRED` method marks the shared transaction rollback-only, the outer commit raises `UnexpectedRollbackException`.
- An inner method's isolation level is silently ignored when it joins, unless validation is switched on.
- `REQUIRES_NEW` holds two connections at once. The pool must be larger than the number of concurrent threads by at least one, or the application can deadlock.
- Isolation, timeout and read-only apply only when a new transaction starts.
- Isolation values: `DEFAULT`, `READ_UNCOMMITTED`, `READ_COMMITTED`, `REPEATABLE_READ`, `SERIALIZABLE`. [tx-isolation]
- `@TransactionalEventListener` runs at `BEFORE_COMMIT`, `AFTER_COMMIT` (default), `AFTER_ROLLBACK` or `AFTER_COMPLETION`. Without a transaction it is skipped, unless `fallbackExecution` is set. [f-tx-event]
- `TransactionTemplate` does the same work in code, without a proxy. [f-tx-prog]

**Depends on JVM feature:** runtime proxies, thread-local storage, annotation reflection. `TransactionTemplate` needs only thread-locals.

**Observable contract:** one method is one unit of work. Repositories called inside it share one connection. Commit on normal return, roll back on an unchecked exception.

**Inferred for C++:** use `TransactionTemplate` as the model: `tx.execute(options, callable)`, or a scope guard. Three Spring traps then disappear: self-invocation, checked exceptions, and advice missing on private methods. With coroutines, a thread-local binding is wrong after a resume on another thread, so the transaction context must be passed explicitly or carried by the coroutine. Errors returned through `std::expected` need a defined rollback rule.

### 3.9 Data access, repositories, migrations

- `JdbcClient` is the fluent SQL API. 7.1 adds batch updates to it. [fw71]
- Vendor SQL errors are translated into the `DataAccessException` hierarchy. The original error is kept. [f-dao]
- Boot picks a pool: HikariCP first, then Tomcat, then DBCP2, then Oracle UCP. Your own `DataSource` bean replaces this. [b-sql]

**Repositories** [d-qm] [d-keywords]

- You declare an interface; Spring supplies the implementation.
- A method name is parsed as `subject…By predicate`. Example: `findTop10ByLastNameIgnoreCaseOrderByAgeDesc`.
- Property paths are matched against the entity. `_` resolves an ambiguous split.
- Lookup strategy: a declared query is used if there is one, else the name is parsed. A bad name fails at bootstrap.
- Inherited CRUD reads run in a read-only transaction. Declared query methods have no transaction by default. [d-tx]
- Spring Data JDBC deliberately has no lazy loading, no dirty tracking and no session. [d-jdbc]
- Spring Data can now generate repository query code at build time. The generated code is readable and can be debugged. [data-aot]

**Migrations** [b-datainit]

- Flyway or Liquibase run at startup. Beans that need an initialized database are detected and created after them. Flyway scripts are `V<VERSION>__<NAME>.sql` under `db/migration`.
- **Inferred:** a failed migration therefore fails the context refresh, so the application does not start. The page read states fail-fast only for the script-based initializer.
- `schema.sql`/`data.sql` run by default only for embedded databases. Mixing them with a migration tool is discouraged, and that support will be removed.
- Boot 4 needs the Flyway or Liquibase **starter**. The library jar alone no longer triggers them. [boot40mg]
- Boot leaves "open EntityManager in view" on by default for web applications. [b-sql]

**Depends on JVM feature:** dynamic proxies for repository interfaces, entity reflection, bytecode enhancement in Hibernate, the JDBC driver standard.

**Observable contract:** queries are checked at startup. Errors have the same types on every database. The schema is migrated before traffic.

**Inferred for C++:** the Data JDBC model fits. A JPA-style persistence context does not: it needs proxies and dirty tracking. Runtime method-name parsing cannot work without reflection, so choose between a compile-time query builder and a generator that checks SQL at build time. C++ has no JDBC equivalent, so the driver interface itself must be specified. That is an extra layer that Spring never had to build.

### 3.10 AOP: the mechanism behind the annotations

**Rules** [f-proxying]

- Framework uses a JDK dynamic proxy when the bean has an interface, else a CGLIB subclass. Boot defaults to CGLIB, and since 7.0 that default covers every proxy processor. [fw70]
- `final` classes, `final` methods and private methods cannot be advised by a subclass.
- **Self-invocation bypasses all advice.**
- Only method execution can be intercepted.
- Order between aspects comes from `@Order`; a lower value is the outer one. Without it the order is undefined. [f-advice]

**What depends on AOP**

| Feature | Switch | Notes |
|---|---|---|
| Transactions | `@EnableTransactionManagement` | see 3.8 |
| Caching | `@EnableCaching` | `@Cacheable`, `@CachePut`, `@CacheEvict`; `sync=true` lets one thread compute [f-cache] |
| Async | `@EnableAsync` | returns `void` or a `Future`; exceptions from `void` methods go to a handler, not the caller [f-scheduling] |
| Retry, concurrency limit | `@EnableResilientMethods` | in core since 7.0; default is 3 retries, 1 s apart, on any exception [f-resilience] |
| Method security | `@EnableMethodSecurity` | see 3.11 |
| Method validation | `@Validated` | constraints on parameters and return values |

**Documented nesting** [f-resilience]: Async (outer), then Retry, then Transaction or Cache (inner), then the target. Each retry attempt therefore gets a new transaction.

**Depends on JVM feature:** runtime proxy and bytecode generation. C++23 has no equivalent.

**Observable contract:** cross-cutting behaviour is declared at the method, and the method body stays free of it.

**Inferred for C++:** use explicit decorators composed at registration or at the call: `retry(tx(cache(fn)))`. The nesting becomes visible in the source, which removes the self-invocation and ordering traps. The cost is that the behaviour is no longer a one-line annotation. A code generator can win that back, but it brings back hidden behaviour.

### 3.11 Security

**Filter chain** [s-arch]

- Servlet container → `DelegatingFilterProxy` → `FilterChainProxy` → the **first** `SecurityFilterChain` whose matcher fits. Only that one chain runs.
- `FilterChainProxy` applies the `HttpFirewall` and clears the security context at the end.
- Order within a chain: exploit protection such as CSRF, then authentication filters, then `ExceptionTranslationFilter`, then `AuthorizationFilter` last.
- Not authenticated: the entry point answers (login redirect or `WWW-Authenticate`). Authenticated but not permitted: 403.

**Authentication** [s-auth]: `AuthenticationManager` → `ProviderManager` → a list of `AuthenticationProvider`. The result goes into `SecurityContextHolder`, a thread-local by default.

**Defaults** [b-security] [s-csrf] [s-headers]

- With Security on the classpath, every endpoint is protected.
- The default user is `user` with a random password, printed at WARN level at startup.
- CSRF protection is on for unsafe methods. Default response headers cover cache control, content-type sniffing, HSTS and framing.
- Defining any `SecurityFilterChain` bean switches off all of Boot's web defaults, Actuator protection included.

**Method security** [s-method]: off by default. `@PreAuthorize` and `@PostAuthorize` take SpEL expressions and are applied by AOP. A method without an annotation is not protected.

**Depends on JVM feature:** the Servlet filter standard, thread-locals, AOP proxies and SpEL for method security.

**Observable contract:** secure until opened. One ordered rule list per request path, and the first match decides. 401 and 403 are told apart consistently.

**Inferred for C++:** the filter chain ports directly. SpEL strings should become typed predicates. Security context has the same thread-versus-coroutine problem as transactions; one shared context carrier should serve security, transactions and tracing.

### 3.12 Actuator: endpoints and health

Source: [b-endpoints].

- Endpoints include `health`, `info`, `beans`, `conditions`, `configprops`, `env`, `mappings`, `loggers`, `metrics`, `prometheus`, `startup`, `scheduledtasks`, `caches`, `flyway`, `liquibase`, `sessions`, `threaddump`, `heapdump`, `logfile`, `sbom`, `httpexchanges`, `auditevents`, `quartz`, `integrationgraph` and `shutdown`.
- **Only `health` is exposed over HTTP by default.** `shutdown` and `heapdump` are also access-restricted.
- Access is `none`, `read-only` or `unrestricted` per endpoint, with a global upper limit.
- Values in `env`, `configprops` and `quartz` are masked by default.
- Custom endpoint: `@Endpoint` with read (GET), write (POST) and delete (DELETE) operations.
- A separate management port is possible.

**Health**

- Status `UP` or `UNKNOWN` gives HTTP 200. `DOWN` or `OUT_OF_SERVICE` gives 503.
- Details are hidden by default.
- Groups combine indicators. `/actuator/health/liveness` and `/actuator/health/readiness` are on by default, and can also be served as `/livez` and `/readyz` on the main port.
- External systems are not part of the probe groups by default. The documentation warns that a shared failing dependency in liveness can restart every instance.

**Depends on JVM feature:** reflection for endpoint discovery; JMX and JVM internals for `threaddump` and `heapdump`.

**Observable contract:** a running process can explain itself: what was wired, why, from which property source, and whether it is healthy.

**Inferred for C++:** `beans`, `conditions`, `configprops`, `env` and `mappings` have high value for agents, because they are machine-readable answers to "why does it behave like this". `heapdump` and `threaddump` have no direct counterpart.

### 3.13 Observability

Source: [b-observability] and [b-tracing] unless noted.

- Code creates one Micrometer `Observation`. Handlers turn it into both a metric and a trace span.
- Low-cardinality key values go to metrics and traces. High-cardinality ones go to traces only.
- Sampling is 10 % by default.
- Log lines carry `traceId-spanId` for correlation.
- Trace headers are propagated only by HTTP clients built from the auto-configured builders.
- Context does not follow `@Async` work unless that is switched on.
- Boot 4.1 maps the standard OpenTelemetry environment variables [boot41rn]. Boot 4.2 offers the OpenTelemetry semantic conventions as an option [boot42rn].

**Depends on JVM feature:** thread-locals; optional AOP for `@Observed`.

**Observable contract:** HTTP servers and clients created through the framework are measured and traced without application code.

**Inferred for C++:** adopt OpenTelemetry names from the start. Spring carries its older Micrometer names for compatibility; a new framework does not have to.

### 3.14 Testing

**Context cache** [f-ctxcache]

- A started context is reused by every test with the same key: configuration classes, profiles, property sources, customizers (mock beans and dynamic properties included), loader and parent.
- Up to 32 contexts are kept; the least recently used is closed. `@DirtiesContext` drops one.
- 6.1 added a failure threshold: a context that failed once is not tried again. [f-ctxfail] 7.0 pauses contexts that are not in use. [f-ctxpause]

**Boot support**

- `@SpringBootTest` runs with a mock web environment, a random port, a defined port or none. [b-test]
- 19 slice annotations start only part of the application, for example `@WebMvcTest`, `@DataJpaTest`, `@JdbcTest`, `@RestClientTest`. [b-slices]
- `@ServiceConnection` on a container field creates connection details that override the connection properties. [b-testcontainers]
- `@Transactional` tests roll back at the end. With a real server the request runs on another thread, so its changes are **not** rolled back. [b-test]
- `RestTestClient` (7.0) has one API for a controller, an application context or a live server. [fw70]

**Depends on JVM feature:** reflection, runtime subclassing for mocks, class loaders, JUnit extensions.

**Observable contract:** a test picks how much of the application starts. Real databases are started and wired in one declaration. Contexts with equal configuration start once.

**Inferred for C++:** slices become "register only these modules". Bean override works if registration allows replacement by interface. Mocks need an interface or a template seam, because there is no runtime subclassing. Every test binary must be linked, so link time takes the place of context startup as the main cost.

### 3.15 Developer experience

- **Initializr** (`start.spring.io`) generates a project from a machine-readable catalogue. [initializr-meta] The generator is open source. [initializr]
- **Devtools** restarts the application on a classpath change. Two class loaders are used: libraries stay loaded, application classes reload. It is disabled in packaged applications. [b-devtools]
- **Development services**: with the Docker Compose module, Boot finds `compose.yml`, starts it, wires the connections, and stops it on exit. [b-devservices]
- **Configuration metadata**: an annotation processor writes `META-INF/spring-configuration-metadata.json`. Each property has a name, type, description, source type, default value and deprecation (level, reason, replacement, since). Hints list allowed values and value providers. [b-metadata]
- **Failure analyzers**: see 3.6.

**Depends on JVM feature:** class loaders for restart; the annotation-processing API for metadata.

**Observable contract:** a runnable project in minutes; property completion and deprecation warnings in the editor; readable startup errors.

**Inferred for C++:** the metadata JSON is the best existing model for agent support: every option, its type, default and replacement in one parseable file. Generate the same for routes, components and conditions.

### 3.16 AOT processing and native image

**What AOT does** [f-aot] [b-aot]

- At build time the context is prepared far enough to know all bean *definitions*. No instances are created.
- Output: Java source that registers the beans, generated proxy bytecode, and runtime hints for reflection, resources and serialization.
- The same output runs on a normal JVM with `spring.aot.enabled=true`.

**Closed-world restrictions** [f-aot] [b-native]

- The classpath is fixed at build time.
- Beans cannot change at run time. `@Profile`, and conditions on properties such as an `.enabled` switch, are fixed at build time.
- Beans registered as ready-made instances cannot be processed.

**JVM alternatives:** an AOT cache on Java 25+ (class data sharing before that). It needs a training run, an extracted jar and the same JVM. [b-aotcache] Checkpoint/restore (CRaC) is also supported. [b-crac]

**Depends on JVM feature:** bytecode generation at build time, runtime hints for the remaining reflection, and GraalVM or the HotSpot AOT cache.

**Observable contract:** same source code, faster start, in exchange for a frozen configuration shape.

**Inferred for C++:** Spring AOT is the existing proof that a container can be resolved at build time. It converts reflective wiring into plain generated registration code, which is what a C++ framework would have written by hand or generated from the start. C++ can also avoid the restriction users dislike most: conditions on properties can stay at run time, because both branches can be compiled in.

### 3.17 Messaging, scheduling, caching (short)

- Listener containers manage consumer threads; `@KafkaListener` and `@RabbitListener` methods get converted payloads. Projects: [projects].
- `@Scheduled` supports fixed rate, fixed delay and cron. [f-scheduling]
- The cache abstraction has pluggable stores. It has no locking or eviction policy of its own. [f-cache]
- These areas were not read at implementer depth. A specification of messaging needs its own research.

**Depends on JVM feature:** annotation reflection to find listener methods; proxies for caching.

**Observable contract:** a method runs on a schedule or per message, and the framework owns the threads. Delivery guarantees: not researched here.

### 3.18 Reactive and virtual threads

- Boot picks the web stack: MVC on the classpath means servlet; else WebFlux means reactive; else no server. [b-app]
- `spring.threads.virtual.enabled=true` turns virtual threads on. Thread-pool properties then have no effect. Java 24 or later is recommended, because of thread pinning. [b-app]

**Depends on JVM feature:** virtual threads (Java 21+); classpath detection to choose the stack.

**Observable contract:** blocking code keeps its simple shape, and one property changes the threading underneath it.

- **Inferred:** Spring carries two parallel stacks (MVC/WebFlux, JDBC/R2DBC, `RestClient`/`WebClient`). Virtual threads reduce the need for the second. A new C++ framework should choose one concurrency model for the whole API at the start.

### 3.19 SpEL

- A runtime expression language used in `@Value`, cache keys, event conditions and `@PreAuthorize`. Since 7.0.8 one evaluation is limited to 10,000 operations by default. [fw70]

**Depends on JVM feature:** reflection.

**Observable contract:** a short expression in an annotation can read arguments, results and beans at run time. Mistakes appear at run time, not at compile time.

**Inferred for C++:** leave it out. Lambdas cover every listed use with type checking, and an expression evaluator is an injection risk.

---

## 4. Boot 4 modularisation

Source: [modular] unless noted.

- **Before:** one `spring-boot-autoconfigure` jar for every technology. It was 182 KiB in 1.0 (2014) and 2 MiB in 3.5.
- **After:** one module per technology (`spring-boot-<technology>`, package `org.springframework.boot.<technology>`), each with a starter, a test module and a test starter.
- **Today's repository:** about 130 directories under `module/`, about 175 under `starter/`, 8 under `core/`. [boot-repo] (author's count)

**Stated reasons**

1. Maintainability: module boundaries become contracts, not conventions.
2. Smaller artifacts, less classpath and scanning work.
3. Stronger signals: the module you add says *why* you added a library. Before, having WebFlux for its client could also suggest a reactive server.
4. New uses, such as Micrometer metrics without Actuator.

**Trigger example:** a template library on the classpath activated web view support that nobody had asked for, and needed "disable" properties to undo. [iss37599]

**Cost:** packages moved, and a library jar alone no longer switches a feature on. Classic starters exist to ease migration. [boot40mg]

**Inferred for C++:** start where Boot arrived after 11 years. One technology, one module, one starter target, one test target. Activation follows the *integration module* being linked, never the third-party library being present.

---

## 5. Where Spring hurts

| Pain | Evidence | Inferred lesson |
|---|---|---|
| Hidden behaviour is hard to debug | JetBrains on why it built a Spring debugger: "when something goes wrong, the magic becomes a mystery"; named cases are the missing bean and the property maze [jb-debug] | Every wiring decision must be queryable, with its reason |
| Accidental activation by classpath presence | [modular] [iss37599] | Explicit integration modules |
| Self-invocation skips transactions, cache, retry and security | [f-proxying] [f-tx-annot] | No proxies; visible decorators |
| Checked exceptions commit by default | [f-tx-rollback]; later answered by the `ALL_EXCEPTIONS` switch | Any failure rolls back |
| `REQUIRES_NEW` can exhaust the pool and deadlock | [f-tx-prop] | Detect it, or document the pool rule at the API |
| Startup time and memory of the JVM | Spring's own runtime-efficiency article lists the causes and the remedies [eff23] | See section 6 |
| Startup cost grows with features | 2018 study by a Spring engineer: more features means more classes loaded; rewriting all configuration as functional registration might give up to 2x, and the author says part of that gain has other causes [howfast] | Pay only for linked modules |
| Native builds are slow and freeze the configuration | [eff23] [b-native]; measured build times in 6.2 | Fast incremental builds are a competitive point, and also a C++ weakness |
| Conditions depend on evaluation order | [b-autoconf-dev] | Two passes: collect user definitions, then defaults |
| Upgrade churn | 4.0 migration guide: moved packages, new starters, removed APIs [boot40mg] | Machine-readable deprecations and automated migrations from day one |
| Misconfiguration was sometimes silent | Example: embedded LDAP with SSL enabled but no SSL bundle used to start as plain LDAP, with no error or log line. Boot 4.2 requires the bundle [boot42rn] | Unknown or invalid keys fail fast |

- Not found: a public statement by a Spring lead that calls a core design choice a mistake. The items above come from official documents and one tool vendor.

---

## 6. Published numbers

No number here was measured by this author. Do not compare numbers between tables: machines, versions and methods differ.

### 6.1 Independent, best documented: PetClinic fork on a small cloud server

Source: [bench], run on 2026-11-02/03. It replaces a run from the previous day that had counting errors.

**Conditions:** Boot 4.1.2; Temurin 25.0.5; AWS t3.small (2 vCPU, 2 GB); PostgreSQL 16; 3 warm-up plus 7 measured runs; trimmed mean. Startup is counted from process start. Memory is peak resident memory from `/usr/bin/time`. JVM heap `-Xms256m -Xmx768m`. The native image is limited to a 128 MB heap and uses profile-guided optimisation.

| Variant (JDK 25) | Startup from process start | Peak memory |
|---|---|---|
| Baseline JVM | 14.621 s | 443 MB |
| Tuned JVM | 9.888 s | 414 MB |
| Tuned + CDS | 5.666 s | 398 MB |
| Tuned + AOT cache (Leyden) | 4.907 s | 360 MB |
| CRaC restore | 0.084 s | 387 MB |
| GraalVM native | 0.343 s | 200 MB |

**Artifact sizes, same source**

| Artifact | Size |
|---|---|
| Boot jar | 63.9 MB |
| CDS archive | 105.5 MB |
| AOT cache | 133.8 MB |
| CRaC checkpoint | 230.3 MB |
| Native executable | 185.3 MB |

**Native build, same source:** 12:06 min instrumented plus 7:41 min optimised on 8 vCPU and 32 GB, with peak memory of 19.5 GB and 10.4 GB.

**Caution:** one person's benchmark for a conference talk. An earlier pull request in the same series says an AI coding tool generated it [bench-pr]. The raw logs are published, so the results can be checked.

### 6.2 Buildpack author's walk-through: PetClinic in containers

Source: [paketo]. Boot 4.0, Java 25 (Liberica), one run each, `docker stats` memory. The CPU is not stated. The author does not present it as a benchmark.

| Variant | Startup | Memory |
|---|---|---|
| Executable jar | 2.379 s | 391.8 MiB |
| Extracted | 2.31 s | 319.5 MiB |
| Spring AOT on JVM | 2.011 s | 309.5 MiB |
| AOT cache | 0.579 s | 309.5 MiB (same figure as the row above; possibly a copy error) |
| GraalVM native | 0.117 s | 90.2 MiB |

The AOT cache file was 133 MB.

### 6.3 Spring team

| Date | Claim | Conditions | Source |
|---|---|---|---|
| 2026-02 | AOT cache starts 3.1x faster; with Spring AOT 4x, with 2.6x less CPU in startup and warm-up | PetClinic, Java 25; machine and absolute times not readable (chart images) | [slides26] |
| 2024-08 | Extracted + CDS: about 1.5x faster, 16 % less memory. Plus Spring AOT: about 2x, 27 % less | Minimal MVC application on Tomcat, MacBook M2 | [cds24] |
| 2023-12 | CDS cuts startup 30 to 35 %; with AOT 36 to 42 % | PetClinic against an unpacked jar | [cds23] |
| 2023-10 | Native typically starts 50x faster than the JVM, in tens of ms | General statement, no test setup | [eff23] |
| 2021-03 | 50 MB native executable; start under 100 ms | Boot, MVC, Jackson, Tomcat; old beta | [native21] |

- Container **image** sizes for current versions, measured like for like: not found. Only executable and cache sizes are above.
- Throughput or latency under load for the same variants: not collected.

### 6.4 What the numbers mean for the C++ goal

**Inferred:**

- The bar is not the JVM baseline. It is GraalVM native: 0.34 s, 200 MB peak and a 185 MB executable in 6.1; 0.12 s and 90 MiB in 6.2.
- The remaining advantages to claim against native are memory, binary size, build time and runtime conditions. Startup alone is a weak argument: CRaC and native are already below half a second.
- No C++ figure exists yet. State targets as targets until the same application has been measured on the same machine.
- PetClinic is the application everyone measures. A C++ PetClinic with the same endpoints and database is the obvious acceptance benchmark.

---

## 7. How the documentation is structured

**Spring Boot** [b-docs]

| Part | Job |
|---|---|
| Overview, system requirements, installing, upgrading | Entry |
| Tutorials | First application, step by step |
| Reference | How each feature behaves: using, features, web, data, io, messaging, security, testing, packaging, actuator |
| How-to guides | One task per section: "how do I…" [b-howto] |
| Build tool plugins, CLI | Maven, Gradle, Ant, command line |
| REST API | One page per Actuator endpoint, with request and response examples [b-conditions-api] |
| Java and Kotlin API | Generated |
| Specifications | Configuration metadata format, executable jar format [b-metadata] |
| Appendices | All properties [b-props], auto-configuration classes, test slices [b-slices], managed dependency versions [b-coords] |

**Spring Framework** [f-index]: Overview, Core, Testing, Data Access, Web Servlet, Web Reactive, Integration, Languages, Appendix. "What's new" and upgrade notes live in the GitHub wiki [fw70] [fw71].

**Practices worth copying**

- Reference (behaviour) and how-to (tasks) are kept apart.
- Documentation is versioned with each release line.
- Release notes and migration guide are separate documents per minor version. [boot42rn] [boot40mg]
- Both main repositories now carry an `AGENTS.md`. Boot's is mostly contribution policy: stop before coding on security-sensitive changes, no drive-by pull requests, a human stays accountable [boot-agents]. Framework's adds build commands, code style and test rules [fw-agents].

**Inferred:** the property appendix appears to be built from the same metadata JSON that editors read. One source then feeds people, tools and agents. Copy that. No agent-facing guide for *using* Spring was found in these repositories, only guides for contributing to it. That is an open position for a framework built for agents.

---

## 8. Summary: dependence on JVM features

This table is inferred from section 3.

| Mechanism | Reflection | Proxies | Scanning | C++23 path | Difficulty |
|---|---|---|---|---|---|
| Container, injection | yes | part | yes | Explicit registrar; constructor deduction | Medium |
| Lifecycle, phases | yes | no | no | RAII plus phase list | Low |
| Auto-configuration | yes | no | yes | Linked modules plus startup conditions | Medium |
| Starters, BOM | no | no | no | Package manager plus toolchain profile | High (ecosystem) |
| External configuration | yes | no | part | Field description by macro or generator | Medium |
| Events | yes | no | yes | Typed subscriptions | Low |
| Web dispatch | yes | no | yes | Compile-time typed routes | Medium |
| HTTP interface clients | yes | yes | yes | Generated stubs | Medium |
| Transactions | yes | yes | no | Template or scope guard; context carrier | Medium |
| Repositories | yes | yes | yes | Query builder or generator | High |
| Retry, cache, async | yes | yes | no | Decorators | Low |
| Security filter chain | no | no | no | Direct port | Medium (correctness) |
| Method security | yes | yes | no | Typed predicates and decorators | Low |
| Actuator | yes | no | yes | Direct port; no heap dump | Low |
| Observability | part | part | no | OpenTelemetry plus context carrier | Medium |
| Test support | yes | yes | yes | Module slices; interface seams for mocks | Medium |
| Metadata JSON | build time | no | no | Same generator as configuration | Low |

**Four decisions this forces on the specification** (inferred)

1. **Where descriptions of types come from:** macros, an external generator, or templates over aggregates. Configuration, JSON, validation, SQL mapping and metadata all depend on it. Standard reflection arrives after C++23, so keep this layer replaceable.
2. **One context carrier** for transaction, security and trace, defined for threads and coroutines alike.
3. **Conditions at startup over a linked-in set**, with a machine-readable decision report.
4. **Visible composition instead of proxies**, with a documented default nesting: async, retry, transaction or cache, target.

---

## 9. Gaps and unverified points

- Dates for Spring Modulith support, and the latest patch of the 3.5 and 6.2 lines: not checked.
- Which licence governs copied documentation: no authoritative statement found (1.2).
- Container image sizes: not found (6.3).
- The publication date of the Paketo article was not confirmed on the page itself.
- The absolute times on the 2026 Spring team slides are in images and were not read.
- Messaging, Batch, Integration, WebFlux, OAuth2 and SAML were not read at implementer depth.
- Counts marked as the author's come from page or directory contents on the research date.

---

[gen-boot]: https://api.spring.io/projects/spring-boot/generations
[gen-fw]: https://api.spring.io/projects/spring-framework/generations
[policy]: https://spring.io/support-policy
[projects]: https://spring.io/projects
[trademarks]: https://spring.io/trademarks
[apache2]: https://www.apache.org/licenses/LICENSE-2.0
[fw-repo]: https://github.com/spring-projects/spring-framework
[boot-repo]: https://github.com/spring-projects/spring-boot
[fw-notice]: https://github.com/spring-projects/spring-framework/blob/main/NOTICE
[boot-notice]: https://github.com/spring-projects/spring-boot/blob/main/NOTICE
[fw-agents]: https://github.com/spring-projects/spring-framework/blob/main/AGENTS.md
[boot-agents]: https://github.com/spring-projects/spring-boot/blob/main/AGENTS.md
[fw70]: https://github.com/spring-projects/spring-framework/wiki/Spring-Framework-7.0-Release-Notes
[fw71]: https://github.com/spring-projects/spring-framework/wiki/Spring-Framework-7.1-Release-Notes
[boot26rn]: https://github.com/spring-projects/spring-boot/wiki/Spring-Boot-2.6-Release-Notes
[boot40mg]: https://github.com/spring-projects/spring-boot/wiki/Spring-Boot-4.0-Migration-Guide
[boot41rn]: https://github.com/spring-projects/spring-boot/wiki/Spring-Boot-4.1-Release-Notes
[boot42rn]: https://github.com/spring-projects/spring-boot/wiki/Spring-Boot-4.2-Release-Notes
[iss37599]: https://github.com/spring-projects/spring-boot/issues/37599
[modular]: https://spring.io/blog/2025/10/28/modularizing-spring-boot/
[httpclients]: https://spring.io/blog/2025/09/30/the-state-of-http-clients-in-spring
[data-aot]: https://spring.io/blog/2025/05/22/spring-data-ahead-of-time-repositories/
[eff23]: https://spring.io/blog/2023/10/16/runtime-efficiency-with-spring/
[cds23]: https://spring.io/blog/2023/12/04/cds-with-spring-framework-6-1/
[cds24]: https://spring.io/blog/2024/08/29/spring-boot-cds-support-and-project-leyden-anticipation/
[native21]: https://spring.io/blog/2021/03/11/announcing-spring-native-beta/
[howfast]: https://spring.io/blog/2018/12/12/how-fast-is-spring/
[slides26]: https://mhalbritter.github.io/slides/2026-02%20-%20Supercharge%20your%20JVM%20performance%20with%20Project%20Leyden%20and%20Spring%20Boot.pdf
[jb-debug]: https://blog.jetbrains.com/idea/2025/06/demystifying-spring-boot-with-spring-debugger/
[paketo]: https://blog.paketo.io/posts/spring-boot-performance/
[bench]: https://github.com/ksilz/spring-petclinic/blob/main/docs/benchmark-results/2026-11-02-boot-4.1.2-jdk25-jdk27/README.md
[bench-pr]: https://github.com/ksilz/spring-petclinic/pull/2
[cloud]: https://spring.io/projects/spring-cloud
[statemachine]: https://github.com/spring-attic/spring-statemachine
[initializr]: https://github.com/spring-io/initializr
[initializr-meta]: https://start.spring.io/metadata/client
[b-docs]: https://docs.spring.io/spring-boot/documentation.html
[b-sysreq]: https://docs.spring.io/spring-boot/system-requirements.html
[b-howto]: https://docs.spring.io/spring-boot/how-to/index.html
[b-app]: https://docs.spring.io/spring-boot/reference/features/spring-application.html
[b-app-howto]: https://docs.spring.io/spring-boot/how-to/application.html
[b-config]: https://docs.spring.io/spring-boot/reference/features/external-config.html
[b-profiles]: https://docs.spring.io/spring-boot/reference/features/profiles.html
[b-autoconf]: https://docs.spring.io/spring-boot/reference/using/auto-configuration.html
[b-autoconf-dev]: https://docs.spring.io/spring-boot/reference/features/developing-auto-configuration.html
[b-build]: https://docs.spring.io/spring-boot/reference/using/build-systems.html
[b-graceful]: https://docs.spring.io/spring-boot/reference/web/graceful-shutdown.html
[b-security]: https://docs.spring.io/spring-boot/reference/web/spring-security.html
[b-sql]: https://docs.spring.io/spring-boot/reference/data/sql.html
[b-datainit]: https://docs.spring.io/spring-boot/how-to/data-initialization.html
[b-endpoints]: https://docs.spring.io/spring-boot/reference/actuator/endpoints.html
[b-observability]: https://docs.spring.io/spring-boot/reference/actuator/observability.html
[b-tracing]: https://docs.spring.io/spring-boot/reference/actuator/tracing.html
[b-conditions-api]: https://docs.spring.io/spring-boot/api/rest/actuator/conditions.html
[b-test]: https://docs.spring.io/spring-boot/reference/testing/spring-boot-applications.html
[b-testcontainers]: https://docs.spring.io/spring-boot/reference/testing/testcontainers.html
[b-slices]: https://docs.spring.io/spring-boot/appendix/test-auto-configuration/slices.html
[b-devtools]: https://docs.spring.io/spring-boot/reference/using/devtools.html
[b-devservices]: https://docs.spring.io/spring-boot/reference/features/dev-services.html
[b-metadata]: https://docs.spring.io/spring-boot/specification/configuration-metadata/format.html
[b-props]: https://docs.spring.io/spring-boot/appendix/application-properties/index.html
[b-coords]: https://docs.spring.io/spring-boot/appendix/dependency-versions/coordinates.html
[b-aot]: https://docs.spring.io/spring-boot/reference/packaging/aot.html
[b-aotcache]: https://docs.spring.io/spring-boot/reference/packaging/aot-cache.html
[b-crac]: https://docs.spring.io/spring-boot/reference/packaging/checkpoint-restore.html
[b-native]: https://docs.spring.io/spring-boot/reference/packaging/native-image/introducing-graalvm-native-images.html
[f-index]: https://docs.spring.io/spring-framework/reference/index.html
[f-extension]: https://docs.spring.io/spring-framework/reference/core/beans/factory-extension.html
[f-scanning]: https://docs.spring.io/spring-framework/reference/core/beans/classpath-scanning.html
[f-configuration]: https://docs.spring.io/spring-framework/reference/core/beans/java/configuration-annotation.html
[f-registrar]: https://docs.spring.io/spring-framework/reference/core/beans/java/programmatic-bean-registration.html
[f-autowired]: https://docs.spring.io/spring-framework/reference/core/beans/annotation-config/autowired.html
[f-primary]: https://docs.spring.io/spring-framework/reference/core/beans/annotation-config/autowired-primary.html
[f-qualifiers]: https://docs.spring.io/spring-framework/reference/core/beans/annotation-config/autowired-qualifiers.html
[f-collaborators]: https://docs.spring.io/spring-framework/reference/core/beans/dependencies/factory-collaborators.html
[f-lazy]: https://docs.spring.io/spring-framework/reference/core/beans/dependencies/factory-lazy-init.html
[f-scopes]: https://docs.spring.io/spring-framework/reference/core/beans/factory-scopes.html
[f-nature]: https://docs.spring.io/spring-framework/reference/core/beans/factory-nature.html
[beanfactory-api]: https://docs.spring.io/spring-framework/docs/current/javadoc-api/org/springframework/beans/factory/BeanFactory.html
[f-context]: https://docs.spring.io/spring-framework/reference/core/beans/context-introduction.html
[f-proxying]: https://docs.spring.io/spring-framework/reference/core/aop/proxying.html
[f-advice]: https://docs.spring.io/spring-framework/reference/core/aop/ataspectj/advice.html
[f-resilience]: https://docs.spring.io/spring-framework/reference/core/resilience.html
[f-aot]: https://docs.spring.io/spring-framework/reference/core/aot.html
[f-cache]: https://docs.spring.io/spring-framework/reference/integration/cache/annotations.html
[f-scheduling]: https://docs.spring.io/spring-framework/reference/integration/scheduling.html
[f-clients]: https://docs.spring.io/spring-framework/reference/integration/rest-clients.html
[f-dao]: https://docs.spring.io/spring-framework/reference/data-access/dao.html
[f-tx-explained]: https://docs.spring.io/spring-framework/reference/data-access/transaction/declarative/tx-decl-explained.html
[f-tx-annot]: https://docs.spring.io/spring-framework/reference/data-access/transaction/declarative/annotations.html
[f-tx-rollback]: https://docs.spring.io/spring-framework/reference/data-access/transaction/declarative/rolling-back.html
[f-tx-prop]: https://docs.spring.io/spring-framework/reference/data-access/transaction/declarative/tx-propagation.html
[f-tx-event]: https://docs.spring.io/spring-framework/reference/data-access/transaction/event.html
[f-tx-prog]: https://docs.spring.io/spring-framework/reference/data-access/transaction/programmatic.html
[tx-propagation]: https://docs.spring.io/spring-framework/docs/current/javadoc-api/org/springframework/transaction/annotation/Propagation.html
[tx-isolation]: https://docs.spring.io/spring-framework/docs/current/javadoc-api/org/springframework/transaction/annotation/Isolation.html
[f-special]: https://docs.spring.io/spring-framework/reference/web/webmvc/mvc-servlet/special-bean-types.html
[f-sequence]: https://docs.spring.io/spring-framework/reference/web/webmvc/mvc-servlet/sequence.html
[f-interceptor]: https://docs.spring.io/spring-framework/reference/web/webmvc/mvc-servlet/handlermapping-interceptor.html
[f-args]: https://docs.spring.io/spring-framework/reference/web/webmvc/mvc-controller/ann-methods/arguments.html
[f-returns]: https://docs.spring.io/spring-framework/reference/web/webmvc/mvc-controller/ann-methods/return-types.html
[f-conneg]: https://docs.spring.io/spring-framework/reference/web/webmvc/mvc-config/content-negotiation.html
[f-webvalid]: https://docs.spring.io/spring-framework/reference/web/webmvc/mvc-controller/ann-validation.html
[f-exhandler]: https://docs.spring.io/spring-framework/reference/web/webmvc/mvc-controller/ann-exceptionhandler.html
[f-resterrors]: https://docs.spring.io/spring-framework/reference/web/webmvc/mvc-ann-rest-exceptions.html
[f-versioning]: https://docs.spring.io/spring-framework/reference/web/webmvc-versioning.html
[f-functional]: https://docs.spring.io/spring-framework/reference/web/webmvc-functional.html
[f-ctxcache]: https://docs.spring.io/spring-framework/reference/testing/testcontext-framework/ctx-management/caching.html
[f-ctxfail]: https://docs.spring.io/spring-framework/reference/testing/testcontext-framework/ctx-management/failure-threshold.html
[f-ctxpause]: https://docs.spring.io/spring-framework/reference/testing/testcontext-framework/ctx-management/context-pausing.html
[s-arch]: https://docs.spring.io/spring-security/reference/servlet/architecture.html
[s-auth]: https://docs.spring.io/spring-security/reference/servlet/authentication/architecture.html
[s-csrf]: https://docs.spring.io/spring-security/reference/servlet/exploits/csrf.html
[s-headers]: https://docs.spring.io/spring-security/reference/servlet/exploits/headers.html
[s-method]: https://docs.spring.io/spring-security/reference/servlet/authorization/method-security.html
[d-qm]: https://docs.spring.io/spring-data/jpa/reference/repositories/query-methods-details.html
[d-keywords]: https://docs.spring.io/spring-data/jpa/reference/repositories/query-keywords-reference.html
[d-tx]: https://docs.spring.io/spring-data/jpa/reference/jpa/transactions.html
[d-jdbc]: https://docs.spring.io/spring-data/relational/reference/jdbc/why.html
