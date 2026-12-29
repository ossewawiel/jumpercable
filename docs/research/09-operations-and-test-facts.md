# 09. Facts behind the operations and test headers: OpenTelemetry, W3C Trace Context, Spring Boot Actuator, Spring's test support

Research date: 2026-12-29. The headers of jumper-telemetry, jumper-ops and jumper-test rest on these facts (records D-75 to D-82).

**How to read this file**

- One row is one fact. A row with a reference was read at that link on the research date: a specification, official documentation, or
  source code at a release tag. Four fact checkers read the pages and reported the facts. The designer of the headers read their reports
  and not the pages.
- **†** marks a claim from memory, or one that was concluded from code and not run. Nobody checked it.
- **From the code only:** nobody ran Spring Boot, an OpenTelemetry SDK or a collector for this file. A behaviour that is read from code
  can differ when it runs. The answers of the first judge are the exception: `tests/acceptance/timewarp/answers/` holds what Spring
  Boot 4.0.7 really answered, and section 9 quotes from it.
- Spring's text is paraphrased, never copied.
- References are at the end. A key such as [SC] with a path means that file under the link of the key.

## 1. Versions that were read

| What | Version | Released |
|---|---|---|
| OpenTelemetry semantic conventions | 1.46.0 | 2026-12-14 |
| OpenTelemetry specification | 1.64.0 | |
| OTLP specification | 1.12.0 | |
| W3C Trace Context | Level 1, a Recommendation of 2021-11-23. Level 2, a Candidate Recommendation Draft of 2024-03-28 | |
| opentelemetry-cpp | 1.30.0 | 2026-10-22 |
| Spring Boot | documentation 4.2.0, source at tag `v4.2.1` | |
| Spring Framework | 7.1.1 | |

## 2. OpenTelemetry semantic conventions

