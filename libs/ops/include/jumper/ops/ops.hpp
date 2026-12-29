// jumper-ops: what a platform and an operator ask a running service over HTTP. Does it live, does it take traffic,
// what does it count, and one action: the level of a logger. One include for the module (AG-05). The starter serves
// the endpoints, and a user writes code only for a health check of the program's own.
// Contracts: OPS-01, OPS-05, the first step of APP-02, and the endpoint half of OPS-02. Cloud rules: CN-02, CN-23.
// Records: D-78, D-79, D-80, D-82.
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
// In this file, in this order: `jumper::Health`, `jumper::HealthCheck`, the starter with its endpoints and its
// settings, the codes. Each rule stands at the class, the endpoint or the setting that it is about.
//
// What holds everywhere:
//   - The endpoints are those of Spring Boot's Actuator, with its paths, its settings and its JSON, so that a probe, a
//     dashboard and a script that know the one work with the other. A line with "Spring Boot:" says where they differ.
//   - 0.1 has no login of its own and one port. Three things decide who may call an endpoint: what the settings
//     switch on, the network in front of the port, and a middleware of the program, which every endpoint passes as
//     every route does. Only `health` is on by default.
//   - Nobody who calls an endpoint gets a secret, the text of a fault or of an exception, a value of an SQL statement,
//     or a header or a body of a request. Of the settings he gets the three of `info` and the levels of the loggers.
//   - Every answer is `application/json`, and the order of the members of an object carries no meaning. Every
//     refusal is a problem document of jumper-web (Spring Boot: no body for a 404).
#pragma once

#include <jumper/base/error.hpp>
#include <jumper/container/container.hpp>

#include <charconv>
#include <cmath>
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
// A number as JSON writes it, whatever the locale of the program is: the shortest text that reads back the same.
template <class V> std::string health_number(V value) {
    if constexpr (std::is_floating_point_v<V>) {
        if (std::isnan(value)) return "nan";
        if (std::isinf(value)) return value < 0 ? "-inf" : "inf";
    }
    char text[40];
    return std::string(text, std::to_chars(text, text + sizeof text, value).ptr);
}
} // namespace detail

/// What a health check answers: a status, and details for an operator.
///
///     return jumper::Health::up().with("free_bytes", space.available);
///     return jumper::Health::down().with("why", "folder");
///
/// The details are shown only when `management.endpoint.health.show-details` is `always`. Give short facts that
/// the program chose itself: a number, a `bool`, a word. A detail is no place for the text of an exception: that
/// text can hold an address, a user name or a row, and whoever asks for health is not known.
class [[nodiscard("jumper: with(...) gives a new Health and changes nothing. Write health = health.with(...), or return jumper::Health::up().with(...)")]] Health {
public:
    /// The four statuses of Spring Boot's Actuator, in its order of severity: `down` is the worst.
    enum class Status : unsigned char { down, out_of_service, up, unknown };

    /// One detail, as JSON shows it: a number and a `bool` without quotes, a text with them. A number that is
    /// infinite or no number is a text: `"inf"`, `"-inf"`, `"nan"`.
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

    /// A new answer with one more detail: `Health::up().with("pending", 3).with("mode", "primary")`.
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
    // Not offered: Spring Boot's name for `with`, in both spellings.
    template <class... A> Health with_detail(A&&...) const {
        static_assert(detail::never<A...>, "jumper: write with(name, value): jumper::Health::up().with(\"pending\", 3)");
        return *this;
    }
    template <class... A> Health withDetail(A&&... given) const { return with_detail(std::forward<A>(given)...); }

private:
    explicit Health(Status status) noexcept : status_(status) {}
    template <class V> void add(std::string_view name, const V& value) {
        if constexpr (std::is_same_v<V, bool>) details_.push_back({std::string(name), value ? "true" : "false", false});
        else if constexpr (std::is_floating_point_v<V>) details_.push_back({std::string(name), detail::health_number(static_cast<double>(value)), !std::isfinite(static_cast<double>(value))});
        else if constexpr (std::is_arithmetic_v<V>) details_.push_back({std::string(name), detail::health_number(value), false});
        else if constexpr (std::is_pointer_v<V>) details_.push_back({std::string(name), value ? std::string(value) : std::string(), true}); // A `const char*` may be null.
        else details_.push_back({std::string(name), std::string(std::string_view(value)), true});
    }
    Status status_;
    std::vector<Detail> details_;
};

