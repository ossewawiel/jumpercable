// jumper-telemetry: traces and metrics of a service, with the names of OpenTelemetry, sent to a collector over OTLP.
// One include for the module (AG-05). The starter does the usual work, and a user writes code only for a span, a
// counter or a histogram of the program's own.
// Contracts: OPS-02, OPS-03, OPS-04, CTX-01 for the trace, and the last step of APP-02. Cloud rules: CN-17, CN-18,
// CN-20. Records: D-75, D-76, D-77, D-82.
//
//     class Checkout {
//     public:
//         Checkout(shop::Orders& orders, jumper::Telemetry& telemetry)                 // jumper::deps<shop::Orders, jumper::Telemetry>{}
//             : orders_(orders), telemetry_(telemetry), placed_(telemetry.counter("shop.orders.placed", "{order}")) {}
//         long long place(const Basket& basket) {
//             const long long id = telemetry_.span("place order", [&] { return orders_.place(basket.customer, basket.lines); });
//             placed_.add(1, {{"shop.channel", basket.channel}});
//             return id;
//         }
//     };
//     int main(int argc, char** argv) {
//         return jumper::run(argc, argv, jumper::starters::async, jumper::starters::web, jumper::starters::telemetry, shop);
//     }
//
// In this file, in this order: `jumper::Attribute`, `jumper::Span`, `jumper::Counter`, `jumper::Histogram`,
// `jumper::Telemetry`, the starter with what it records and its settings, the codes. Each rule stands at the call or
// at the setting that it is about.
//
// What holds everywhere:
//   - A name is a text in quotes: of a span, of an instrument, of a unit and of an attribute. The compiler checks it.
//     What changes from call to call is the value of an attribute of a span, and never a part of a name.
//   - No call here waits for the collector, and none throws because of it. The end of a span, `add` and `record` are
//     a few writes to memory. Every call is safe from any thread.
//   - Take `jumper::Telemetry&` in the constructor, and make each counter and each histogram there, once. A class
//     that a unit test builds by hand takes `jumper::Telemetry::none()`.
//   - This never leaves the process, whatever is set: the query of a URL (`url.query` is not sent, and `url.full`
//     ends before the `?`), a header, a body, the address and the identity of the caller, a value of an SQL
//     statement, the text of an exception or of a `jumper::Error`, and a secret setting, but for
//     `otel.exporter.otlp.headers`, which goes to the collector. A failure shows as `error.type` alone. `url.path` is
//     sent, as the conventions require: keep a person's name and a token out of a path. What an attribute of the
//     program's own holds is the program's choice: nothing that a log line may not hold.
#pragma once

#include <jumper/async/async.hpp>
#include <jumper/base/context.hpp>
#include <jumper/base/error.hpp>
#include <jumper/container/container.hpp>
#include <jumper/telemetry/detail/parts.hpp>

#include <chrono>
#include <cstdint>
#include <initializer_list>
#include <string_view>
#include <type_traits>
#include <utility>

// A name in this header may be the same as a global name in the user's file. That is no fault, so the compiler stays quiet about it here.
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(push)
#pragma warning(disable : 4456 4457 4458 4459)
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wshadow"
#endif