| # | Fact | Ref |
|---|---|---|
| SC-1 | The schema URL of this version is `https://opentelemetry.io/schemas/1.46.0` | [SC] CHANGELOG.md |
| SC-2 | The HTTP server span is stable. Its kind is `SERVER`. Its name is `{method} {route}`, and `{method}` alone when there is no route. The path must never stand in for the route. For an unknown method the name starts with `HTTP` | [SC] docs/http/http-spans.md |
| SC-3 | Server span, required: `http.request.method`, `url.path`, `url.scheme` | same |
| SC-4 | Server span, required on a condition: `error.type` (the request failed), `http.response.status_code` (one was sent), `http.route` (there is one), `url.query` (there is one), `server.port` (with `server.address`), `http.request.method_original` (it differs), `network.protocol.name` (not `http`) | same |
| SC-5 | Server span, recommended: `client.address`, `network.peer.address`, `network.peer.port`, `network.protocol.version`, `server.address`, `user_agent.original` | same |
| SC-6 | Server span, only on request: the headers of the request and of the response as `http.request.header.<key>`, and the sizes of the bodies. The sizes and the content of a body are still in development | same |
| SC-7 | The known methods are CONNECT, DELETE, GET, HEAD, OPTIONS, PATCH, POST, PUT, QUERY and TRACE. Any other method is `_OTHER` in `http.request.method`. QUERY is new in 1.46.0 | same |
| SC-8 | Sensitive content of `url.query` and `url.path` should be scrubbed where the instrumentation can tell. A rule in development replaces the values of seven keys of signed URLs with `REDACTED` | same |
| SC-9 | `error.type` on an HTTP span is the status code as text, the type of an exception, or another short fixed word. It is not set on success | same |
| SC-10 | Status of a span: 1xx to 3xx leave it unset. 4xx stays unset on a server span and is an error on a client span. 5xx is an error on both. A status needs no description when the code explains it | same |
| SC-11 | The HTTP client span is stable. Its kind is `CLIENT`, and its name is `{method}` alone. Required: `http.request.method`, `server.address`, `server.port`, `url.full`. `url.full` must hold no user name and no password | same |
| SC-12 | `http.server.request.duration` is stable: a histogram in seconds (`s`) with the advised bounds 0.005, 0.01, 0.025, 0.05, 0.075, 0.1, 0.25, 0.5, 0.75, 1, 2.5, 5, 7.5, 10. Required: `http.request.method`, `url.scheme`. On a condition: `error.type`, `http.response.status_code`, `http.route`. Recommended: `network.protocol.version` | [SC] docs/http/http-metrics.md |
| SC-13 | `http.client.request.duration` is stable: the same kind, unit and bounds. Required: `http.request.method`, `server.address`, `server.port`. On a condition: `error.type`, `http.response.status_code` | same |
| SC-14 | Every other HTTP metric is in development: active requests, the sizes of bodies, the connections of a client | same |
| SC-15 | The spans of a database client are stable since 1.33.0, and so is PostgreSQL. The kind is `CLIENT`. The name is the summary of the query when there is one, else the operation and its target, else the target, else `db.system.name` | [SC] docs/db/database-spans.md |
| SC-16 | Database span, required: `db.system.name`. On a condition: `db.namespace`, `db.collection.name`, `db.operation.name`, `db.response.status_code` and `error.type` (after a failure), `server.port` (not the default). Recommended: `db.query.text`, `db.query.summary`, `server.address` | same |
| SC-17 | `db.query.text`: the text of a statement with markers for its values should be collected by default, unchanged. A text with the values inside it should not be collected unless the values are replaced | same |
| SC-18 | The values of a statement, `db.query.parameter.<key>`, are in development and are never collected by default | same |
| SC-19 | PostgreSQL: `db.system.name` is `postgresql`, `db.namespace` is `{database}\|{schema}`, `db.response.status_code` is the SQLSTATE. The table and the operation should not be parsed out of the text | [SC] docs/db/postgresql.md |
| SC-20 | `db.client.operation.duration` is stable: a histogram in seconds with the bounds 0.001, 0.0025, 0.005, 0.01, 0.025, 0.05, 0.1, 0.25, 0.5, 1, 2.5, 5, 10 | [SC] docs/db/database-metrics.md |
| SC-21 | Every metric of a connection pool is in development: `db.client.connection.count`, `.limit` (named `.max` until 1.45.0), `.pending_requests`, `.timeouts`, `.wait_time` and the rest | same |
| SC-22 | `error.type` is stable, has few different values, and has one fixed value of its own: `_OTHER` | [SC] docs/registry/attributes/error.md |
| SC-23 | Exceptions as events of a span: the page is deprecated in favour of exceptions as log records. The event itself is still stable | [SC] docs/exceptions/exceptions-spans.md |
| SC-24 | `service.name` is required and stable. Without a name it is `unknown_service:` and the name of the executable. `service.version` and `service.instance.id` are stable | [SC] docs/registry/entities/service.md |
| SC-25 | `telemetry.sdk.name`, `.language` and `.version` are required and stable. The language of C++ is `cpp`. The name `opentelemetry` is kept for the official SDK | [SC] docs/registry/entities/telemetry.md |
| SC-26 | Log lines in JSON carry `trace_id` and `span_id` as small hexadecimal letters at the top level, and `trace_flags`. All three are optional. Stable | [SP] compatibility/logging_trace_context.md |
| SC-27 | The name of an instrument starts with a letter, then letters, digits, `_`, `.`, `-` and `/`, at most 255 characters, and capitals make no difference. A unit has at most 63 characters | [SP] metrics/api.md |
| SC-28 | Units follow UCUM: a duration is in `s`, a size in `By`, and a count has a word in braces in the singular, such as `{request}`. A histogram of a duration is named `<what>.duration`. A counter has no `_total` | [SC] docs/general/metrics.md, docs/general/naming.md |
| SC-29 | The names of the SDK's own metrics are all in development: `otel.sdk.processor.span.processed` with `error.type` `queue_full` for a span dropped at a full queue, and the rest | [O9] |

## 3. OTLP and the configuration of an SDK

