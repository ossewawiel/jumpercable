// jumper-telemetry: traces and metrics of a service, with the names of OpenTelemetry, sent to a collector over OTLP.
// One include for the module (AG-05). The starter does the usual work, and a user writes code only for a span, a
// counter or a histogram of the program's own.
// Contracts: OPS-02, OPS-03, OPS-04, CTX-05, and the last step of APP-02. Records: D-75, D-76, D-77, D-82.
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
// `jumper::Telemetry`, the starter, the codes.
//
// What the starter does with no code of the user's (OPS-02). The names are those of OpenTelemetry's semantic
// conventions 1.46.0, and only the stable ones. Every batch carries that version as its schema URL.
//   - A span of the kind SERVER for every request that reaches the middleware. Its name is the name of the route,
//     `GET /orders/{id}`, and the method alone when no route fits. It has `http.request.method`, `url.path`,
//     `url.scheme`, `http.route`, `http.response.status_code`, `server.address`, `server.port` and
//     `network.protocol.version`. A status from 500 on makes the span an error, with the status as `error.type`.
//   - A point in the histogram `http.server.request.duration`, in seconds, for the same requests, with
//     `http.request.method`, `url.scheme`, `http.route`, `http.response.status_code` and `error.type`.
//   - A span of the kind CLIENT, and a point in `http.client.request.duration`, for every call of
//     `jumper::HttpClient` and of its awaiting form. Its name is the method. It has `http.request.method`,
//     `server.address`, `server.port`, `url.full` and `http.response.status_code`. A status from 400 on, and a call
//     that got no answer, make the span an error.
//   - The answers that the server makes itself, before any middleware runs, have no span and no point: a request
//     that it cannot read, or one that is too large (D-82).
//   - A span and a duration for each SQL statement are not in 0.1 (D-82).
//
// What never leaves the process, whatever is set:
//   - The query of a URL: `url.query` is not sent, and `url.full` ends before the `?`. A query can hold a token.
//   - A header and a body, of a request or of an answer. The address of the caller. The identity of the caller.
//   - A value of an SQL statement, and the text of an exception or of a `jumper::Error`. A failure shows as
//     `error.type` alone: the code of a `jumper::Error`, such as `JUMPER-SQL-0003`, and `_OTHER` for anything else.
//   - A secret setting. `otel.exporter.otlp.headers` is one.
//   `url.path` is sent, as the conventions require. Keep a person's name, an address and a token out of a path.
//   What an attribute of the program's own holds is the program's own choice: put nothing there that a log line
//   may not hold.
//
// The trace of a request (CTX-05):
//   - A request with a `traceparent` header that can be read goes on with that trace, as W3C Trace Context says:
//     the trace id stays, the server span is a child of the caller's span, and the flag "sampled" is the caller's.
//     A header that cannot be read starts a new trace, and is never a fault. `tracestate` travels with the trace:
//     the library does not read it, keeps at most 512 characters of it, and sends it on unchanged.
//   - Every call of `jumper::HttpClient` sends `traceparent`, with the id of its own client span, and `tracestate`.
//   - `jumper::Context::current().trace()` is the trace and the span of the code that runs. Inside
//     `Telemetry::span` it is the new span. `Context::with_trace` with another trace id drops the `tracestate`.
//   - Every log line has `trace_id` and `span_id` of the code that writes it (OPS-04). That needs no telemetry:
//     jumper-log reads the context. With this starter, the span id is that of the innermost span.
//   - The caller decides by default whether a trace is sampled: `parentbased_always_on`. A service that anybody
//     can reach should not obey that flag. Set `otel.traces.sampler` to `traceidratio` there: the trace id of the
//     caller stays, and the service decides alone.
//
// Sending (OPS-03):
//   - Spans wait in a queue of `otel.bsp.max.queue.size`. A span that finds the queue full is dropped at once. No
//     request ever waits for the queue or for the collector: the end of a span is a few writes to memory.
//   - A batch leaves when `otel.bsp.schedule.delay` is over, or when `otel.bsp.max.export.batch.size` spans wait,
//     as one POST of Protobuf to `/v1/traces`. One batch is on its way at a time, and the next waits in the queue.
//     One batch has `otel.exporter.otlp.timeout`, with every new try. A new try follows only the answers 408, 429,
//     502, 503 and 504, and a connection that failed, after a wait that grows with each try. After the time, or
//     after another answer, the batch is dropped.
//   - Every dropped span is counted: `Telemetry::dropped_spans()`, and the counter
//     `jumper.telemetry.span.dropped` with `reason` as `queue_full`, `export_failed` or `stopped`. The first batch
//     that fails writes one log line at `warn`, and the first one that arrives after it writes one at `info`.
//   - Metrics are sums that the process keeps. Every `otel.metric.export.interval` it sends all of them to
//     `/v1/metrics`. A send that fails loses nothing: the next one carries the same sums, grown.
//   - One instrument keeps 2000 different sets of attributes. What comes after is counted under one set with
//     `otel.metric.overflow` as true. So never put an id into an attribute of a counter or of a histogram.
//   - A histogram with the unit `s` has the bounds of `http.server.request.duration`: 0.005, 0.01, 0.025, 0.05,
//     0.075, 0.1, 0.25, 0.5, 0.75, 1, 2.5, 5, 7.5, 10. Any other has OpenTelemetry's default bounds, from 0 to 10000.
//   - 0.1 sends no log lines to the collector. They go where jumper-log writes them, with the trace in each line.
//
// The start and the stop:
//   - The component `jumper::Telemetry` starts and stops in the phase `infrastructure`: first up and last down. So a
//     span of a stop function still gets out (APP-02).
//   - Its stop function sends what waits, once. It has what is left of `jumper.stop.timeout`, and at most
//     `otel.exporter.otlp.timeout`. What did not go is dropped and counted, and one log line says how many.
//   - After a stop that was incomplete, the stop function of this component may never run (APP-03). Then what waits
//     is lost with the process (D-82).
//
// The settings have the names of OpenTelemetry's environment variables, in small letters with dots. So
// `OTEL_EXPORTER_OTLP_ENDPOINT` in the environment sets `otel.exporter.otlp.endpoint`, by the rule of every setting
// (CFG-02), and a platform that sets the standard variables needs nothing more. A bare number is milliseconds, here
// as there. A value that 0.1 cannot follow stops the start with JUMPER-TELEMETRY-0001, and is never passed over.
// A variable of OpenTelemetry that is not in this list is passed over, as every unknown variable is (CFG-04): the
// same key in a file stops the start.
//   - `otel.sdk.disabled`, false. With `true`, nothing is recorded and nothing is sent. `jumper::Telemetry` is still there.
//   - `otel.service.name`, none: `service.name`. Without it the name is `unknown_service:` and the name of the program.
//   - `otel.resource.attributes`, none: more facts about the service, as `key1=value1,key2=value2`.
//   - `otel.traces.exporter` and `otel.metrics.exporter`, `otlp`: or `none`, which sends nothing of that kind.
//   - `otel.exporter.otlp.endpoint`, `http://localhost:4318`. The path of the kind is added to it.
//     `otel.exporter.otlp.traces.endpoint` and `otel.exporter.otlp.metrics.endpoint` are used as they are.
//     0.1 has no TLS (JUMPER-HTTP-0002), so an address with `https` stops the start: send to a collector on the same
//     host or in the same pod.
//   - `otel.exporter.otlp.headers`, none: `key1=value1,key2=value2`, sent with every batch. It is a secret. Without
//     TLS it crosses the network in the clear.
//   - `otel.exporter.otlp.protocol`, `http/protobuf`, and `otel.exporter.otlp.compression`, `none`. 0.1 has no other value.
//   - `otel.exporter.otlp.timeout`, 10s.
//   - `otel.traces.sampler`, `parentbased_always_on`: or `always_on`, `always_off`, `traceidratio`,
//     `parentbased_always_off`, `parentbased_traceidratio`. `otel.traces.sampler.arg`, 1.0: the ratio, from 0 to 1.
//   - `otel.propagators`, `tracecontext`. 0.1 has no other value: no baggage and no B3.
//   - `otel.bsp.schedule.delay`, 5s. `otel.bsp.max.queue.size`, 2048. `otel.bsp.max.export.batch.size`, 512, and at
//     most the size of the queue.
//   - `otel.metric.export.interval`, 60s.
//   The waits run on the clock of the application, so a `jumper::TestClock` moves them. A span starts at the time of
//   that clock. Its length is measured on the steady clock of the machine, so a clock that stands still does not
//   make every span 0 long.
//
// Where this differs from OpenTelemetry's own SDKs, and from Spring Boot:
//   - A wrong value of a setting stops the start. An SDK of OpenTelemetry logs a warning and goes on.
//   - `otel.logs.exporter` is not there: 0.1 sends no log lines. `otel.exporter.otlp.protocol` has one value.
//   - `url.query` is never sent, and `url.full` has no query. The conventions ask for both.
//   - Every trace is sampled unless the caller says no. Spring Boot samples a tenth.
//   - The settings are OpenTelemetry's, and none starts with `management.`.
//
// Rules:
//   - The name of a span, of an instrument and of an attribute is a text in quotes. What changes from call to call is
//     the value of an attribute of a span, and never a part of a name.
//   - Take `jumper::Telemetry&` in the constructor, and make each counter and each histogram there, once.
//   - A class that is built by hand, in a unit test, takes `jumper::Telemetry::none()`.
#pragma once

