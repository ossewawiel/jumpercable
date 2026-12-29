// jumper-test: an application for a test. It listens on a free port, calls itself as a client does, and keeps what
// it logged, traced and counted for the test to read. One include for the module (AG-05).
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
// `jumper::TestApplication`, the codes. Each rule stands at the class or the call that it is about.
//
// What holds everywhere:
//   - It knows no test framework. Every result is a value that the test compares, and every failure is a
//     `jumper::Error`. A framework prints its `what()`, which is the code and the reason.
//   - Values are texts: `span.attribute("http.response.status_code") == "200"`. A number is its shortest text that
//     reads back the same, `2.5` and `200`, and a `bool` is `true` or `false`.
//   - Make the fakes and the clock before the application. It uses them until it is destroyed.
//   - One test, one application. Building one costs little: nothing is cached between tests, and nothing is shared.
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
#include <type_traits>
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
// The holder of that state. It is a base class that stands before `jumper::Application`, so the lines of a stop can
// still be read. The component of the test starter takes a share of the state when it is built, and never uses this
// object again. So a component that an incomplete stop left behind still has what it writes to.
class test_record {
public:
    test_record();
    ~test_record();
    test_record(const test_record&) = delete;
    test_record& operator=(const test_record&) = delete;
    const std::shared_ptr<test_state>& state() const noexcept { return state_; }

private:
    std::shared_ptr<test_state> state_;
};
// The settings of a test application: those of the test, the free port above them, and the quiet exporters below them.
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
    std::string logger;   ///< The name of the logger: `shop.Orders` for the class `shop::Orders`.
    std::string message;  ///< The message as the code wrote it, with its placeholders: `placed order {order}`.
    std::string trace_id; ///< 32 small hexadecimal letters, or empty outside a trace.
    std::string span_id;  ///< 16 of them, or empty.
    std::vector<detail::recorded_value> values; ///< In the order of the placeholders. A placeholder without a name has an empty name.

    /// The value of the placeholder with this name, as a text: `"7"`, and never `7`. Nothing, when the message has
    /// no such placeholder.
    std::optional<std::string> value(std::string_view name) const { return detail::find_recorded(values, name); }
};

/// One span that has ended, as a test reads it. Keep the list in a variable before a search: an iterator into
/// `app.spans()` itself points at a list that is gone.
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
    std::vector<Point> points; ///< Empty when the instrument exists and nothing was recorded yet.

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
    // Not offered: the metric itself as a number.
    template <class N> friend bool operator==(const RecordedMetric&, const N&) {
        static_assert(detail::never<N>, "jumper: compare a count: app.metric(\"shop.orders.placed\").count() == 2");
        return false;
    }
};

/// The application of a test: a `jumper::Application`, built from the same list of starters and modules as the
/// program. `provide`, `replace`, `check`, `stop` and `component` are those of the application. What it adds:
///   - A free port. `server.port` is 0, whatever the settings say, so two test applications never meet (TST-03).
///   - A client of its own: `get`, `request` and `send`. The program needs no client starter for it.
///   - Quiet exporters: `otel.traces.exporter` and `otel.metrics.exporter` are `none`, and every trace is sampled,
///     unless the settings of the test name an exporter or a sampler.
///   - A record of its own: `log_lines`, `spans` and `metric`.
/// Everything else is as in production: the same components, the same start and stop order, the same faults.
///
/// The usual tests:
///   - One component replaced (TST-01): `app.replace<shop::Store>(fake)`, before `start`. The settings that the
///     module of the replaced component registers are still read and checked.
///   - A slice (TST-02): list fewer starters and modules, and give what they need from the others with
///     `app.provide<...>(object)`. Only what the list names starts. A need that nobody gives stops the start with
///     JUMPER-CTR-0001, which names it. A starter in the list does its work: `jumper::starters::sql` opens
///     connections also when the store is replaced, so leave it out with the modules that use it. Each starter says
///     in its header which other starter it needs. A slice of plain components needs none.
///   - Two services in one process (TST-03): two test applications. The address of the one is a setting of the other:
///     `{"warehouse.url", warehouse.url()}`. A service that the program calls is faked the same way: a module with a
///     route, in a test application of its own.
///   - Time (TST-04): `jumper::TestClock clock; app.replace<jumper::Clock>(clock);`, and then `clock.advance(...)`.
///     Without it, the application runs on real time. `get` and `send` wait on the thread that calls them, in real
///     time, and `advance` does not wait for them. So a test of a time limit sends its request from a second thread
///     and moves the clock from its own.
///   - A database: the settings name a database that is only for tests, and the start applies the migrations. 0.1
///     gives a test no database of its own (D-82), so the test keeps itself apart:
///       - Statements of the test's own run over one connection, between `begin` and `rollback`, and leave nothing:
///         `jumper::SqlConnection one = app.component<jumper::SqlClient>().connection();`
///       - Code that takes a `jumper::SqlClient&` commits, and its rows stay. Give each test keys of its own, and
///         delete what must be gone at the beginning of the test, never at its end: a test that fails deletes nothing.
///       - Tests that share one database do not run side by side.
///
/// It cannot be copied, moved or returned from a function. A fixture holds it as a member, below the fakes and the
/// clock. Destroy it as what it is: `jumper::Application` has no virtual destructor, so no
/// `std::unique_ptr<jumper::Application>` owns one. After an incomplete stop (JUMPER-APP-0003) the components that
/// were left behind may still use the fakes: end the test process then.
///
///     jumper::TestApplication app{jumper::Config::of({{"orders.api-key", "test"}}), jumper::starters::async, jumper::starters::web, orders, api};
///     app.start();
///     const jumper::Response answer = app.send(app.request("POST", "/orders").with_json(order));
class TestApplication : private detail::test_record, public Application {
public:
    /// As `jumper::Application`: the settings, and then the starters and the modules. Nothing starts yet.
    template <class... L>
    explicit TestApplication(Config config, const L&... list) : Application(detail::for_a_test(std::move(config)), detail::test_starter, list...) {
        provide<detail::test_record>(*this);
    }
    // Not offered: a list without settings.
    template <class First, class... L>
        requires(!std::is_convertible_v<First &&, Config>)
    explicit TestApplication(First&&, const L&...) : TestApplication(Config::of({})) {
        static_assert(detail::never<First>, "jumper: the settings come first: jumper::TestApplication app{jumper::Config::of({}), jumper::starters::web, orders}");
    }