| # | Fact | Ref |
|---|---|---|
| OT-1 | OTLP is stable for traces, metrics and logs | [O1] |
| OT-2 | OTLP over HTTP: a POST to port 4318, paths `/v1/traces`, `/v1/metrics`, `/v1/logs`, over HTTP/1.1 or HTTP/2 | [O1] |
| OT-3 | The body is Protobuf as `application/x-protobuf`, or JSON as `application/json`. A client may send gzip. A server must take both gzip and none | [O1] |
| OT-4 | 200 is success, also for a partial success, which the client must not send again. The codes to try again are 408, 429, 502, 503 and 504, and no other. The client should follow `Retry-After`, and else wait longer each time, with a random part | [O1] |
| OT-5 | A client should keep a request under 64 MiB and must not read an answer over 4 MiB | [O1] |
| OT-6 | `OTEL_EXPORTER_OTLP_ENDPOINT` is `http://localhost:4318` by default over HTTP. The path of each signal is added to it. `OTEL_EXPORTER_OTLP_TRACES_ENDPOINT` and its two sisters are used as they are | [O3] |
| OT-7 | `OTEL_EXPORTER_OTLP_HEADERS` is `key1=value1,key2=value2` | [O3], [O4] |
| OT-8 | `OTEL_EXPORTER_OTLP_TIMEOUT` is 10 s, in milliseconds. It is the whole time for one batch, with every new try and every wait | [O3] |
| OT-9 | `OTEL_EXPORTER_OTLP_PROTOCOL` is `grpc`, `http/protobuf` or `http/json`. The default should be `http/protobuf`, and an SDK that has one of them should have that one | [O3] |
| OT-10 | `OTEL_EXPORTER_OTLP_COMPRESSION` is `gzip` or `none`. No default is given | [O3] |
| OT-11 | `OTEL_SDK_DISABLED`, false. `OTEL_SERVICE_NAME` sets `service.name` and wins over `OTEL_RESOURCE_ATTRIBUTES`, which is `key1=value1,key2=value2` | [O5], [O7] |
| OT-12 | `OTEL_TRACES_SAMPLER` is `parentbased_always_on` by default. Other values: `always_on`, `always_off`, `traceidratio`, `parentbased_always_off`, `parentbased_traceidratio`. `OTEL_TRACES_SAMPLER_ARG` is the ratio, 1.0 by default. A wrong value must be logged and ignored | [O5] |
| OT-13 | `OTEL_PROPAGATORS` is `tracecontext,baggage` by default | [O5] |
| OT-14 | `OTEL_TRACES_EXPORTER`, `OTEL_METRICS_EXPORTER` and `OTEL_LOGS_EXPORTER` are `otlp` by default. `none` switches one off | [O5] |
| OT-15 | Spans in batches: `OTEL_BSP_SCHEDULE_DELAY` 5000 ms, `OTEL_BSP_EXPORT_TIMEOUT` 30000 ms, `OTEL_BSP_MAX_QUEUE_SIZE` 2048, `OTEL_BSP_MAX_EXPORT_BATCH_SIZE` 512 | [O5] |
| OT-16 | Metrics: `OTEL_METRIC_EXPORT_INTERVAL` 60000 ms, `OTEL_METRIC_EXPORT_TIMEOUT` 30000 ms | [O5] |
| OT-17 | Limits: 128 attributes for one span, 128 events, 128 links. The length of a value has no limit by default | [O5], [O8] |
| OT-18 | An empty variable counts as one that is not set. A number that cannot be read should give a warning and be ignored | [O5] |
| OT-19 | A span that arrives at a full queue is dropped. The page of the trace SDK asks for no count of them. Only the conventions in development name one (SC-29) | [O8] |
| OT-20 | A shutdown of the SDK flushes, and should end within a time limit. A flush prefers the time limit over finishing | [O8] |
| OT-21 | The default sampler takes the decision of the caller, and samples everything when there is no caller. The sampler by ratio of the trace id is deprecated in favour of a newer one, and stays until 2027-01-01 at least | [O8] |
| OT-22 | The name of a span is the most general text for a class of spans. A name with an id in it is a mistake | [O10] |
| OT-23 | The kinds of a span are SERVER, CLIENT, PRODUCER, CONSUMER and INTERNAL, the default. The status is unset, ok or error. A library should leave it unset unless there is an error | [O10] |
| OT-24 | The kinds of an instrument are counter, up-down counter, histogram and gauge, and three of them with a callback. All are stable | [O11] |
| OT-25 | The default bounds of a histogram are 0, 5, 10, 25, 50, 75, 100, 250, 500, 750, 1000, 2500, 5000, 7500, 10000. They fit milliseconds, and not seconds | [O12] |
| OT-26 | One instrument keeps 2000 different sets of attributes by default. What comes after goes into one set with `otel.metric.overflow` as true | [O12] |
| OT-27 | Over OTLP, sums are cumulative by default | [O13] |
| OT-28 | The Java agent of OpenTelemetry reads each variable also as a property with small letters and dots: `otel.exporter.otlp.endpoint` | † |

