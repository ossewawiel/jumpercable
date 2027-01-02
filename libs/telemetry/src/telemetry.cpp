#include "exporter.hpp"
#include "recorder.hpp"
#include "settings.hpp"

#include "base/src/text.hpp"
#include "http/src/observer.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace jumper::detail {
namespace {

// The span of every request (OPS-02). The server calls it on the event loop of the connection.
class request_spans final : public request_observer {
public:
    explicit request_spans(telemetry_state& state) : state_(state) {}

    void begins(const request_state& request, context_state& context) override {
        if (!state_.plan.records) return;
        const std::string_view method = request.text(request.method);
        static constexpr std::array<std::string_view, 10> known{"CONNECT", "DELETE", "GET", "HEAD", "OPTIONS", "PATCH", "POST", "PUT", "QUERY", "TRACE"};
        const bool is_known = std::find(known.begin(), known.end(), method) != known.end();
        // The name of the work is the line of the route: `GET /orders/{id}`, also for HEAD.
        const std::string_view line = context.name;
        const std::string_view route = request.route != nullptr && line.find(' ') != std::string_view::npos ? line.substr(line.find(' ') + 1) : std::string_view{};
        std::string name(is_known ? method : "HTTP");
        if (!route.empty()) name += ' ', name += route;
        state_.begin(context, name, span_kind::server, request.has_callers_trace);
        if (!context.span) return;
        span_state& span = *context.span;
        span.put("http.request.method", is_known ? method : "_OTHER");
        span.put("url.path", request.text(request.raw_path));
        span.put("url.scheme", "http");
        if (!route.empty()) span.put("http.route", route);
        const std::string_view first_line = std::string_view(request.head).substr(0, request.head.find('\r'));
        if (const std::size_t at = first_line.rfind("HTTP/"); at != std::string_view::npos) span.put("network.protocol.version", first_line.substr(at + 5));
        if (const std::optional<std::string> host = request.header("host"); host && !host->empty()) {
            const std::size_t colon = host->find(':', host->front() == '[' ? std::min(host->find(']'), host->size()) : 0);
            const auto port = colon == std::string::npos ? std::nullopt : read_whole(std::string_view(*host).substr(colon + 1));
            span.put("server.address", std::string_view(*host).substr(0, colon));
            span.put("server.port", attribute_value_of(port && !port->negative && port->size <= 65535 ? static_cast<int>(port->size) : 80));
        }
    }

    void ended(const Context& context, request_end how, int status) noexcept override {
        const std::shared_ptr<span_state>& span = context.state()->span;
        if (!span) return;
        if (how == request_end::answered) {
            span->put("http.response.status_code", attribute_value_of(status));
            if (status >= 500) {
                const std::array<char, 3> digits{static_cast<char>('0' + status / 100 % 10), static_cast<char>('0' + status / 10 % 10), static_cast<char>('0' + status % 10)};
                span->fail(std::string_view(digits.data(), digits.size()), false);
            }
        } else if (how != request_end::client_gone) span->fail(how == request_end::out_of_time ? "timeout" : "stopped", false);
        state_.end(span);
    }

private:
    telemetry_state& state_;
};

} // namespace

void telemetry_parts(StarterRegistry& starter) {
    starter.settings<otel_settings>("otel");
    starter.settings<sampler_settings>("otel.traces.sampler");
    starter.settings<own_telemetry_settings>("jumper.telemetry");
    starter.check(deps<otel_settings, sampler_settings, own_telemetry_settings>{}, [](const otel_settings& all, const sampler_settings& sampler, const own_telemetry_settings& own) { return telemetry_faults(all, sampler, own); });
    starter.add<telemetry_state>(deps<otel_settings, sampler_settings, own_telemetry_settings>{},
                                 [](const otel_settings& all, const sampler_settings& sampler, const own_telemetry_settings& own) { return std::make_unique<telemetry_state>(plan_of(all, sampler, own)); })
        .phase(Phase::infrastructure);
    starter.add<Telemetry>(deps<telemetry_state>{}).phase(Phase::infrastructure);
    starter.add<request_spans>(deps<telemetry_state>{}).as<request_observer>().phase(Phase::infrastructure);
    starter.add<span_exporter>(deps<telemetry_state, EventLoops, Logs>{}).phase(Phase::infrastructure).on_start(&span_exporter::start).on_stop(&span_exporter::stop);
}

} // namespace jumper::detail