#include <jumper/async/async.hpp>
#include <jumper/base/context.hpp>
#include <jumper/base/error.hpp>
#include <jumper/container/container.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <initializer_list>
#include <string>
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

namespace detail {
struct telemetry_state; // What the starter keeps. Only the library sees inside.
struct counter_state;
struct histogram_state;
struct span_state;
void telemetry_parts(StarterRegistry& starter);

void the_name_of_a_span_is_not_empty(); // Never defined. Its name is the compiler's message.
void the_name_of_an_attribute_starts_with_a_letter_and_has_letters_digits_dots_and_underscores();
void the_name_of_an_instrument_starts_with_a_letter_and_has_letters_digits_and_the_marks_underscore_dot_dash_and_slash();
void the_name_of_an_instrument_has_at_most_255_characters();
void a_unit_has_at_most_63_characters_and_no_space();
void the_type_of_an_error_is_one_word_of_letters_digits_dots_dashes_and_underscores();

constexpr bool is_a_letter(char letter) noexcept { return (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z'); }
constexpr bool is_a_digit(char letter) noexcept { return letter >= '0' && letter <= '9'; }

// The name of a span: a text in quotes, so that it is the same for every call (D-75).
class span_name {
public:
    template <std::size_t N> consteval span_name(const char (&text)[N]) : text_(text, N - 1) {
        if (text_.empty()) the_name_of_a_span_is_not_empty();
    }
    constexpr std::string_view text() const noexcept { return text_; }

private:
    std::string_view text_;
};

// The name of an attribute: `shop.channel`.
class attribute_name {
public:
    template <std::size_t N> consteval attribute_name(const char (&text)[N]) : text_(text, N - 1) {
        if (text_.empty() || !is_a_letter(text_.front())) the_name_of_an_attribute_starts_with_a_letter_and_has_letters_digits_dots_and_underscores();
        for (const char letter : text_)
            if (!is_a_letter(letter) && !is_a_digit(letter) && letter != '.' && letter != '_')
                the_name_of_an_attribute_starts_with_a_letter_and_has_letters_digits_dots_and_underscores();
    }
    constexpr std::string_view text() const noexcept { return text_; }

private:
    std::string_view text_;
};

// The name of a counter or of a histogram, by OpenTelemetry's rule: `shop.orders.placed`.
class instrument_name {
public:
    template <std::size_t N> consteval instrument_name(const char (&text)[N]) : text_(text, N - 1) {
        if (text_.empty() || !is_a_letter(text_.front()))
            the_name_of_an_instrument_starts_with_a_letter_and_has_letters_digits_and_the_marks_underscore_dot_dash_and_slash();
        for (const char letter : text_)
            if (!is_a_letter(letter) && !is_a_digit(letter) && letter != '_' && letter != '.' && letter != '-' && letter != '/')
                the_name_of_an_instrument_starts_with_a_letter_and_has_letters_digits_and_the_marks_underscore_dot_dash_and_slash();
        if (text_.size() > 255) the_name_of_an_instrument_has_at_most_255_characters();
    }
    constexpr std::string_view text() const noexcept { return text_; }

private:
    std::string_view text_;
};

// A unit, as UCUM writes it: `s`, `By`, `{order}`.
class unit_name {
public:
    template <std::size_t N> consteval unit_name(const char (&text)[N]) : text_(text, N - 1) {
        if (text_.size() > 63) a_unit_has_at_most_63_characters_and_no_space();
        for (const char letter : text_)
            if (letter <= ' ' || letter > '~') a_unit_has_at_most_63_characters_and_no_space();
    }
    constexpr std::string_view text() const noexcept { return text_; }

private:
    std::string_view text_;
};

// What `Span::fail` takes: a word that is the same for every failure of one kind, `out_of_stock`.
class error_type {
public:
    template <std::size_t N> consteval error_type(const char (&text)[N]) : text_(text, N - 1) {
        if (text_.empty()) the_type_of_an_error_is_one_word_of_letters_digits_dots_dashes_and_underscores();
        for (const char letter : text_)
            if (!is_a_letter(letter) && !is_a_digit(letter) && letter != '.' && letter != '-' && letter != '_')
                the_type_of_an_error_is_one_word_of_letters_digits_dots_dashes_and_underscores();
    }
    constexpr std::string_view text() const noexcept { return text_; }

private:
    std::string_view text_;
};

// The value of an attribute, as the library takes it. A text is a view: it is copied before the call returns.
struct attribute_value {
    enum class value_kind : unsigned char { whole, natural, real, truth, text };
    value_kind kind = value_kind::text;
    long long whole = 0;
    unsigned long long natural = 0;
    double real = 0;
    std::string_view text{};
};
template <class V>
inline constexpr bool is_attribute_value =
    (std::is_arithmetic_v<V> && !std::is_same_v<V, wchar_t> && !std::is_same_v<V, char8_t> && !std::is_same_v<V, char16_t> && !std::is_same_v<V, char32_t> &&
     !std::is_same_v<V, char>) ||
    (std::is_convertible_v<const V&, std::string_view> && !std::is_null_pointer_v<V>);
template <class V> attribute_value attribute_value_of(const V& value) noexcept {
    attribute_value out;
    if constexpr (std::is_same_v<V, bool>) {
        out.kind = attribute_value::value_kind::truth;
        out.natural = value ? 1 : 0;
    } else if constexpr (std::is_floating_point_v<V>) {
        out.kind = attribute_value::value_kind::real;
        out.real = static_cast<double>(value);
    } else if constexpr (std::is_integral_v<V> && std::is_signed_v<V>) {
        out.kind = attribute_value::value_kind::whole;
        out.whole = static_cast<long long>(value);
    } else if constexpr (std::is_integral_v<V>) {
        out.kind = attribute_value::value_kind::natural;
        out.natural = static_cast<unsigned long long>(value);
    } else if constexpr (std::is_pointer_v<std::decay_t<V>>) { // A `const char*` may be null.
        const char* const pointed = value;
        out.text = pointed ? std::string_view(pointed) : std::string_view();
    } else if constexpr (std::is_convertible_v<const V&, std::string_view>) {
        out.text = std::string_view(value);
    }
    return out;
}

// One span that runs, around plain code. It ends when the scope ends, and an exception that passes makes it an error.
class span_in_use {
public:
    span_in_use(telemetry_state& telemetry, std::string_view name);
    ~span_in_use();
    span_in_use(const span_in_use&) = delete;
    span_in_use& operator=(const span_in_use&) = delete;

private:
    span_state* span_;
    int passing_; // The exceptions that were already on their way when the span began.
};
// The same around a task: the span begins when the task is awaited, and ends when the task has ended.
template <class T> Task<T> in_span(telemetry_state& telemetry, std::string_view name, Task<T> work);
} // namespace detail

/// One fact about a span or about a point of a metric: a name in quotes and a value. The value is a number, a `bool`
/// or a text.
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
    std::string_view name() const noexcept { return name_; }
    const detail::attribute_value& value() const noexcept { return value_; } // For the library.

private:
    std::string_view name_;
    detail::attribute_value value_;
};

/// The span of the code that runs: the innermost `Telemetry::span`, or the span of the request. It adds facts to
/// that span. Use it in the line that gets it, and never keep it: the span ends with its scope.
///
///     jumper::Span::current().set("shop.lines", basket.lines.size());
///     if (stock < wanted) jumper::Span::current().fail("out_of_stock");
///
/// Outside a span, in a trace that is not sampled, and without the starter, every call does nothing.
class Span {
public:
    static Span current() noexcept;