## 4. W3C Trace Context

| # | Fact | Ref |
|---|---|---|
| TC-1 | `traceparent` is `version-traceid-parentid-flags`: 2, 32, 16 and 2 small hexadecimal letters. The version `ff` is not valid. A trace id or a parent id of zeros is not valid | [W1] |
| TC-2 | A `traceparent` that is not valid is ignored: the receiver starts a new trace and drops `tracestate` | [W1] |
| TC-3 | A higher version is read when the header has 55 characters or more and the next character is the end or a `-`. What goes out is version `00` | [W1] |
| TC-4 | The lowest bit of the flags says "sampled". Level 2 adds a second bit, "the trace id is random", which is passed on unchanged with the trace id | [W1], [W2] |
| TC-5 | The name of the header is read in any case and sent in small letters | [W1] |
| TC-6 | Neither level says what to do with two `traceparent` headers. Several `tracestate` headers are joined | [W1], [W2] |
| TC-7 | `tracestate` is a list of at most 32 members `key=value`. A receiver should pass on 512 characters at least | [W1] |
| TC-8 | A `tracestate` that cannot be read may be dropped, and the `traceparent` still holds. A `tracestate` without a `traceparent` is dropped | [W1] |
| TC-9 | A receiver sends both headers on with its outgoing requests. The parent id is new for each outgoing request. A receiver that adds nothing of its own leaves `tracestate` as it was | [W1] |
| TC-10 | A service may start a new trace to keep a risk out, and should do so seldom. A gate into a safe network is the named case, and it should clear `tracestate`. Passing on the "sampled" bit of public traffic unchecked can be used to overload the tracing. Neither header may hold personal data | [W1] |
| TC-11 | No header for the answer, such as `traceresponse`, is in either published document | [W1], [W2] |
| TC-12 | OpenTelemetry's propagator reads both headers as Level 2 says, and passes on a valid `tracestate` | [O16] |

## 5. opentelemetry-cpp

| # | Fact | Ref |
|---|---|---|
| CPP-1 | Version 1.30.0 is the latest release. Traces, metrics and logs are stable. It builds as C++14 to C++23. The licence is Apache 2.0 | [C1], [C3] |
| CPP-2 | Its exporter for OTLP over HTTP needs Protobuf, libcurl, nlohmann/json and zlib | [C2] |

## 6. Spring Boot Actuator