namespace jumper {

/// One fact about a span or about a point of a metric: a name in quotes and a value. The value is a number, a `bool`
/// or a text. Write it in the call, as below: it holds no copy of a text, so it must not outlive its line.
///
///     placed_.add(1, {{"shop.channel", basket.channel}, {"shop.express", basket.express}});
class Attribute {
public:
    template <class V> Attribute(detail::attribute_name name, const V& value) noexcept : name_(name.text()) {
        constexpr bool fits = detail::is_attribute_value<V>;
        static_assert(fits, "jumper: the value of an attribute is a number, a bool or a text. Turn anything else into a text first, and keep it short: "
                            "an attribute is no place for a whole object");
        if constexpr (fits) value_ = detail::attribute_value_of(value);
    }
    // Not offered: a name that is made while the program runs.
    template <class N, class V>
        requires(!std::is_array_v<N>)
    Attribute(const N&, const V&) noexcept {
        static_assert(detail::never<N, V>, "jumper: the name of an attribute is a text in quotes: {\"shop.channel\", channel}. What changes is its value");
    }
    std::string_view name() const noexcept { return name_; }
    const detail::attribute_value& value() const noexcept { return value_; } // For the library.

private:
    std::string_view name_;
    detail::attribute_value value_;
};

/// The span of the code that runs: the innermost `Telemetry::span`, or the span of the request. It adds facts to
/// that span, in the line that gets it:
///
///     jumper::Span::current().set("shop.lines", basket.lines.size()).set("shop.express", basket.express);
///     if (stock < wanted) jumper::Span::current().fail("out_of_stock");
///
/// It cannot be kept in a variable: after a `co_await` it could be the span of other work. Every call does nothing
/// outside a span, in a trace that is not sampled, without the starter, and after the span has ended. Work that
/// outlives its span, such as a task that a request started in a scope, still runs under it: a new
/// `Telemetry::span` there is a child of the ended span.
class Span {
public:
    static Span current() noexcept;

    /// Sets one attribute of the span. A second call with the same name replaces the value. One span keeps 128
    /// attributes, and a text of at most 1024 bytes: more is cut.
    template <class V> Span&& set(detail::attribute_name name, const V& value) && noexcept {
        put(Attribute{name, value});
        return std::move(*this);
    }

    /// Marks the span as an error, with this word as `error.type`. The word is the same for every failure of its kind.
    /// The word stays when an exception leaves the span afterwards. Without `fail`, the exception gives the word: see
    /// `Telemetry::span`.
    void fail(detail::error_type type) && noexcept { failed(type.text()); }

    // Not offered: a span in a variable, a name that is no text in quotes, and the names that other libraries have for `set`.
    template <class X = void> void set(detail::anything, detail::anything) const& {
        static_assert(detail::never<X>, "jumper: use the span in the line that gets it, with a name in quotes: jumper::Span::current().set(\"shop.lines\", 3). "
                                        "A span that is kept may have ended, and after a co_await it may be the span of other work");
    }
    template <class X = void> void fail(detail::anything) const& {
        static_assert(detail::never<X>, "jumper: use the span in the line that gets it, with a word in quotes: jumper::Span::current().fail(\"out_of_stock\"). "
                                        "A span that is kept may have ended, and after a co_await it may be the span of other work");
    }
    template <class... A> void set_attribute(A&&...) {
        static_assert(detail::never<A...>, "jumper: write set(name, value): jumper::Span::current().set(\"shop.lines\", 3)");
    }
    template <class... A> void tag(A&&...) {
        static_assert(detail::never<A...>, "jumper: write set(name, value): jumper::Span::current().set(\"shop.lines\", 3)");
    }
    template <class... A> void setAttribute(A&&... given) { set_attribute(std::forward<A>(given)...); }

    explicit Span(detail::span_state* state) noexcept : state_(state) {} // For the library. Null: a span that does nothing.
    Span(const Span&) = delete;
    Span& operator=(const Span&) = delete;

private:
    void put(const Attribute& one) noexcept;
    void failed(std::string_view type) noexcept;
    detail::span_state* state_;
};

/// A number that only grows: orders placed, bytes sent. It comes from `Telemetry::counter`.
class Counter final {
public:
    /// Adds 1, or `by`, to the sum without attributes. A `by` below zero adds nothing, because a counter only grows.
    void add() noexcept { count(1, {}); }
    template <class N> void add(N by) noexcept { count(detail::counted(by), {}); }
    /// Adds to the sum with exactly these attributes. Each different set is a sum of its own, and one counter keeps
    /// 2000 sets: what comes after is counted under one set with `otel.metric.overflow` as true. So the values are few
    /// and fixed: a channel, a verdict, a kind. Never an id. A text is cut at 1024 bytes.
    template <class N> void add(N by, std::initializer_list<Attribute> attributes) noexcept { count(detail::counted(by), attributes); }
    template <class N> void add(N by, Attribute one) noexcept { count(detail::counted(by), {one}); } // `placed.add(1, {"shop.channel", "web"})`
    void add(std::initializer_list<Attribute> attributes) noexcept { count(1, attributes); }

