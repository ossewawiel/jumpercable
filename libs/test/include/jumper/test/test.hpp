// jumper-test: an application for a test. It listens on a free port, calls itself as a client does, and keeps what
// it logged, traced and counted for the test to read. One include for the module (AG-05). It knows no test framework:
// every result is a value that the test compares, and every failure is a `jumper::Error`, which each framework shows.
// Contracts: TST-01, TST-02, TST-03, TST-04 with `jumper::TestClock`, and the reading half of OPS-02 and OPS-04.
// Records: D-81, D-82.
//
//     bool an_order_is_found_over_http() {                                    // TST-01
//         shop::MemoryStore fake;
//         fake.saved.push_back({7, "ann", {{"a-1", 2}}});
//         jumper::TestApplication app{settings(), jumper::starters::async, jumper::starters::web, orders, api};
//         app.replace<shop::Store>(fake);
//         app.start();
//         const jumper::Response answer = app.get("/orders/7");
//         return answer.status() == 200 && jumper::from_json<shop::Order>(answer.body()).value().customer == "ann";
//     }
//
// In this file, in this order: `jumper::LoggedLine`, `jumper::RecordedSpan`, `jumper::RecordedMetric`,
// `jumper::TestApplication`, the codes.
//
// A `jumper::TestApplication` is a `jumper::Application`, built from the same list of starters and modules as the
// program. `provide`, `replace`, `check`, `start`, `stop` and `component` are those of the application. What it adds:
//   - A free port. It sets `server.port` to 0, whatever the settings say, and `management.server.port` too when
//     the settings have one. Two test applications in one process never meet (TST-03).
//   - A client of its own: `get` and `send`. The program needs no client starter for it, and the client of the
//     program, if it has one, is not touched.
//   - Nothing leaves the process. `otel.traces.exporter` and `otel.metrics.exporter` are `none` unless the settings
//     of the test say otherwise, and every trace is sampled, so that the test can read each span.
//   - What was logged, traced and counted, kept in memory for as long as the application lives: `log_lines`,
//     `spans` and `metric`. Each application keeps its own, also when two run in one process.
//   Everything else is as in production: the same components, the same start and stop order, the same faults.
//
// The usual tests, and what each one needs:
//   - One component replaced: `app.replace<shop::Store>(fake)`, before `start`. The fake is made before the
//     application, so that it lives longer.
//   - A slice (TST-02): list fewer starters and modules. The application starts what the list names and nothing
//     else, and the test gives what the listed modules need from the others with `app.provide<...>(object)`. A
//     need that nobody gives stops the start with JUMPER-CTR-0001, which names it. A slice is no kind of its own.
//   - Two services in one process (TST-03): two test applications. The address of the one is a setting of the other:
//     `{"warehouse.url", warehouse.url()}`. A service that the program calls is faked the same way: a module with a
//     route, in a test application of its own.
//   - Time: `jumper::TestClock clock; app.replace<jumper::Clock>(clock);`, and then `clock.advance(...)` (TST-04).
//     That clock is in <jumper/base/clock.hpp>. Without it, the application runs on real time.
//   - A database: the settings of the test name a database that is only for tests, and the start applies the
//     migrations. `examples/test-against-a-database.cpp` shows it. 0.1 gives a test no database of its own (D-82).
//
// Reading what happened:
//   - `log_lines()` waits for nothing: a log line is kept before the call that wrote it returns.
//   - `spans()` and `metric()` first wait until no request is in work in this application, for at most 5 seconds
//     of real time. So after `app.get(...)` has returned, the span and the duration of that request are there.
//     Work that the request started and did not wait for may still run: wait for that work itself.
//   - Values are texts: `span.attribute("http.response.status_code") == "200"`. A number has the form of
//     `std::to_string`, a `bool` is `true` or `false`.
//
// Rules:
//   - Make the fakes and the clock before the application. It keeps references to them until it is destroyed.
//   - One test, one application. Building one costs little: nothing is cached between tests, and nothing is shared.
//   - A test application is for a test. It is not a way to run a program without its exporter.
#pragma once

#include <jumper/app/app.hpp>
#include <jumper/base/error.hpp>
#include <jumper/config/config.hpp>
#include <jumper/container/container.hpp>
#include <jumper/http/http.hpp>
#include <jumper/log/log.hpp>

