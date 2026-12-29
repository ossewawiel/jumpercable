// jumper-ops: what a platform and an operator ask a running service over HTTP. Does it live, does it take traffic,
// what does it count, and one action: the level of a logger. One include for the module (AG-05). The starter serves
// the endpoints, and a user writes code only for a health check of the program's own.
// Contracts: OPS-01, OPS-05, the first step of APP-02, and the endpoint half of OPS-02. Records: D-78, D-79, D-80, D-82.
//
//     class InvoiceFolder : public jumper::HealthCheck {
//     public:
//         explicit InvoiceFolder(const InvoiceSettings& settings) : folder_(settings.folder) {}
//         std::string_view name() const noexcept override { return "invoices"; }
//         jumper::Health check() override { return writable(folder_) ? jumper::Health::up() : jumper::Health::down(); }
//     };
//     void invoices(jumper::Registry& app) {
//         app.settings<InvoiceSettings>("invoices");
//         app.add<InvoiceFolder>(jumper::deps<InvoiceSettings>{}).as<jumper::HealthCheck>();
//     }
//     int main(int argc, char** argv) {
//         return jumper::run(argc, argv, jumper::starters::async, jumper::starters::web, jumper::starters::ops, invoices);
//     }
//
// In this file, in this order: `jumper::Health`, `jumper::HealthCheck`, `jumper::Management`, the starter, the codes.
//
// The endpoints are those of Spring Boot's Actuator, with its paths, its settings and its JSON, so that a probe, a
// dashboard and a script that know the one work with the other. Every answer is `application/json`, and every
// refusal is a problem document of jumper-web. "Where this differs from Spring Boot" lists what is not the same.
//
//   GET  /actuator/health             200 or 503   {"status":"UP","groups":["liveness","readiness"]}
//   GET  /actuator/health/liveness    200 or 503   {"status":"UP"}
//   GET  /actuator/health/readiness   200 or 503   {"status":"UP"}
//   GET  /actuator/health/{check}     200 or 503   one check, when details are shown. 404 otherwise
//   GET  /actuator/info               200          {"app":{"name":"shop","version":"1.4.2"}}
//   GET  /actuator/loggers            200          {"levels":[...],"loggers":{"shop.orders":{"effectiveLevel":"INFO"}}}
//   GET  /actuator/loggers/{name}     200 or 404   {"configuredLevel":"DEBUG","effectiveLevel":"DEBUG"}
//   POST /actuator/loggers/{name}     204          the body is {"configuredLevel":"DEBUG"}, or null to clear it
//   GET  /actuator/metrics            200          {"names":["http.server.request.duration","shop.orders.placed"]}
//   GET  /actuator/metrics/{name}     200 or 404   {"name":...,"baseUnit":...,"measurements":[...],"availableTags":[...]}
//   GET  /actuator/conditions         200          the report of `jumper::Application::conditions()`
//
// What is open, and who may call (D-79). 0.1 has no login, so the answer is in the defaults and in the network:
//   - Only `health` is served unless the settings name more: `management.endpoints.web.exposure.include`. An
//     endpoint that is not named has no route: 404. `*` is refused: name each one.
//   - `health` shows a status and nothing else, unless `management.endpoint.health.show-details` is `always`.
//   - The one action is off: a POST to a logger answers 405, with `allow: GET`, until
//     `management.endpoint.loggers.access` is `unrestricted`. Whoever can reach the port can then make the service log more, which costs disk and can put
//     the data of customers into the log. Switch it on only with a port of its own.
//   - By default the endpoints are on the port of the application, and pass its middleware. So a middleware that
//     asks for a login asks here too: leave the probes open by their names, such as `GET /actuator/health/liveness`.
//   - `management.server.port` moves every endpoint to a port of its own, with no middleware of the application.
//     Who reaches that port is then decided outside the process: by the address it binds, and by the network.
//   - Nobody who calls an endpoint gets: a setting, a secret, the text of a fault or of an exception, a value of an SQL
//     statement, a header or a body of a request. `metrics` gives names, sums and the values of attributes, and
//     `loggers` gives the names of loggers, which show how the program is built.
//
// Health (OPS-01):
//   - `liveness` is the state that the application keeps itself: `jumper::Availability::liveness()`. It never runs
//     a check and never calls another system, and no setting changes that. `correct` is `UP`, `broken` is `DOWN`.
//   - `readiness` is `jumper::Availability::readiness()`: `accepting_traffic` is `UP`, and `refusing_traffic` is
//     `OUT_OF_SERVICE`. It turns to refusing as the first step of a stop (APP-02), and the port still answers for
//     `jumper.stop.delay`, so that a balancer hears it.
//   - Readiness also reflects the checks that the settings declare, and no others:
//     `management.endpoint.health.group.readiness.include: readinessState,db`. A declared check that is `DOWN`
//     makes readiness `DOWN`, which is 503.
//   - `/actuator/health` is the worst of the two states and of every check: `DOWN`, then `OUT_OF_SERVICE`, then
//     `UP`, then `UNKNOWN`. `DOWN` and `OUT_OF_SERVICE` answer 503, the other two 200.
//   - A check runs on the pool for calls that block, never on an event loop, with the time limit
//     `jumper.health.timeout`. A check that throws, and one that is still running at the limit, counts as `DOWN`.
//     The log gets one line at `warn` when a check turns from `UP`, with the name, and with the code of a
//     `jumper::Error`. The caller gets the status.
//   - One check runs once at a time, and its answer is used again for `jumper.health.cache`. So a caller who asks a
//     thousand times a second makes the database answer once a second.
//   - With `show-details` as `always`, the root shows `components`: for each check its status and its details, and
//     `/actuator/health/{check}` answers for one. A check that failed has the detail `error`: the code of the
//     `jumper::Error`, or `exception`, or `timeout`. Never a text.
//   - With `jumper::starters::sql` in the list, a check `db` is there with no code. It is not in 0.1 yet (D-82).
//
// Loggers (OPS-05): the names and the levels are those of `jumper::Logs`.
//   - A GET answers for a logger that code has asked for, or that has a level of its own. Any other name is 404.
//     `configuredLevel` is left out when the logger has none.
//   - A POST sets the level of the logger, and of everything below it that has no level of its own, for as long as
//     the process runs. A logger that nobody has asked for yet gets its level too. `null`, and a body without the
//     member, clear the level.
//   - The levels are TRACE, DEBUG, INFO, WARN, ERROR and OFF, in any case. Any other word is 400. The top logger
//     is `root`, and `ROOT` names it too.
//   - Each change writes one log line at `info` to the logger `jumper.ops`: the logger, the old level and the new one.
//
// Metrics: what `jumper::Telemetry` holds, in the JSON of the Actuator. It needs `jumper::starters::telemetry`.
//   - A counter has one measurement, `COUNT`. A histogram has `COUNT` and `TOTAL`, and `TOTAL_TIME` in place of
//     `TOTAL` when its unit is `s`. `baseUnit` is the unit, and is left out when there is none.
//   - `availableTags` lists each attribute with its values. `?tag=name:value` keeps the points with that value, and
//     may come several times: all must fit. An attribute that a filter names is left out of `availableTags`. A filter without a colon is 400. A name that no metric has, and a filter
//     that fits no point, are 404.
//
// Info: `info.app.name`, `info.app.version` and `info.app.description`, each shown when it is set. Nothing else.
//
// Settings. Those that begin with `management.` are Spring Boot's, and mean what they mean there unless the list of
// differences says otherwise:
//   - `management.endpoints.web.exposure.include`, `health`: a list of `health`, `info`, `loggers`, `metrics` and
//     `conditions`.
//   - `management.endpoint.health.show-details`, `never`: or `always`.
//   - `management.endpoint.health.group.readiness.include`, `readinessState`: and the names of health checks.
//   - `management.endpoint.loggers.access`, `read-only`: or `unrestricted`, or `none`.
//   - `management.server.port`, not set: the port of the application. A number is a port of its own, and 0 is a
//     free one. `management.server.address`, every address, counts only with a port of its own.
//   - `jumper.health.timeout`, 2s: the time limit of one check.
//   - `jumper.health.cache`, 1s: how long the answer of a check is used again. 0 runs it for every caller.
//   - `info.app.name`, `info.app.version`, `info.app.description`, none.
//   A setting that 0.1 cannot follow stops the start with JUMPER-OPS-0001, and `--jumper-check` finds it.
//
// A port of its own (`management.server.port`):
//   - It opens in the phase `resources`, so before the startup tasks of the program, and closes after the port of
//     the application has closed. During a long start, liveness answers 200 and readiness 503 there.
//   - A probe on that port says nothing about the port of the application. Readiness turns to `UP` only after the
//     port of the application is open, so a balancer that reads readiness is not misled.
//   - `jumper::tagged<jumper::Management, jumper::HttpServer>` is that server, for a test that needs its address.
//   - It needs a way to serve routes on a second server, which jumper-web does not have yet (D-82). Until then a
//     value for this setting stops the start with JUMPER-OPS-0001, `why` is `port`.
//
// Where this differs from Spring Boot. A name stays, and this is what it does differently:
//   - `management.endpoint.loggers.access` is `read-only` by default. Spring Boot's default is `unrestricted`.
//   - `management.endpoints.web.exposure.include` takes no `*`, and there is no list to exclude.
//   - `management.endpoint.health.group.liveness.include` is not a setting: liveness never includes a check.
//   - `management.server.port` stops the start in 0.1, with every value, `-1` too: see "A port of its own".
//   - `show-details` has no `when-authorized`: 0.1 has no login. A failed check shows a code, never a message.
//   - A check has a time limit, runs beside the other checks, and its answer is used again for a second. Spring
//     Boot runs them one after another, with no limit, each time.
//   - The name of a check is what its `name()` returns. Spring Boot takes the name of the component.
//   - FATAL is no level. The top logger answers to `root` and to `ROOT`.
//   - `info` shows three settings and needs no `management.info.env.enabled`. It shows no build and no git facts.
//   - `metrics` has the names of OpenTelemetry: `http.server.request.duration`, where Spring Boot says
//     `http.server.requests` by default. A histogram has no `MAX`.
//   - `conditions` is the report of this library, in its own JSON.
//   - No endpoint for the environment, the settings, the components, the routes, a thread dump, a heap dump or a
//     shutdown. No page at `/actuator`. No Prometheus format. No `/livez` and `/readyz`. No groups of the user's own.
//   - A refusal is a problem document. Spring Boot answers a 404 of the Actuator with no body.
//   - The answer for a logger or a metric with a dot in its name has no `Content-Disposition` header.
//
// Rules:
//   - A check answers fast and reads little: one cheap question to one system. It runs for every probe.
//   - Put a check into readiness only when the service is of no use without that system. A database that is down
//     takes every pod out of traffic at once, and then nobody answers, not even with an honest 503.
//   - Never put a secret, a name of a person or the text of a fault into a detail.
#pragma once