    // Not offered: the attributes without braces, and Micrometer's word.
    template <class N, class A, class B, class... More> void add(N, A&&, B&&, More&&...) {
        static_assert(detail::never<N, A, B>, "jumper: an attribute is a pair in braces: placed.add(1, {{\"shop.channel\", channel}})");
    }
    template <class... A> void increment(A&&...) {
        static_assert(detail::never<A...>, "jumper: write add(): placed.add(), or placed.add(3), or placed.add(1, {{\"shop.channel\", \"web\"}})");
    }

    explicit Counter(detail::counter_state& state) noexcept : state_(&state) {} // For the library.
    Counter(const Counter&) = delete;
    Counter& operator=(const Counter&) = delete;

private:
    void count(std::uint64_t by, std::initializer_list<Attribute> attributes) noexcept;
    detail::counter_state* state_;
};

/// Many values of one kind, kept as a count, a sum and the counts between fixed bounds: how long a step took, how
/// large an upload was. It comes from `Telemetry::histogram`.
///
///     const auto began = std::chrono::steady_clock::now();
///     ...
///     pricing_.record(std::chrono::steady_clock::now() - began);          // a histogram with the unit "s"
class Histogram final {
public:
    /// Records one value, in the unit of the histogram. A value below zero, an infinite one and one that is no
    /// number are not recorded. The attributes follow the rules of `Counter::add`.
    void record(double value) noexcept { record(value, std::initializer_list<Attribute>{}); }
    void record(double value, std::initializer_list<Attribute> attributes) noexcept;
    void record(double value, Attribute one) noexcept { record(value, {one}); }
    /// Records a length of time in seconds, whatever the unit of the histogram says. So give that histogram the unit `s`.
    template <class R, class P> void record(std::chrono::duration<R, P> took) noexcept { record(std::chrono::duration<double>(took).count()); }
    template <class R, class P> void record(std::chrono::duration<R, P> took, std::initializer_list<Attribute> attributes) noexcept {
        record(std::chrono::duration<double>(took).count(), attributes);
    }
    template <class R, class P> void record(std::chrono::duration<R, P> took, Attribute one) noexcept { record(std::chrono::duration<double>(took).count(), {one}); }

    explicit Histogram(detail::histogram_state& state) noexcept : state_(&state) {} // For the library.
    Histogram(const Histogram&) = delete;
    Histogram& operator=(const Histogram&) = delete;

private:
    detail::histogram_state* state_;
};

/// A component of the starter `telemetry`: the door to spans and metrics of the program's own.
class Telemetry final {
public:
    /// Runs plain code inside a new span, and returns what the code returns. The span is a child of the span of the
    /// code that calls, and the first span of a new trace when there is none. It ends when the code returns.
    ///
    ///     const long long total = telemetry_.span("price order", [&] { return price(basket); });
    ///
    /// While the code runs, `jumper::Context::current().trace()` is the new span, so a log line and a call of
    /// another service inside it belong to it.
    /// An exception that leaves the code makes the span an error and passes on unchanged. `error.type` is the code of a
    /// `jumper::Error`, and `_OTHER` for any other exception. A `jumper::Cancelled` is no error.
    template <class F>
        requires std::is_invocable_v<F&>
    decltype(auto) span(detail::span_name name, F&& work) {
        using made = std::remove_cvref_t<std::invoke_result_t<F&>>;
        static_assert(!std::is_base_of_v<detail::task_mark, made>, "jumper: this lambda only makes the task, and the span would end before the task runs. "
                                                                   "Pass the task itself: co_await telemetry.span(\"reserve stock\", reserve(order))");
        static_assert(!detail::is_a_pool_call<made>, "jumper: this lambda only returns jumper::blocking(...), and the span would end before that call runs. "
                                                     "Put the span inside it: co_await jumper::blocking([&] { telemetry.span(\"write invoice\", [&] { ... }); })");
        detail::span_scope here(*state_, name);
        try {
            return std::forward<F>(work)();
        } catch (...) {
            here.failed_by_what_is_caught();
            throw;
        }
    }