    /// As `Application::start`. A start that fails throws the same `jumper::StartupFailed`, with the same faults.
    /// Here its reason, and so its `what()`, also names each fault with its code and its cause: a test framework
    /// prints `what()` and nothing else.
    void start();

    /// `http://127.0.0.1:<the free port>`, with no `/` at its end: the address of the application's own server.
    /// Throws jumper::Error with JUMPER-TEST-0001 when the application does not run, or has no server.
    std::string url();

    /// Calls the application's own server over HTTP, as a client outside would: `app.get("/orders/7")`. The path
    /// begins with `/`. Every status is an answer. The call sends no `traceparent`: a test that wants one adds the
    /// header to a request. It ends as a call of `jumper::HttpClient` ends, with that client's default limits, on
    /// real time. `get`, `request`, `send`, `url`, `log_lines`, `spans` and `metric` are safe from any thread.
    /// Throws jumper::Error with JUMPER-TEST-0001 when the application does not run, or has no server.
    [[nodiscard("jumper: every status is an answer, also 404 and 500. Read status() of what the call returns")]] Response get(std::string_view path) {
        return send(request("GET", path));
    }
    /// A request to the application's own server: `url()` and then the path. A request needs a whole address, and
    /// this makes it: `jumper::Request{"POST", "/orders"}` throws JUMPER-HTTP-0004.
    Request request(std::string_view method, std::string_view path) { return Request{method, url() + std::string(path)}; }
    /// Sends a request with a whole address: one that `request` made, or one for another test application,
    /// `jumper::Request{"GET", warehouse.url() + "/stock/a-1"}`.
    [[nodiscard("jumper: every status is an answer, also 404 and 500. Read status() of what the call returns")]] Response send(Request made);

    // Not offered: one function for each method. A request with a body is a jumper::Request.
    template <class... A> void post(A&&...) {
        static_assert(detail::never<A...>, "jumper: make a request and send it: app.send(app.request(\"POST\", \"/orders\").with_json(order))");
    }
    template <class... A> void put(A&&...) {
        static_assert(detail::never<A...>, "jumper: make a request and send it: app.send(app.request(\"PUT\", \"/orders/7\").with_json(order))");
    }

    /// Every log line since `start` was called, in the order in which they were written, with those of the stop. It
    /// waits for nothing: a line is kept before the call that wrote it returns. The lines can still be read after
    /// `stop`, and are also written where the settings say. A line that the level of its logger held back is not
    /// there: a test that needs such lines sets the level, `{"logging.level.shop", "debug"}`.
    std::vector<LoggedLine> log_lines() const;

    /// Every span that has ended since the start, in the order in which they ended, also after `stop`. It first
    /// waits until no request is in work in this application. So after `app.get(...)` has returned, the span and
    /// the duration of that request are there. Work that a request started and did not wait for may still run:
    /// wait for that work itself.
    /// Throws jumper::Error with JUMPER-TEST-0002 without `jumper::starters::telemetry` in the list, and with
    /// JUMPER-TEST-0003 when a request is still in work after 5 seconds of real time.
    std::vector<RecordedSpan> spans();

    /// The counter or the histogram with this name, with the sums since the start. It waits and throws as `spans`
    /// does. A name that no instrument has throws JUMPER-TEST-0002 too, so a wrong name cannot pass as "nothing was
    /// counted". An instrument exists once a component has asked for it, and those of the library from the start.
    RecordedMetric metric(std::string_view name);
};

namespace codes {
/// A call of a test application that it cannot make. Details: `asked` (`url`, `get`, `request` or `send`) and `why`:
/// `not_running` (before `start`, or after `stop`) or `no_server` (the list has no `jumper::starters::web`).
inline constexpr Code test_call_refused{"JUMPER-TEST-0001"};
/// A test asked for what the application does not record. Details: `asked` (`spans` or `metric`), and `why`:
/// `no_telemetry` (the list has no `jumper::starters::telemetry`) or `no_metric` (no instrument has this name: then
/// `name`, and `closest`, the name that is most like it).
inline constexpr Code nothing_recorded{"JUMPER-TEST-0002"};
/// A request was still in work when `spans` or `metric` had waited 5 seconds. Details: `asked`, and `route`, the
/// name of one such request. A list that is short by one span would be a wrong result, so the call throws.
inline constexpr Code request_still_in_work{"JUMPER-TEST-0003"};
} // namespace codes

} // namespace jumper

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