/// A health check of the program's own: one cheap question to one thing that the service needs. Derive from it, and
/// add the class with `.as<jumper::HealthCheck>()`.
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
/// The name:
///   - `name()` is the name in the answer, in the path and in the settings: small letters, digits and `-`, beginning
///     with a letter, the same text every time (Spring Boot: the name of the component). `liveness`, `readiness`,
///     `livenessState` and `readinessState` are taken. A name that does not fit, and a name twice, stop the start
///     with JUMPER-OPS-0002.
///   - Without `.as<jumper::HealthCheck>()` the class would be built and never asked. So the start fails then, with
///     JUMPER-OPS-0003, which names the class. Without `jumper::starters::ops` nobody asks a check, and nothing fails.
/// What it counts for:
///   - `/actuator/health`, always. Readiness, only when the settings name it:
///     `management.endpoint.health.group.readiness.include: readinessState,warehouse`. Liveness, never. One log line
///     at `info` lists, at the start, the checks that readiness does not follow.
///   - Name a check for readiness only when the service is of no use without that system. A database that is down
///     then takes every pod out of traffic at once.
/// How `check()` runs (Spring Boot: one after another, with no limit, for every caller):
///   - On a thread of the plain pool, the pool of the plain handlers (`jumper.async.plain.threads`). So it may block,
///     and it may call `jumper::HttpClient` and `jumper::SqlClient`, as a plain handler may.
///   - One run at a time for one check, beside the runs of the other checks. Its answer is used again for
///     `jumper.health.cache`. While a run is on its way, every caller waits for that run, and no second one starts.
///   - A run has `jumper.health.timeout`. `jumper::Context::current()` carries that limit, so a call of
///     `jumper::HttpClient` or of `jumper::SqlClient` inside it ends there. A run that the limit ended, and one
///     that is still going at the limit, is `DOWN` with `timeout` for every caller, at once, until it has returned.
///   - A run that throws is `DOWN`. The caller then sees one detail, `error`: the code of a `jumper::Error`,
///     `exception`, `timeout` or `no_thread`. Never a text. The log gets one line at `warn` when a check turns from
///     `UP`, with its name and the code.
///   - When no thread of the plain pool is free, the run does not start and does not wait in the queue. The check
///     keeps its last answer for as long as that answer is younger than `jumper.health.max-age`. Past that, and with
///     no answer yet, it is `DOWN` with `no_thread`. So a peak of load takes no pod out of traffic, and a pool that
///     stays busy, as it does when every handler waits for a database that is gone, shows after that time.
///   - The limit, the cache and the age are real time, also under a `jumper::TestClock`.
///   - A run that has not returned at the end of the stop makes the stop incomplete (JUMPER-APP-0003).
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