    /// Runs a task inside a new span. The span begins when the result is awaited, and ends when the task has ended,
    /// also when it was cancelled or ran out of time.
    ///
    ///     co_await telemetry_.span("reserve stock", stock_.reserve(basket));
    ///
    /// A call that blocks is no task (see `jumper::blocking`). Its span goes inside it, around the plain code:
    ///
    ///     co_await jumper::blocking([&] { telemetry_.span("write invoice", [&] { files_.write(invoice); }); });
    template <class T> Task<T> span(detail::span_name name, Task<T> work) { return detail::in_span(*state_, name, std::move(work)); }
    // Not offered: `jumper::blocking` as the work. The line says what `jumper::blocking` says everywhere.
    template <class R> Task<R> span(detail::span_name, detail::pool_call<R>&& call) { return Task<R>(std::move(call)); }

    // Not offered: a name that is made while the program runs. It would be a new name for every order.
    template <class N, class W>
        requires(!std::is_array_v<N>)
    void span(const N&, W&&) {
        static_assert(detail::never<N, W>, "jumper: the name of a span is a text in quotes, the same for every call: telemetry.span(\"place order\", ...). "
                                           "What changes is an attribute: jumper::Span::current().set(\"shop.order\", id)");
    }
    // Not offered: a span without its work or with more than its work, and a span that is ended elsewhere.
    template <class... More>
        requires(sizeof...(More) != 1)
    void span(detail::span_name, More&&...) {
        static_assert(detail::never<More...>, "jumper: a span takes its name and its work, and is the scope of that work: telemetry.span(\"place order\", [&] { ... }). "
                                              "An attribute is set inside: jumper::Span::current().set(\"shop.order\", id)");
    }
    template <class... A> void start_span(A&&...) {
        static_assert(detail::never<A...>, "jumper: a span is the scope of its code: telemetry.span(\"place order\", [&] { ... }), "
                                           "or co_await telemetry.span(\"place order\", task())");
    }

    /// The counter with this name, made on first use. The unit is OpenTelemetry's: a word in braces for a count,
    /// `{order}`, and `By` for bytes. The reference is good until the application is destroyed.
    /// Throws jumper::Error with JUMPER-TELEMETRY-0002 when the name was first used with another unit, or for a histogram.
    Counter& counter(detail::instrument_name name, detail::unit_name unit = "");

    /// The histogram with this name, made on first use. A length of time has the unit `s`, and its name ends in
    /// `.duration`. The bounds follow from the unit, and 0.1 has no way to set them:
    ///   - `s`: 0.005, 0.01, 0.025, 0.05, 0.075, 0.1, 0.25, 0.5, 0.75, 1, 2.5, 5, 7.5, 10.
    ///   - any other: 0, 5, 10, 25, 50, 75, 100, 250, 500, 750, 1000, 2500, 5000, 7500, 10000.
    /// Throws jumper::Error with JUMPER-TELEMETRY-0002 as `counter` does.
    Histogram& histogram(detail::instrument_name name, detail::unit_name unit = "");