| # | Fact | Ref |
|---|---|---|
| AC-1 | Only `health` is exposed over HTTP by default. A list to include and a list to exclude choose the rest, and `*` means all | [R] actuator/endpoints.html, exposing |
| AC-2 | The paths start with `/actuator`. A page at `/actuator` itself lists the endpoints as links | [T] WebEndpointProperties.java, EndpointLinksResolver.java |
| AC-3 | Access to an endpoint is `none`, `read-only` or `unrestricted`. Only `shutdown` and `heapdump` are `none` by default. Every other endpoint is `unrestricted`, `loggers` too | [R] endpoints.html, controlling access; [T] Endpoint.java |
| AC-4 | Under `read-only`, the operations that write are not there at all. No status is documented for a call of one. Spring's own test takes 404 or 405 | [T] OperationFilter.java, WebMvcEndpointAccessIntegrationTests.java |
| AC-5 | An endpoint that is not exposed has no route, so a call gets 404 | † (from the code, not run; the first judge confirms it for `env`, section 9) |
| AC-6 | A read that returns nothing is 404. A write that returns nothing is 204. A value that is missing or cannot be converted is 400 | [R] endpoints.html, response status |
| AC-7 | The JSON of an endpoint leaves out members that are null. The content type is `application/vnd.spring-boot.actuator.v3+json` | [T] JacksonEndpointAutoConfiguration.java |
| AC-8 | `management.server.port` is not set by default: the endpoints are on the port of the application. `-1` switches them off. `management.server.address` works only with a port of its own | [R] actuator/monitoring.html |
| AC-9 | The documentation advises, before more is exposed: check that the endpoints show nothing sensitive, or put them behind a firewall, or secure them | [R] endpoints.html, security |
| AC-10 | With Spring Security and no chain of the user's own, only `health` is open and every other request needs a login. Without Spring Security nothing asks for a login | [T] ManagementWebSecurityAutoConfiguration.java; [R] endpoints.html, security |
| AC-11 | The documentation warns: a probe on a port of its own can pass while the main port takes no connection. A setting serves `/livez` and `/readyz` on the main port. It is off by default | [R] endpoints.html, Kubernetes probes |
| AC-12 | Status to HTTP: DOWN and OUT_OF_SERVICE are 503, everything else is 200. The order of severity is DOWN, OUT_OF_SERVICE, UP, UNKNOWN | [T] SimpleHttpCodeStatusMapper.java, SimpleStatusAggregator.java |
| AC-13 | `show-details` is `never` by default, and `show-components` follows it. Values: `never`, `when-authorized`, `always` | [T] HealthEndpointProperties.java |
| AC-14 | The body of the root has `status`, `components` when they are shown, and `groups`: the names in order, left out when there are none | [T] SystemHealthDescriptor.java |
| AC-15 | A path below health that nothing has is 404. The path of a component is 404 too while components are not shown. The path of a group answers | [T] HealthEndpointSupport.java |
| AC-16 | The groups `liveness` and `readiness` are on by default, with no condition on the platform. Each holds only its own indicator: `livenessState` (broken is DOWN) and `readinessState` (refusing traffic is OUT_OF_SERVICE) | [T] AvailabilityProbesAutoConfiguration.java, ReadinessStateHealthIndicator.java |
| AC-17 | The documentation: no other indicator joins the two probe groups by default. Liveness should not depend on another system. For readiness it is a choice, made with `management.endpoint.health.group.readiness.include` | [R] endpoints.html, external state |
| AC-18 | A group that names a member that does not exist stops the start, unless a setting switches that check off | [R] endpoints.html, health groups |
| AC-19 | The indicator `db` asks the connection whether it is valid, or runs a query that was set. Its details are the name of the product and the query | [T] DataSourceHealthIndicator.java |
| AC-20 | The name of an indicator of the user's own is the name of its component without the ending `HealthIndicator` | [T] HealthContributorNameGenerator.java |
| AC-21 | Only the usual base class catches an exception of an indicator. It answers DOWN, with the class and the message of the exception as the detail `error` | [T] AbstractHealthIndicator.java |
| AC-22 | An indicator has no time limit. A warning is logged after 10 s | [T] HealthEndpointSupport.java |
| AC-23 | Answers are not cached by default. The setting for a cache covers only the root without a path | [T] CachingOperationInvokerAdvisor.java |
| AC-24 | In a servlet application the indicators run one after another | [T] HealthEndpointSupport.java |
| AC-25 | `GET /actuator/loggers` gives the levels, every logger with `configuredLevel` and `effectiveLevel`, and the groups. One logger gives `effectiveLevel` always, and `configuredLevel` when it has one | [A] loggers.html; [T] LoggersEndpoint.java |
| AC-26 | A POST with `{"configuredLevel":"DEBUG"}` sets the level and answers 204. A body without the member, or with null, clears it, also with 204 | [A] loggers.html |
| AC-27 | The levels are TRACE, DEBUG, INFO, WARN, ERROR, FATAL and OFF. Logback turns FATAL into ERROR. A level is read without regard to capitals. An unknown level is 400 | [T] LogLevel.java, LenientObjectToEnumConverterFactory.java |
| AC-28 | A GET of a logger that the logging system never made is 404. A POST to such a name makes the logger, and answers 204. The top logger is `ROOT` | [T] LogbackLoggingSystem.java |
| AC-29 | `GET /actuator/metrics` gives the names in order. One metric has `name`, `description`, `baseUnit`, `measurements` (each a `statistic` and a `value`) and `availableTags` | [A] metrics.html; [T] MetricsEndpoint.java |
| AC-30 | `tag=KEY:VALUE` filters, and may come several times. A value without a colon is 400. A tag that was used as a filter is left out of `availableTags`. An unknown metric and a filter that fits nothing are 404 | [T] MetricsEndpoint.java |
| AC-31 | Several `tag` values must all fit | † |
| AC-32 | The statistics are TOTAL, TOTAL_TIME, COUNT, MAX, VALUE, UNKNOWN, ACTIVE_TASKS and DURATION | [A] metrics.html |
| AC-33 | The metric of the server is `http.server.requests` by default. Since 4.2 a setting, `management.observations.conventions=open-telemetry`, changes the names to OpenTelemetry's: `http.server.request.duration` | [R] actuator/observability.html, semantic conventions |
| AC-34 | `info`: the parts for the build and for git are on and read two files that the build writes. The part that shows the settings below `info.` is off, and `management.info.env.enabled` switches it on. `info` is not exposed by default | [R] endpoints.html, info |
| AC-35 | `env` and `configprops` show `******` for every value by default | [R] endpoints.html, sanitization |
| AC-36 | A graceful stop is the default. One phase of the stop has 30 s | [R] web/graceful-shutdown.html; [T] LifecycleProperties.java |
| AC-37 | During a graceful stop readiness refuses traffic, liveness stays correct, and the probes over HTTP stop answering too | [R] endpoints.html, application lifecycle |
| AC-38 | For Kubernetes the documentation advises a sleep before the stop, at least as long as the longest request | [H] deployment/cloud.html |
| AC-39 | A tenth of the traces is sampled by default, by the decision of the caller and else by the ratio | [R] actuator/tracing.html; [T] TracingProperties.java |
| AC-40 | A log line gets the trace id and the span id in one pair of brackets when tracing is on. In the structured formats the names are `traceId` and `spanId` | [R] tracing.html, logging; [T] LogstashStructuredLogFormatter.java |
| AC-41 | The settings for OTLP changed their names between 4.0 and 4.2: `management.otlp.tracing.endpoint` is deprecated for `management.opentelemetry.tracing.export.otlp.endpoint` | [R] observability.html, OTLP |
| AC-42 | Since 4.1 a part of the `OTEL_` variables is mapped to Spring Boot's own settings: the switch, the propagators, the sampler, the exporter, the batches and the limits | [R] observability.html, environment variables |
| AC-43 | Spring sends W3C headers by default and reads W3C and B3 | [T] TracingProperties.java |