    /// Sets one attribute of the span. A second call with the same name replaces the value. One span keeps 128
    /// attributes, and a text of at most 1024 bytes: more is cut.
    template <class V> Span& set(detail::attribute_name name, const V& value) noexcept {
        const Attribute one{name, value};
        put(one);
        return *this;
    }

    /// Marks the span as an error, with this word as `error.type`. The word is the same for every failure of its kind.
    /// An exception that leaves `Telemetry::span` does the same by itself: see there.
    void fail(detail::error_type type) noexcept { failed(type.text()); }

    // Not offered: the names that other libraries have for `set`.
    template <class... A> void set_attribute(A&&...) {
        static_assert(detail::never<A...>, "jumper: write set(name, value): jumper::Span::current().set(\"shop.lines\", 3)");
    }
    template <class... A> void tag(A&&...) {
        static_assert(detail::never<A...>, "jumper: write set(name, value): jumper::Span::current().set(\"shop.lines\", 3)");
    }

    explicit Span(detail::span_state* state) noexcept : state_(state) {} // For the library. Null: a span that does nothing.
    Span(const Span&) = delete;
    Span& operator=(const Span&) = delete;

private:
    void put(const Attribute& one) noexcept;
    void failed(std::string_view type) noexcept;
    detail::span_state* state_;
};

/// A number that only grows: orders placed, bytes sent. It comes from `Telemetry::counter`, and the reference is good
/// until the application is destroyed. Every call is safe from any thread, and never waits.
class Counter final {
public:
    /// Adds to the sum of the points without attributes.
    void add(std::uint64_t by = 1) noexcept { add(by, {}); }
    /// Adds to the sum of the points with exactly these attributes. Each different set is a sum of its own, so the
    /// values are few and fixed: a channel, a verdict, a kind. Never an id.
    void add(std::uint64_t by, std::initializer_list<Attribute> attributes) noexcept;