    // Not offered: a name that is made while the program runs, and Micrometer's names.
    template <class N, class... U>
        requires(!std::is_array_v<N>)
    Counter& counter(const N&, U&&...) {
        static_assert(detail::never<N>, "jumper: the name of a counter is a text in quotes: telemetry.counter(\"shop.orders.placed\"). "
                                        "What differs from call to call is an attribute: placed.add(1, {{\"shop.channel\", channel}})");
        return counter("jumper.none");
    }
    template <class N, class... U>
        requires(!std::is_array_v<N>)
    Histogram& histogram(const N&, U&&...) {
        static_assert(detail::never<N>, "jumper: the name of a histogram is a text in quotes: telemetry.histogram(\"shop.pricing.duration\", \"s\"). "
                                        "What differs from call to call is an attribute: pricing.record(took, {{\"shop.channel\", channel}})");
        return histogram("jumper.none");
    }
    template <class... A> Histogram& timer(A&&...) {
        static_assert(detail::never<A...>, "jumper: a timer is a histogram in seconds: telemetry.histogram(\"shop.pricing.duration\", \"s\"), "
                                           "and then pricing.record(std::chrono::steady_clock::now() - began)");
        return histogram("jumper.none");
    }
    template <class... A> void gauge(A&&...) {
        static_assert(detail::never<A...>, "jumper: 0.1 has a counter and a histogram, and no gauge yet. For a value that goes up and down, "
                                           "record it in a histogram each time it changes");
    }

    /// How many sampled spans never reached the collector since the start (OPS-03): the queue was full, the collector
    /// did not take them in time, or the application stopped first. The counter `jumper.telemetry.span.dropped` has
    /// the same number, with `reason` as `queue_full`, `export_failed` or `stopped`.
    std::uint64_t dropped_spans() const noexcept;

    /// A telemetry that records nothing and sends nothing, for a class that a unit test builds by hand. It lives as
    /// long as the process, and two tests share nothing through it.
    static Telemetry& none() noexcept;