#include <jumper/base/error.hpp>
#include <jumper/container/container.hpp>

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
void ops_parts(StarterRegistry& starter);

void the_name_of_a_detail_starts_with_a_letter_and_has_letters_digits_dots_and_underscores(); // Never defined. Its name is the compiler's message.

// The name of a detail of a health answer: a text in quotes, `free_bytes`.
class detail_name {
public:
    template <std::size_t N> consteval detail_name(const char (&text)[N]) : text_(text, N - 1) {
        const auto is_a_letter = [](char letter) { return (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z'); };
        if (text_.empty() || !is_a_letter(text_.front())) the_name_of_a_detail_starts_with_a_letter_and_has_letters_digits_dots_and_underscores();
        for (const char letter : text_)
            if (!is_a_letter(letter) && !(letter >= '0' && letter <= '9') && letter != '.' && letter != '_')
                the_name_of_a_detail_starts_with_a_letter_and_has_letters_digits_dots_and_underscores();
    }
    constexpr std::string_view text() const noexcept { return text_; }

private:
    std::string_view text_;
};

template <class V>
inline constexpr bool is_health_value = (std::is_arithmetic_v<V> && !std::is_same_v<V, char> && !std::is_same_v<V, wchar_t> && !std::is_same_v<V, char8_t> &&
                                         !std::is_same_v<V, char16_t> && !std::is_same_v<V, char32_t>) ||
                                        (std::is_convertible_v<const V&, std::string_view> && !std::is_null_pointer_v<V>);
} // namespace detail

/// What a health check answers: a status, and details for an operator.
///
///     return jumper::Health::up().with("free_bytes", space.available);
///     return jumper::Health::down().with("why", "folder");
///
/// The details are shown only when `management.endpoint.health.show-details` is `always`. Give short facts that
/// the program chose itself: a number, a `bool`, a word. A detail is no place for the text of an exception: that
/// text can hold an address, a user name or a row, and whoever asks for health is not known.
class Health {
public:
    /// The four statuses of Spring Boot's Actuator, in its order of severity: `down` is the worst.
    enum class Status : unsigned char { down, out_of_service, up, unknown };