namespace starters {
/// Serves the management endpoints on the port of the application. It needs `jumper::starters::web`, and the
/// endpoint `metrics` also needs `jumper::starters::telemetry`.
/// The endpoints are routes of the web starter, so they pass the middleware of the application. A middleware that
/// asks for a login lets the three probes pass by their names: `GET /actuator/health`,
/// `GET /actuator/health/liveness` and `GET /actuator/health/readiness`. Without that, the platform restarts the
/// pod again and again.
///
/// `health` (OPS-01), served by default:
///
///     GET /actuator/health             200 or 503   {"status":"UP","groups":["liveness","readiness"]}
///     GET /actuator/health/liveness    200 or 503   {"status":"UP"}
///     GET /actuator/health/readiness   200 or 503   {"status":"UP"}
///     GET /actuator/health/{check}     200 or 503   {"status":"UP","details":{"free_bytes":1048576}}
///
///   - `liveness` is `jumper::Availability::liveness()`: `correct` is `UP`, `broken` is `DOWN`. It never runs a check
///     and never calls another system, and no setting changes that (Spring Boot: a setting can add a check).
///   - Nothing answers before the start has ended, because the port opens last. A start that can take long, such as one
///     with a long migration, needs a startup probe of the platform on `/actuator/health/liveness`.
///   - `readiness` is `jumper::Availability::readiness()`: `accepting_traffic` is `UP`, `refusing_traffic` is
///     `OUT_OF_SERVICE`. It turns to refusing as the first step of a stop (APP-02), and the port still answers for
///     `jumper.stop.delay`, so that a balancer hears it. A check that the settings name for readiness, and that is
///     `DOWN`, makes readiness `DOWN`. Only the endpoint follows a check: `jumper::Availability::readiness()` and
///     its listeners do not.
///   - `/actuator/health` is the worst of the two states and of every check: `DOWN`, then `OUT_OF_SERVICE`, then
///     `UP`, then `UNKNOWN`. `DOWN` and `OUT_OF_SERVICE` answer 503, the other two 200.
///   - Liveness, and readiness without a named check, are answered on the event loop and wait for no pool. So a full
///     pool fails no probe.
///   - With `show-details` as `always`, the root and `readiness` also have `components`: the two states, and each
///     check that counts there, with its details. `/actuator/health/{check}` then answers for one check, and is
///     404 otherwise.
///
///         {"status":"DOWN","components":{"invoices":{"status":"UP","details":{"free_bytes":1048576}},
///          "livenessState":{"status":"UP"},"readinessState":{"status":"UP"},
///          "warehouse":{"status":"DOWN","details":{"error":"JUMPER-HTTP-0001"}}},"groups":["liveness","readiness"]}
///
///   - With `jumper::starters::sql` in the list, jumper-sql adds a check `db` with no code: one round trip to the
///     database, and no details. `management.health.db.enabled` as `false` leaves it out. A check of the program's
///     own with the name `db` beside it stops the start: switch the library's off, or give yours another name.
///
/// `loggers` (OPS-05), when the settings name it. The names and the levels are those of `jumper::Logs`:
///
///     GET  /actuator/loggers          200   {"levels":["OFF","ERROR","WARN","INFO","DEBUG","TRACE"],
///                                            "loggers":{"root":{"configuredLevel":"INFO","effectiveLevel":"INFO"},
///                                                       "shop.Billing":{"effectiveLevel":"INFO"}}}
///     GET  /actuator/loggers/{name}   200   {"configuredLevel":"DEBUG","effectiveLevel":"DEBUG"}
///     POST /actuator/loggers/{name}   204   no body. The request has {"configuredLevel":"DEBUG"}
///
///   - A GET answers for a logger that code has asked for, or that has a level of its own. Any other name is 404.
///     `configuredLevel` is left out when the logger has no level of its own.
///   - A POST sets the level of the logger, and of everything below it that has no level of its own, for as long as
///     the process runs. `{"configuredLevel":null}` and `{}` clear the level. A name that no code has asked for yet
///     gets its level too: the service keeps 1000 such names, and one more is 400.
///   - The levels are TRACE, DEBUG, INFO, WARN, ERROR and OFF, in any case. Any other word is 400 (Spring Boot: FATAL
///     too). The top logger is `root`, and `ROOT` names it too.
///   - The POST is 405, with `allow: GET`, until `management.endpoint.loggers.access` is `unrestricted`. Without
///     `content-type: application/json` it is 415: a page of another site can then not send it from a browser
///     without asking the server first, and nothing here says yes.
///   - Each change writes one log line at `info` to the logger `jumper.ops`, whatever the levels are: the logger, the
///     old level and the new one. So nobody switches the log off unseen.
///
/// `metrics`, when the settings name it: what `jumper::Telemetry` holds, under OpenTelemetry's names (Spring Boot:
/// `http.server.requests` by default, where this has `http.server.request.duration`):
///
///     GET /actuator/metrics          200   {"names":["http.server.request.duration","shop.orders.placed"]}
///     GET /actuator/metrics/{name}   200   {"name":"shop.orders.placed","baseUnit":"{order}",
///                                           "measurements":[{"statistic":"COUNT","value":28.0}],
///                                           "availableTags":[{"tag":"shop.channel","values":["web","phone"]}]}
///
///   - `names` is in the order of the names. A counter has one measurement, `COUNT`, which is 0 before anything was
///     added. A histogram has `COUNT` and `TOTAL`, and `TOTAL_TIME` in place of `TOTAL` when its unit is `s` (Spring
///     Boot: a timer has `MAX` too). `baseUnit` is the unit as the instrument has it, and is left out when there is
///     none (Spring Boot: `seconds`, where this has `s`).
///   - `availableTags` lists each attribute with its values, in the order in which they were first recorded.
///     `?tag=name:value` keeps the points with that value, and may come several times: all must fit. An attribute
///     that a filter names is left out of `availableTags`. A filter without a colon is 400. A name that no metric
///     has, and a filter that fits no point, are 404.
///
/// `info`, when the settings name it: `GET /actuator/info` gives `{"app":{"name":"shop","version":"1.4.2"}}`, from
/// `info.app.name`, `info.app.version` and `info.app.description`, each shown when it is set, and `{}` with none
/// (Spring Boot: every setting below `info.` after a second setting, and the facts of the build).
///
/// `conditions`, when the settings name it: `GET /actuator/conditions` gives the JSON of
/// `jumper::Application::conditions()` (Spring Boot: its own report).
///
/// 0.1 has no page at `/actuator`, no `/livez` and no `/readyz`: each is 404. D-82 lists what else is left out.
///
/// Settings. Those that begin with `management.` are Spring Boot's, and mean what they mean there unless the line
/// says otherwise. A value that 0.1 cannot follow stops the start with JUMPER-OPS-0001.
///   - `management.endpoints.web.exposure.include`, `health`: a list of `health`, `info`, `loggers`, `metrics` and
///     `conditions`. An endpoint that is not named has no route. A list that leaves `health` out takes the three
///     probes away: the platform gets 404, and restarts the pod. `*` stops the start: name each one (Spring Boot:
///     `*` serves all, and a second list excludes).
///   - `management.endpoint.health.show-details`, `never`: or `always` (Spring Boot: also `when-authorized`).
///   - `management.endpoint.health.group.readiness.include`, `readinessState`: and the names of the checks that
///     readiness follows. `readinessState` stays in the list (Spring Boot: it may be left out).
///     `management.endpoint.health.group.liveness.include` is no setting.
///   - `management.health.db.enabled`, true: the check `db` of jumper-sql.
///   - `management.endpoint.loggers.access`, `read-only`: or `unrestricted`, or `none`, which takes the endpoint away
///     (Spring Boot: `unrestricted` by default). With `unrestricted`, whoever reaches the port can make the service
///     log everything, which costs disk and can put the data of customers into the log, or log nothing. Switch it
///     on only where a proxy, a network rule or a middleware of the program keeps strangers from
///     `/actuator/loggers`. A page in a browser that reaches the port under a host name of its own (DNS rebinding)
///     is such a stranger.
///   - `management.server.port` and `management.server.address` stop the start: 0.1 has one port (Spring Boot: a
///     port of their own for the endpoints).
///   - `jumper.health.timeout`, 2s, `jumper.health.cache`, 1s, and `jumper.health.max-age`, 30s: see
///     `jumper::HealthCheck`. With a cache of 0 no answer is used again, and callers that wait together still share
///     one run. When readiness names a check, give the probe of the platform a longer time limit than
///     `jumper.health.timeout`: Kubernetes gives a probe one second unless it is told otherwise.
///   - `info.app.name`, `info.app.version`, `info.app.description`, none.
inline constexpr Starter ops{"ops", detail::ops_parts};
} // namespace starters

namespace codes {
/// A setting of the management endpoints that 0.1 cannot follow. It is found at the start, before the port opens.
/// Details: `key`, `value`, and `why`: `wildcard` (a `*` in the list to include), `endpoint` (a name that is no
/// endpoint of 0.1), `access` (not `none`, `read-only` or `unrestricted`), `details` (not `never` or `always`),
/// `member` (the readiness group names a check that no component has, or leaves out `readinessState`), `telemetry`
/// (`metrics` is included and `jumper::starters::telemetry` is not in the list) or `port` (`management.server.port`
/// or `management.server.address`). `--jumper-check` finds each of these but a wrong name of a check in `member`:
/// the name of a check is known only when the check is built.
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