## 7. Spring's test support

| # | Fact | Ref |
|---|---|---|
| TE-1 | `@SpringBootTest` has four web environments: a mock without a server (the default), a real server on a random port, a real server on the set port, and none | [B] |
| TE-2 | The random port sets `server.port` to 0, and gives the management server a random port too when it has one of its own | [J] SpringBootTest.WebEnvironment |
| TE-3 | The settings of a test win over the command line | [R] features/external-config.html |
| TE-4 | Since 4.0 a test client is there only when the test asks for it with an annotation of its own | [M] |
| TE-5 | `@MockBean` is gone in 4.0. `@MockitoBean` replaces a component by its type, and makes one when none exists, unless the test asks for a strict replacement | [M]; [F] annotation-mockitobean.html |
| TE-6 | Which components a test replaces is a part of the key of the context cache, so each set of replacements builds a context of its own | [F] ctx-management/caching.html |
| TE-7 | The definitions of components may not override each other by default | [R] application-properties |
| TE-8 | The slices are one annotation for each kind of test, 19 in the table of 4.2. Each loads a fixed part of the auto-configuration and the components of some kinds. Two slices on one test are not supported | [R] test-auto-configuration/slices.html; [B] |
| TE-9 | The slice for web MVC has no server: it calls the controllers through a mock. It does not load plain components | [J] WebMvcTest; [B] |
| TE-10 | The JDBC slices run each test in a transaction and roll it back | [B] |
| TE-11 | `RestTestClient` is the test client. `TestRestTemplate` is deprecated since 4.2. With a random port the injected client resolves a path against the running server | [J] TestRestTemplate; [B] |
| TE-12 | A status of 4xx or 5xx is an answer for the test client, and no exception | [F] DefaultRestTestClient.java at v7.1.1 |
| TE-13 | A transactional test rolls back by default. With a real server, the server works in another transaction, which is not rolled back | [F] testcontext-framework/tx.html; [B] |
| TE-14 | `@ServiceConnection` on a container makes the connection details that override the settings of the connection. Flyway then migrates that container at the start | [R] testing/testcontainers.html; [H] data-initialization.html |
| TE-15 | The capture of output takes the text of standard out and standard error. No test support for structured log lines is named | [J] OutputCaptureExtension; [R] features/logging.html |
| TE-16 | The test pages that were read name no clock for tests. One scheduler has a setter for a clock | [F] SimpleAsyncTaskScheduler.java at v7.1.1 |
| TE-17 | In a test only a registry in memory holds the metrics, and no trace is sent, unless the test asks for it | [B] |
| TE-18 | The test clients carry no trace. A test of an incoming trace sends the `traceparent` header itself | [B] |
| TE-19 | The context cache is one for each process, holds 32 contexts by default, and so keeps several applications alive at once | [F] ctx-management/caching.html |
| TE-20 | Tests that replace components or share a database should not run in parallel | [F] parallel-test-execution.html |
| TE-21 | The test starter brings JUnit Jupiter, AssertJ, Hamcrest, Mockito and Awaitility. TestNG and Spock work too | [R] testing/index.html; [B] |
| TE-22 | OpenTelemetry's Java SDK has an exporter of spans in memory for tests, with a list of the finished spans and a reset | [C4] |