    /// One detail, as JSON shows it: a number and a `bool` without quotes, a text with them.
    struct Detail {
        std::string name;
        std::string value;
        bool quoted = true;
    };

    static Health up() { return Health{Status::up}; }
    static Health down() { return Health{Status::down}; }
    /// For a check that is switched off on purpose. It answers 503, as `down` does.
    static Health out_of_service() { return Health{Status::out_of_service}; }
    /// For a check that cannot tell. It answers 200.
    static Health unknown() { return Health{Status::unknown}; }

    /// Adds a detail, and gives the answer back: `Health::up().with("pending", 3).with("mode", "primary")`.
    template <class V> Health with(detail::detail_name name, const V& value) && {
        constexpr bool fits = detail::is_health_value<V>;
        static_assert(fits, "jumper: a detail of a health answer is a number, a bool or a short text");
        if constexpr (fits) add(name.text(), value);
        return std::move(*this);
    }
    template <class V> Health with(detail::detail_name name, const V& value) const& { return Health{*this}.with(name, value); }

    Status status() const noexcept { return status_; }
    const std::vector<Detail>& details() const noexcept { return details_; }

    // Not offered: an exception as the reason. Its text would reach whoever asks.
    template <class... A>
        requires(sizeof...(A) > 0)
    static Health down(A&&...) {
        static_assert(detail::never<A...>, "jumper: Health::down() takes nothing. The text of a fault stays in the process: let the exception leave check(), "
                                           "and the log gets it. For a fact of your own write Health::down().with(\"why\", \"folder\")");
        return Health{Status::down};
    }
    // Not offered: Spring Boot's name for `with`.
    template <class... A> Health with_detail(A&&...) const {
        static_assert(detail::never<A...>, "jumper: write with(name, value): jumper::Health::up().with(\"pending\", 3)");
        return *this;
    }

private:
    explicit Health(Status status) noexcept : status_(status) {}
    template <class V> void add(std::string_view name, const V& value) {
        if constexpr (std::is_same_v<V, bool>) details_.push_back({std::string(name), value ? "true" : "false", false});
        else if constexpr (std::is_arithmetic_v<V>) details_.push_back({std::string(name), std::to_string(value), false});
        else if constexpr (std::is_pointer_v<V>) details_.push_back({std::string(name), value ? std::string(value) : std::string(), true}); // A `const char*` may be null.
        else details_.push_back({std::string(name), std::string(std::string_view(value)), true});
    }
    Status status_;
    std::vector<Detail> details_;
};

/// A health check of the program's own: one question to one thing that the service needs. Derive from it, and add
/// the class with `.as<jumper::HealthCheck>()`.
///
///     class Warehouse : public jumper::HealthCheck {
///     public:
///         explicit Warehouse(jumper::HttpClient& http) : http_(http) {}
///         std::string_view name() const noexcept override { return "warehouse"; }
///         jumper::Health check() override {
///             return http_.get("http://warehouse/ping").status() == 200 ? jumper::Health::up() : jumper::Health::down();
///         }
///     };
///     app.add<Warehouse>(jumper::deps<jumper::HttpClient>{}).as<jumper::HealthCheck>();
///
///   - `name()` is the name in the answer, in the path and in the settings: small letters, digits and `-`, beginning
///     with a letter. It returns the same text every time. `liveness`, `readiness`, `livenessState` and
///     `readinessState` are taken. A name that does not fit, and a name twice, stop the start with JUMPER-OPS-0002.
///   - `check()` may block: it runs on the pool for calls that block, one call at a time for one check. It may throw:
///     that is `down`. It has the time limit `jumper.health.timeout`, and `jumper::Context::current()` carries that
///     limit, so a call of `jumper::HttpClient` or of `jumper::SqlClient` inside it ends in time.
///   - A check counts for `/actuator/health`. It counts for readiness only when the settings name it:
///     `management.endpoint.health.group.readiness.include: readinessState,warehouse`. It never counts for liveness.
///   - Without `.as<jumper::HealthCheck>()` the class would be built and never asked. So the start fails then, with
///     JUMPER-OPS-0003, which names the class.
///   - Without `jumper::starters::ops` in the list, nobody asks a check, and nothing fails.
class HealthCheck : public detail::jumper_collected {
public:
    ~HealthCheck() override = default;
    virtual std::string_view name() const noexcept = 0;
    virtual Health check() = 0;