    // Not offered: Micrometer's word.
    template <class... A> void increment(A&&...) {
        static_assert(detail::never<A...>, "jumper: write add(): placed.add(), or placed.add(3), or placed.add(1, {{\"shop.channel\", \"web\"}})");
    }

    explicit Counter(detail::counter_state& state) noexcept : state_(&state) {} // For the library.
    Counter(const Counter&) = delete;
    Counter& operator=(const Counter&) = delete;

private:
    detail::counter_state* state_;
};

/// Many values of one kind, kept as a count, a sum and the counts between fixed bounds: how long a step took, how
/// large an upload was. It comes from `Telemetry::histogram`. Every call is safe from any thread, and never waits.
///
///     const auto began = std::chrono::steady_clock::now();
///     ...
///     pricing_.record(std::chrono::steady_clock::now() - began);          // a histogram with the unit "s"
class Histogram final {
public:
    /// Records one value, in the unit of the histogram.
    void record(double value) noexcept { record(value, {}); }
    void record(double value, std::initializer_list<Attribute> attributes) noexcept;
    /// Records a length of time in seconds, whatever the unit of the histogram says. So give that histogram the unit `s`.
    template <class R, class P> void record(std::chrono::duration<R, P> took) noexcept { record(std::chrono::duration<double>(took).count()); }
    template <class R, class P> void record(std::chrono::duration<R, P> took, std::initializer_list<Attribute> attributes) noexcept {
        record(std::chrono::duration<double>(took).count(), attributes);
    }