## 8. What was not verified

- AC-4 and AC-5: the exact status of a write under `read-only`, and of an endpoint that is not exposed. Neither is documented.
- AC-31, and the versions in which `info` and `env` changed their defaults.
- AC-27 and AC-28 hold for Logback. Log4j2 was not read.
- OT-28 is from memory.
- Every row of section 10.
- Whether opentelemetry-cpp counts the spans that its batch processor drops. Nobody read its code.
- No collector was run. Nobody sent a batch and read what arrived.
- Micrometer and Logback were read on their main branches, and not at the versions that Spring Boot 4.2.1 pins.

## 9. What the first judge recorded

`tests/acceptance/timewarp/answers/problem-details.json` holds the answers of the original, Spring Boot 4.0.7. They are measured, not read.

| # | Fact |
|---|---|
| JU-1 | `GET /actuator/health` is 200 with `{"groups":["liveness","readiness"],"status":"UP"}`, and 503 with `"status":"DOWN"` while the database is stopped |
| JU-2 | `GET /actuator/health/liveness` and `/readiness` are 200 with `{"status":"UP"}`, also while the database is stopped |
| JU-3 | `GET /actuator/health/nothing` and `GET /actuator/env` are 404. The first has no body, and neither have an unknown logger and an unknown metric. The second has the error body of the application |
| JU-4 | A logger: `{"effectiveLevel":"INFO"}`. After a POST of `{"configuredLevel":"DEBUG"}`, which is 204: `{"configuredLevel":"DEBUG","effectiveLevel":"DEBUG"}`, and a logger below it has `{"effectiveLevel":"DEBUG"}`. `LOUD` is 400. Null is 204 and clears the level. An unknown logger is 404 |
| JU-5 | A counter: `{"availableTags":[],"measurements":[{"statistic":"COUNT","value":28.0}],"name":"timewarp.events.received"}`. With a tag: `availableTags` holds `{"tag":"verdict","values":[...]}`, and `?tag=verdict:STORED` gives the count of that value alone. An unknown metric is 404 |
| JU-6 | The answers for a logger and for a metric carry `Content-Disposition: inline;filename=f.txt`. Spring MVC adds it to a path whose last part has a dot |
| JU-7 | The answers of the actuator carry the header that the application's own filter adds to every answer |
| JU-8 | The values of the tag `verdict` come as `["STORED","BYTE_IDENTICAL","REJECTED"]`. That is the order in which the judge's requests first made each value |
| JU-9 | The answer for a counter has no `baseUnit`: the counters of the original have no unit |

## 10. Facts that the review of the headers added

A reviewer attacked the first headers and named facts that this file did not have. The designer read none of these pages. Each row is
a claim until a fact checker reads the page, so each carries †.