    HealthCheck(const HealthCheck&) = delete;
    HealthCheck& operator=(const HealthCheck&) = delete;

protected:
    HealthCheck() = default;
};

/// The tag of the server on the management port. It is there only when `management.server.port` is set:
///
///     const std::string url = app.component<jumper::tagged<jumper::Management, jumper::HttpServer>>().url();
struct Management {};

namespace starters {
/// Serves the management endpoints. It needs `jumper::starters::web`. The endpoint `metrics` also needs
/// `jumper::starters::telemetry`.
inline constexpr Starter ops{"ops", detail::ops_parts};
} // namespace starters

namespace codes {
/// A setting of the management endpoints that 0.1 cannot follow. It is found at the start, before a port opens,
/// and by `--jumper-check`. Details: `key`, `value`, and `why`: `wildcard` (a `*` in the list to include),
/// `endpoint` (a name that is no endpoint of 0.1), `access` (not `none`, `read-only` or `unrestricted`), `details`
/// (not `never` or `always`), `member` (the readiness group names a check that no component has, or leaves out
/// `readinessState`), `telemetry` (`metrics` is included and `jumper::starters::telemetry` is not in the list) or
/// `port` (a port of its own, which 0.1 cannot serve yet).
inline constexpr Code management_setting_refused{"JUMPER-OPS-0001"};
/// The name of a health check cannot be used. Details: `name`, `component` (the class), and `why`: `letters`,
/// `taken` (one of the four names of the library) or `twice` (then `component` comes twice).
inline constexpr Code health_check_refused{"JUMPER-OPS-0002"};
/// A class derives from `jumper::HealthCheck` and was added without `.as<jumper::HealthCheck>()`, so nobody would
/// ask it. Details: `component`. The start finds what JUMPER-WEB-0003 finds for a middleware, with the same limits.
inline constexpr Code health_check_not_listed{"JUMPER-OPS-0003"};
} // namespace codes

} // namespace jumper

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