#include <chrono>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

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
struct test_state; // What a test application keeps: its client, and what was logged, traced and counted. Only the library sees inside.
void test_parts(StarterRegistry& starter);
// The owner of that state. It is a base class that stands before `jumper::Application`, so it is built before the
// application and destroyed after it, and the lines of a stop can still be read.
class test_record {
public:
    test_record();
    ~test_record();
    test_record(const test_record&) = delete;
    test_record& operator=(const test_record&) = delete;
    test_state& state() const noexcept { return *state_; }

private:
    std::unique_ptr<test_state> state_;
};
// The settings of a test application: those of the test, the free ports above them, and the quiet exporters below them.
Config for_a_test(Config config);
inline constexpr Starter test_starter{"test", test_parts};

// A name with its value as a text: a value of a log line, an attribute of a span or of a point.
struct recorded_value {
    std::string name;
    std::string value;
};
inline std::optional<std::string> find_recorded(const std::vector<recorded_value>& values, std::string_view name) {
    for (const recorded_value& one : values)
        if (one.name == name) return one.value;
    return std::nullopt;
}
} // namespace detail

/// One log line that the application wrote, as a test reads it.
///
///     const std::vector<jumper::LoggedLine> lines = app.log_lines();
///     const auto placed = std::ranges::find(lines, "placed order {order}", &jumper::LoggedLine::message);
///     return placed != lines.end() && placed->value("order") == "7" && !placed->trace_id.empty();
struct LoggedLine {
    Level level = Level::info;
    std::string logger;   ///< The name of the logger: `shop.orders`.
    std::string message;  ///< The message as the code wrote it, with its placeholders: `placed order {order}`.
    std::string trace_id; ///< 32 small hexadecimal letters, or empty outside a trace.
    std::string span_id;  ///< 16 of them, or empty.
    std::vector<detail::recorded_value> values; ///< In the order of the placeholders. A placeholder without a name has an empty name.

    /// The value of the placeholder with this name, as a text. Nothing, when the message has no such placeholder.
    std::optional<std::string> value(std::string_view name) const { return detail::find_recorded(values, name); }
};

/// One span that has ended, as a test reads it.
///
///     const std::vector<jumper::RecordedSpan> spans = app.spans();
///     const auto served = std::ranges::find(spans, "GET /orders/{id}", &jumper::RecordedSpan::name);
///     return served != spans.end() && served->attribute("http.response.status_code") == "200";
struct RecordedSpan {
    /// What a span is to its trace, with OpenTelemetry's words.
    enum class Kind : unsigned char { internal, server, client };

    std::string name;           ///< `GET /orders/{id}`, or the name that `Telemetry::span` was given.
    Kind kind = Kind::internal; ///< `internal` for a span of the program's own.
    std::string trace_id;       ///< 32 small hexadecimal letters.
    std::string span_id;        ///< 16 of them.
    std::string parent_span_id; ///< Empty for the first span of a trace.
    bool failed = false;        ///< The span is an error. `attribute("error.type")` says of which kind.
    std::chrono::nanoseconds took{};
    std::vector<detail::recorded_value> attributes;

    /// The value of the attribute with this name, as a text. Nothing, when the span has no such attribute.
    std::optional<std::string> attribute(std::string_view name) const { return detail::find_recorded(attributes, name); }
};

/// One counter or one histogram, with every point that it holds, as a test reads it.
///
///     return app.metric("shop.orders.placed").count() == 2;
///     return app.metric("shop.orders.placed").count({{"shop.channel", "web"}}) == 1;
struct RecordedMetric {
    /// The sums for one set of attributes.
    struct Point {
        std::vector<detail::recorded_value> attributes;
        std::uint64_t count = 0; ///< A counter: what was added. A histogram: how many values were recorded.
        double sum = 0;          ///< A counter: the same number. A histogram: the sum of the values.
    };

    std::string name;
    std::string unit;
    bool histogram = false;
    std::vector<Point> points; ///< Empty when nothing was recorded under this name, and when no such instrument exists.