    explicit Telemetry(detail::telemetry_state& state) noexcept : state_(&state) {} // For the library.
    Telemetry(const Telemetry&) = delete;
    Telemetry& operator=(const Telemetry&) = delete;

private:
    detail::telemetry_state* state_;
};

namespace starters {
/// Gives `jumper::Telemetry`, records every request and every call of another service, and sends spans and metrics
/// to a collector. It needs `jumper::starters::async`. Without `jumper::starters::web` and without
/// `jumper::starters::http_client` it records only what the program records itself.
///
/// What it records with no code (OPS-02). The names are those of OpenTelemetry's semantic conventions 1.46.0, the
/// stable ones only, and every batch carries that version as its schema URL.
///   - A span of the kind SERVER for every request that the server hands to the application. It begins before every
///     middleware of the program, whatever `order()` says, so the 401 of a login has one too. Its name is the method
///     and the route, `GET /orders/{id}`, and the method alone when no route fits. It has `http.request.method`,
///     `url.path`, `url.scheme`, `http.route`, `http.response.status_code`, `server.address`, `server.port` and
///     `network.protocol.version`. A status from 500 on makes it an error, with the status as `error.type`.
///   - The method is CONNECT, DELETE, GET, HEAD, OPTIONS, PATCH, POST, PUT, QUERY or TRACE. Any other is `_OTHER`, the
///     name then begins with `HTTP`, and the method as sent is not recorded: a stranger cannot make new names. A
///     HEAD request is `HEAD /orders/{id}`, with the route of its GET.
///   - A point in the histogram `http.server.request.duration`, in seconds, for the same requests, with
///     `http.request.method`, `url.scheme`, `http.route`, `http.response.status_code` and `error.type`.
///   - A request that its time limit, a stop or its client ended has a span and a point without a status: the
///     server sends its 503 after the work has ended. Ended by its limit or by a stop, it is an error, with
///     `error.type` as `timeout` or `stopped`. Ended by its client, it is none. An answer that the server makes
///     itself, before any middleware, has no span and no point: a request that it cannot read, or one too large.
///   - A span of the kind CLIENT, and a point in `http.client.request.duration`, for every call of
///     `jumper::HttpClient` and of its awaiting form. Its name is the method. It has `http.request.method`,
///     `server.address`, `server.port`, `url.full` and `http.response.status_code`, and the point has all of these
///     but `url.full`, and `error.type`. A status from 400 on, and a call that got no answer, make the span an error.
///   - Every batch names its sender: `service.name`, `telemetry.sdk.name` as `jumpercable`, `telemetry.sdk.language`
///     as `cpp`, `telemetry.sdk.version`, and what `otel.resource.attributes` adds.
///   - 0.1 records no span for an SQL statement, and sends no log lines to the collector (D-82).
///
/// The trace of a request (CN-20):
///   - A request with a `traceparent` header that can be read goes on with that trace, as W3C Trace Context says: the
///     trace id stays, the server span is a child of the caller's span, and the flag "sampled" is the caller's. A
///     header that cannot be read starts a new trace, and is never a fault.
///   - `tracestate` travels with the trace. The library does not read it, and sends it on. One of more than 512
///     characters loses whole members: first those of more than 128 characters, then from the end.
///   - Every call of `jumper::HttpClient` sends `traceparent`, with the id of its own client span, and `tracestate`.
///   - Every log line of code that runs in a trace has its `trace_id` and `span_id` (OPS-04). jumper-log does that,
///     also without this starter. With it, the span id is that of the innermost span.
///
/// The start and the stop:
///   - `jumper::Telemetry` starts and stops in the phase `infrastructure`: first up and last down, so a span of a
///     stop function still gets out (APP-02).
///   - Its stop function sends the metrics once, and then the spans that wait, and tries nothing twice. It has what
///     is left of `jumper.stop.timeout` less a tenth of a second, and at most 2 seconds, in real time also under a
///     `jumper::TestClock`. What did not go is dropped and counted, and one log line says how many. So a collector
///     that does not answer never makes a stop incomplete.
///   - After a stop that another component made incomplete, this stop function may never run (APP-03). What waits is
///     then lost with the process.
///
/// The settings have the names of OpenTelemetry's environment variables, in small letters with dots. So
/// `OTEL_EXPORTER_OTLP_ENDPOINT` in the environment sets `otel.exporter.otlp.endpoint`, by the rule of every setting
/// (CFG-02). A bare number is milliseconds, here as there, and an empty value counts as not set. A variable of
/// OpenTelemetry that is not in this list is passed over, as every unknown variable is (CFG-04), and the same key in
/// a file stops the start: `otel.logs.exporter`, `otel.exporter.otlp.traces.headers`. A value that 0.1 cannot follow
/// stops the start with JUMPER-TELEMETRY-0001. OpenTelemetry's own SDKs log a warning and go on.
///   - `otel.sdk.disabled`, false. With `true`, nothing is recorded and nothing is sent. `jumper::Telemetry` is still there.
///   - `otel.service.name`, none: `service.name`. Without it the name is `unknown_service:` and the name of the program.
///   - `otel.resource.attributes`, none: more facts about the service, as `key1=value1,key2=value2`.
///   - `otel.traces.exporter` and `otel.metrics.exporter`, `otlp`: or `none`, which sends nothing of that kind.
///   - `otel.exporter.otlp.endpoint`, `http://localhost:4318`. The path of the kind is added to it.
///     `otel.exporter.otlp.traces.endpoint` and `otel.exporter.otlp.metrics.endpoint` are used as they are. 0.1 has
///     no TLS (JUMPER-HTTP-0002), so an address with `https` stops the start: send to a collector on the same host or
///     in the same pod. An address with a user in it stops the start too. No fault and no log line shows an
///     endpoint whole: they show its scheme, host and port, and never its path or its query, which can hold a key.
///     `--jumper-config` shows `******`.
///   - `otel.exporter.otlp.headers`, none: `key1=value1,key2=value2`, sent with every batch. A pair is split at its
///     first `=`, and the value is decoded from `%XX`, so a space is `%20` and a comma `%2C`. It is a secret: give it
///     in the environment, as `OTEL_EXPORTER_OTLP_HEADERS`. Without TLS it crosses the network in the clear.
///   - `otel.exporter.otlp.protocol`, `http/protobuf`, and `otel.exporter.otlp.compression`, `none`. 0.1 has no other
///     value: `grpc` stops the start.
///   - `otel.exporter.otlp.timeout`, 10s, in real time: all the time that one batch has, with every new try. A new
///     try follows only the answers 408, 429, 502, 503 and 504, and a connection that failed, after a wait that
///     grows with each try. After the time, or after another answer, the batch is dropped and counted. The first
///     batch that fails writes one log line at `warn`, with the host and the port, and the first one that arrives
///     after it writes one at `info`.
///   - `otel.bsp.max.queue.size`, 2048: the spans that wait. The texts of their attributes take at most 8MB together,
///     whatever this setting says: 2,048 spans with 128 texts of 1024 bytes each would take 256MB. A span that finds
///     the queue full, by either count, is dropped at once and counted, as `queue_full`.
///     `otel.bsp.schedule.delay`, 5s, and `otel.bsp.max.export.batch.size`, 512 and at most the size of
///     the queue: a batch leaves when the delay is over, or when that many spans wait, as one POST of Protobuf to
///     `/v1/traces`. One batch is on its way at a time, and the next waits in the queue.
///   - `otel.metric.export.interval`, 60s: so often all sums go to `/v1/metrics`. A send that fails loses nothing,
///     because the next one carries the same sums, grown. The delay and the interval run on the clock of the
///     application, so a `jumper::TestClock` moves them.
///   - `otel.traces.sampler`, `parentbased_always_on`, and `otel.traces.sampler.arg`, 1.0: which traces are recorded.
///     `always_on` and `always_off` take all or none. `traceidratio` takes the share `arg`, from 0 to 1, by the
///     trace id. The three names with `parentbased_` do what the caller's flag says when a caller sent one, and
///     use the named sampler for a trace that begins here. "One in ten of what begins here" is
///     `parentbased_traceidratio` with 0.1. In a YAML file, write both keys whole, each on a line of its own:
///     `otel.traces.sampler: parentbased_traceidratio` and `otel.traces.sampler.arg: 0.1`. No nesting: there
///     `sampler` would be a value and a block at once.
///   - `otel.propagators`, `tracecontext`. A list with `tracecontext` in it is followed as far as 0.1 can: `baggage`,
///     `b3` and every other name is left out, and one log line at `warn` names them at the start. A list without
///     `tracecontext` stops the start.
///   - `jumper.telemetry.follow-caller`, true: whether the trace of a request is the caller's. With `true`, the
///     caller chooses the trace id and says whether the trace is sampled. That is right inside a cluster, and it is
///     Spring Boot's way. A stranger can then make this service record every request of his, or none. Of the
///     samplers only `always_on` and `always_off` take that choice from him: one with `parentbased_` does what his
///     flag says, and one by ratio decides by the trace id, which he chose. With `false`, the service
///     reads neither `traceparent` nor `tracestate` of a request: each request begins a trace of its own, and the
///     sampler decides alone. Set `false` on a service that strangers reach, unless a proxy in front removes both
///     headers.
inline constexpr Starter telemetry{"telemetry", detail::telemetry_parts};
} // namespace starters

namespace codes {
/// A setting of this starter that 0.1 cannot follow. It is found at the start, before anything is sent, and by
/// `--jumper-check`. Details: `key`, `value` (`******` for the headers, and the scheme, host and port of an
/// endpoint), and `why`: `tls` (an address with `https`), `address` (an address that is no URL of HTTP, or that has
/// a user in it), `protocol`, `compression`, `exporter`, `sampler`, `ratio` (not from 0 to 1), `propagator` (a
/// list without `tracecontext`), `pairs` (headers or resource attributes that are not `key=value` with commas
/// between them) or `batch` (a batch larger than the queue).
inline constexpr Code telemetry_setting_refused{"JUMPER-TELEMETRY-0001"};
/// A counter or a histogram was asked for under a name that is in use with another kind or another unit. It is
/// thrown by the call, so in the constructor of the second component. Details: `name`, `kind` and `unit` as asked,
/// and `first_kind` and `first_unit`.
inline constexpr Code instrument_differs{"JUMPER-TELEMETRY-0002"};
} // namespace codes

} // namespace jumper

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