    explicit Histogram(detail::histogram_state& state) noexcept : state_(&state) {} // For the library.
    Histogram(const Histogram&) = delete;
    Histogram& operator=(const Histogram&) = delete;

private:
    detail::histogram_state* state_;
};

/// A component of the starter `telemetry`: the door to spans and metrics of the program's own. Every call is safe
/// from any thread.
class Telemetry final {
public:
    /// Runs plain code inside a new span, and returns what the code returns. The span is a child of the span of the
    /// code that calls, and the first span of a new trace when there is none. It ends when the code returns.
    ///
    ///     const long long total = telemetry_.span("price order", [&] { return price(basket); });
    ///
    /// While the code runs, `jumper::Context::current().trace()` is the new span, so a log line, an SQL statement
    /// and a call of another service inside it belong to it.
    /// An exception that leaves the code makes the span an error and passes on unchanged. `error.type` is the code of a
    /// `jumper::Error`, and `_OTHER` for any other exception. A `jumper::Cancelled` is no error.
    template <class F>
        requires std::is_invocable_v<F&>
    decltype(auto) span(detail::span_name name, F&& work) {
        constexpr bool is_plain_code = !std::is_base_of_v<detail::task_mark, std::remove_cvref_t<std::invoke_result_t<F&>>>;
        static_assert(is_plain_code, "jumper: this lambda only makes the task, and the span would end before the task runs. "
                                     "Pass the task itself: co_await telemetry.span(\"reserve stock\", reserve(order))");
        const detail::span_in_use here(*state_, name.text());
        return std::forward<F>(work)();
    }