| # | Fact | Where it comes from |
|---|---|---|
| R2-1 † | A resource names its SDK: `telemetry.sdk.name`, `telemetry.sdk.language` and `telemetry.sdk.version`. The language of C++ is `cpp` | The designer's memory of [O7] |
| R2-2 † | The value of `OTEL_EXPORTER_OTLP_HEADERS` is a list of `key=value` with commas, in the form of W3C Baggage: a value is percent-encoded | The reviewer read [O3] |
| R2-3 † | A `tracestate` that is too long loses whole members: first those of more than 128 characters, then members from the end | The reviewer read [W1] |
| R2-4 † | A periodic metric reader sends once more when the SDK shuts down | The reviewer read [O12] |
| R2-5 † | A sampler by ratio decides from the trace id alone. So a caller who chooses the trace id chooses the outcome | The reviewer ran the rule of [O8] by hand |
| R2-6 † | Spring Boot gives a timer the `baseUnit` `seconds` | The reviewer's memory |
| R2-7 † | A page in a browser can send a POST with `text/plain` to another site without asking that site first. With `application/json` the browser asks first | The reviewer's memory of the Fetch standard |
| R2-8 † | `management.health.db.enabled` as `false` takes the indicator `db` away | The designer's memory of [R] endpoints.html |
| R2-9 † | A Kubernetes probe asks every 10 seconds by default, and takes a pod out after three failures | The designer's memory |
| R2-10 † | Spring Boot reads a key with dots in a YAML file as the same key in nested form | The designer's memory |
| R2-11 † | A Kubernetes probe waits one second for its answer by default | The reviewer's memory, and the designer's |

## References

- SC https://github.com/open-telemetry/semantic-conventions/blob/v1.46.0
- SP https://github.com/open-telemetry/opentelemetry-specification/blob/v1.64.0/specification
- O1 https://opentelemetry.io/docs/specs/otlp/
- O3 https://opentelemetry.io/docs/specs/otel/protocol/exporter/
- O4 https://opentelemetry.io/docs/languages/sdk-configuration/otlp-exporter/
- O5 https://opentelemetry.io/docs/specs/otel/configuration/sdk-environment-variables/
- O7 https://opentelemetry.io/docs/specs/otel/resource/sdk/
- O8 https://opentelemetry.io/docs/specs/otel/trace/sdk/
- O9 https://opentelemetry.io/docs/specs/semconv/otel/sdk-metrics/
- O10 https://opentelemetry.io/docs/specs/otel/trace/api/
- O11 https://opentelemetry.io/docs/specs/otel/metrics/api/
- O12 https://opentelemetry.io/docs/specs/otel/metrics/sdk/
- O13 https://opentelemetry.io/docs/specs/otel/metrics/sdk_exporters/otlp/
- O16 https://opentelemetry.io/docs/specs/otel/context/api-propagators/
- W1 https://www.w3.org/TR/trace-context/
- W2 https://www.w3.org/TR/trace-context-2/
- C1 https://github.com/open-telemetry/opentelemetry-cpp/blob/main/README.md
- C2 https://github.com/open-telemetry/opentelemetry-cpp/blob/main/docs/dependencies.md
- C3 https://api.github.com/repos/open-telemetry/opentelemetry-cpp/releases/latest
- C4 https://github.com/open-telemetry/opentelemetry-java/blob/main/sdk/testing/src/main/java/io/opentelemetry/sdk/testing/exporter/InMemorySpanExporter.java
- R https://docs.spring.io/spring-boot/reference (the pages of 4.2.0)
- A https://docs.spring.io/spring-boot/api/rest/actuator
- H https://docs.spring.io/spring-boot/how-to
- J https://docs.spring.io/spring-boot/api/java/org/springframework/boot
- T https://github.com/spring-projects/spring-boot/tree/v4.2.1 (the file with that name)
- B https://docs.spring.io/spring-boot/reference/testing/spring-boot-applications.html
- M https://github.com/spring-projects/spring-boot/wiki/Spring-Boot-4.0-Migration-Guide
- F https://docs.spring.io/spring-framework/reference/testing and, for a source file, https://github.com/spring-projects/spring-framework/tree/v7.1.1