    /// The count over every point.
    std::uint64_t count() const noexcept {
        std::uint64_t all = 0;
        for (const Point& one : points) all += one.count;
        return all;
    }
    /// The count over the points that have each of these attributes with these values. A point may have more.
    std::uint64_t count(std::initializer_list<std::pair<std::string_view, std::string_view>> wanted) const {
        std::uint64_t all = 0;
        for (const Point& one : points) {
            bool fits = true;
            for (const auto& [name, value] : wanted) fits = fits && detail::find_recorded(one.attributes, name) == std::string(value);
            if (fits) all += one.count;
        }
        return all;
    }
};

/// The application of a test. See the top of this file for what it adds to a `jumper::Application`.
///
///     jumper::TestApplication app{jumper::Config::of({{"orders.api-key", "test"}}), jumper::starters::async, jumper::starters::web, orders, api};
///     app.start();
///     const jumper::Response answer = app.send(jumper::Request{"POST", "/orders"}.with_json(order));
class TestApplication : private detail::test_record, public Application {
public:
    /// As `jumper::Application`: the settings, and then the starters and the modules. Nothing starts yet.
    template <class... L>
    explicit TestApplication(Config config, const L&... list) : Application(detail::for_a_test(std::move(config)), detail::test_starter, list...) {
        provide<detail::test_record>(*this);
    }

    /// `http://127.0.0.1:<the free port>`, with no `/` at its end. It is the address of the application's own server.
    /// Throws jumper::Error with JUMPER-TEST-0001 when the application does not run, or has no server.
    std::string url();

    /// Calls the application over HTTP, as a client outside would, and returns the answer. Every status is an answer.
    /// A path that begins with `/` goes to the application's own server: `app.get("/orders/7")`. A whole address,
    /// `http://...`, goes there: to the management port, or to another test application.
    /// The call sends no `traceparent` of its own: a test that wants one adds the header to a `jumper::Request`.
    /// It ends as a call of `jumper::HttpClient` ends, with that client's default limits, on real time.
    /// Throws jumper::Error with JUMPER-TEST-0001 when the application does not run, or has no server for a path.
    [[nodiscard("jumper: every status is an answer, also 404 and 500. Read status() of what the call returns")]] Response get(std::string_view path) {
        return send(Request{"GET", path});
    }
    [[nodiscard("jumper: every status is an answer, also 404 and 500. Read status() of what the call returns")]] Response send(Request request);

    // Not offered: one function for each method. A request with a body is a jumper::Request.
    template <class... A> void post(A&&...) {
        static_assert(detail::never<A...>, "jumper: send a jumper::Request: app.send(jumper::Request{\"POST\", \"/orders\"}.with_json(order))");
    }
    template <class... A> void put(A&&...) {
        static_assert(detail::never<A...>, "jumper: send a jumper::Request: app.send(jumper::Request{\"PUT\", \"/orders/7\"}.with_json(order))");
    }

    /// Every log line since `start` was called, in the order in which they were written, with those of the stop. They
    /// can still be read after `stop`. A line that the level of its logger held back is not there. The lines are also
    /// written where the settings say.
    std::vector<LoggedLine> log_lines() const;

    /// Every span that has ended since the start, in the order in which they ended, also after `stop`. It waits as
    /// the top of this file says. Throws jumper::Error with JUMPER-TEST-0002 without `jumper::starters::telemetry` in the list.
    std::vector<RecordedSpan> spans();

    /// The counter or the histogram with this name, with the sums since the start. It waits as `spans` does.
    /// Throws jumper::Error with JUMPER-TEST-0002 without `jumper::starters::telemetry` in the list.
    RecordedMetric metric(std::string_view name);
};

namespace codes {
/// A call of a test application that it cannot make. Details: `asked` (`url`, `get` or `send`) and `why`:
/// `not_running` (before `start`, or after `stop`) or `no_server` (the list has no `jumper::starters::web`).
inline constexpr Code test_call_refused{"JUMPER-TEST-0001"};
/// A test asked for spans or for a metric, and the application records none. Details: `asked` (`spans` or `metric`).
/// The fix says to add `jumper::starters::telemetry` to the list.
inline constexpr Code nothing_recorded{"JUMPER-TEST-0002"};
} // namespace codes

} // namespace jumper

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