    /// Runs a task inside a new span. The span begins when the result is awaited, and ends when the task has ended,
    /// also when it was cancelled or ran out of time.
    ///
    ///     co_await telemetry_.span("reserve stock", stock_.reserve(basket));
    ///
    /// A call that blocks is no task (see `jumper::blocking`). Its span goes inside it, around the plain code:
    ///
    ///     co_await jumper::blocking([&] { telemetry_.span("save order", [&] { store_.save(order); }); });
    template <class T> Task<T> span(detail::span_name name, Task<T> work) { return detail::in_span(*state_, name.text(), std::move(work)); }
    // Not offered: `jumper::blocking` as the work. The line says what `jumper::blocking` says everywhere.
    template <class R> Task<R> span(detail::span_name, detail::pool_call<R>&& call) { return Task<R>(std::move(call)); }

    // Not offered: a name that is made while the program runs. It would be a new name for every order.
    template <class N, class W>
        requires(!std::is_array_v<N>)
    void span(const N&, W&&) {
        static_assert(detail::never<N, W>, "jumper: the name of a span is a text in quotes, the same for every call: telemetry.span(\"place order\", ...). "
                                           "What changes is an attribute: jumper::Span::current().set(\"shop.order\", id)");
    }
    // Not offered: a span that is started here and ended elsewhere. The scope of the code is the span.
    template <class... A> void start_span(A&&...) {
        static_assert(detail::never<A...>, "jumper: a span is the scope of its code: telemetry.span(\"place order\", [&] { ... }), "
                                           "or co_await telemetry.span(\"place order\", task())");
    }

    /// The counter with this name, made on first use. The unit is OpenTelemetry's: a word in braces for a count,
    /// `{order}`, and `By` for bytes. The reference is good until the application is destroyed.
    /// Throws jumper::Error with JUMPER-TELEMETRY-0002 when the name was first used with another unit, or for a histogram.
    Counter& counter(detail::instrument_name name, detail::unit_name unit = "");

    /// The histogram with this name, made on first use. A length of time has the unit `s`, and its name ends in
    /// `.duration`. The bounds follow from the unit: see "Sending" at the top.
    /// Throws jumper::Error with JUMPER-TELEMETRY-0002 as `counter` does.
    Histogram& histogram(detail::instrument_name name, detail::unit_name unit = "");

    // Not offered: Micrometer's names.
    template <class... A> void timer(A&&...) {
        static_assert(detail::never<A...>, "jumper: a timer is a histogram in seconds: telemetry.histogram(\"shop.pricing.duration\", \"s\"), "
                                           "and then pricing.record(std::chrono::steady_clock::now() - began)");
    }
    template <class... A> void gauge(A&&...) {
        static_assert(detail::never<A...>, "jumper: 0.1 has a counter and a histogram, and no gauge yet. For a value that goes up and down, "
                                           "record it in a histogram each time it changes");
    }

    /// How many sampled spans never reached the collector since the start: the queue was full, the collector did not
    /// take them in time, or the application stopped first (OPS-03).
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
/// Gives `jumper::Telemetry`, records the spans and the durations of every request and of every call of another
/// service, and sends them to a collector. It needs `jumper::starters::async`. Without `jumper::starters::web`
/// and without `jumper::starters::http_client` it records only what the program records itself.
inline constexpr Starter telemetry{"telemetry", detail::telemetry_parts};
} // namespace starters

namespace codes {
/// A setting under `otel.` that 0.1 cannot follow. It is found at the start, before anything is sent, and by
/// `--jumper-check`. Details: `key`, `value` (`******` for a secret), and `why`: `tls` (an address with `https`),
/// `address` (an address that is no URL of HTTP), `protocol`, `compression`, `exporter`, `sampler`, `ratio` (not from
/// 0 to 1), `propagator`, `pairs` (headers or resource attributes that are not `key=value` with commas between
/// them) or `batch` (a batch larger than the queue).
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
