// The settings of the starter `telemetry`, and what they come to. For the library's own sources only.
#pragma once

#include <jumper/base/describe.hpp>
#include <jumper/base/error.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace jumper::detail {

// The names are OpenTelemetry's, and there an empty value counts as not set. So each value is a text here, also a number,
// and `plan_of` reads it.
struct otel_settings { // otel
    struct sdk_settings {
        std::string disabled;
    };
    struct service_settings {
        std::string name;
    };
    struct resource_settings {
        std::string attributes;
    };
    struct traces_settings {
        std::string exporter, sampler;
    };
    struct metrics_settings {
        std::string exporter;
    };
    struct endpoint_settings {
        std::string endpoint;
    };
    struct otlp_settings {
        std::string endpoint, headers, protocol, compression, timeout;
        endpoint_settings traces;
    };
    struct exporter_settings {
        otlp_settings otlp;
    };
    struct size_settings {
        std::string size;
    };
    struct batch_settings {
        size_settings batch;
    };
    struct most_settings {
        size_settings queue;
        batch_settings to_export;
    };
    struct schedule_settings {
        std::string delay;
    };
    struct bsp_settings {
        most_settings max;
        schedule_settings schedule;
    };
    sdk_settings sdk;
    service_settings service;
    resource_settings resource;
    traces_settings traces;
    metrics_settings metrics;
    exporter_settings exporter;
    bsp_settings bsp;
    std::string propagators;
};
constexpr auto describe(type<otel_settings::sdk_settings>) { return fields(field<&otel_settings::sdk_settings::disabled>("true: nothing is recorded and nothing is sent.")); }
constexpr auto describe(type<otel_settings::service_settings>) { return fields(field<&otel_settings::service_settings::name>("service.name of every span.")); }
constexpr auto describe(type<otel_settings::resource_settings>) { return fields(field<&otel_settings::resource_settings::attributes>("More facts about the service: key=value,key=value.")); }
constexpr auto describe(type<otel_settings::traces_settings>) {
    return fields(field<&otel_settings::traces_settings::exporter>("otlp or none."), field<&otel_settings::traces_settings::sampler>("Which traces are recorded: parentbased_always_on and five others."));
}
constexpr auto describe(type<otel_settings::metrics_settings>) { return fields(field<&otel_settings::metrics_settings::exporter>("otlp or none.")); }
constexpr auto describe(type<otel_settings::endpoint_settings>) { return fields(field<&otel_settings::endpoint_settings::endpoint>("The whole address for one kind of data.", secret)); }
constexpr auto describe(type<otel_settings::otlp_settings>) {
    using all = otel_settings::otlp_settings;
    return fields(field<&all::endpoint>("The address of the collector.", secret), field<&all::headers>("Header lines for every batch: key=value,key=value.", secret),
                  field<&all::protocol>("http/protobuf."), field<&all::compression>("none."), field<&all::timeout>("All the time of one batch, with every new try."), field<&all::traces>());
}
constexpr auto describe(type<otel_settings::exporter_settings>) { return fields(field<&otel_settings::exporter_settings::otlp>()); }
constexpr auto describe(type<otel_settings::size_settings>) { return fields(field<&otel_settings::size_settings::size>("A number of spans.")); }
constexpr auto describe(type<otel_settings::batch_settings>) { return fields(field<&otel_settings::batch_settings::batch>()); }
constexpr auto describe(type<otel_settings::most_settings>) {
    return fields(field<&otel_settings::most_settings::queue>(), field<&otel_settings::most_settings::to_export>(named{"export"}));
}
constexpr auto describe(type<otel_settings::schedule_settings>) { return fields(field<&otel_settings::schedule_settings::delay>("How long a span waits for others.")); }
constexpr auto describe(type<otel_settings::bsp_settings>) { return fields(field<&otel_settings::bsp_settings::max>(), field<&otel_settings::bsp_settings::schedule>()); }
constexpr auto describe(type<otel_settings>) {
    return fields(field<&otel_settings::sdk>(), field<&otel_settings::service>(), field<&otel_settings::resource>(), field<&otel_settings::traces>(), field<&otel_settings::metrics>(),
                  field<&otel_settings::exporter>(), field<&otel_settings::bsp>(), field<&otel_settings::propagators>("A list with tracecontext in it."));
}
// `otel.traces.sampler` is a value and also the beginning of this key, so it needs a struct of its own (D-76).
struct sampler_settings { // otel.traces.sampler
    std::string arg;
};
constexpr auto describe(type<sampler_settings>) { return fields(field<&sampler_settings::arg>("The share of a sampler by ratio, from 0 to 1.")); }
struct own_telemetry_settings { // jumper.telemetry
    bool follow_caller = true;
};
constexpr auto describe(type<own_telemetry_settings>) { return fields(field<&own_telemetry_settings::follow_caller>("Whether the trace of a request is its caller's.")); }

struct trace_sampler {
    bool asks_the_caller = true;
    std::uint64_t below = std::uint64_t{1} << 63; // Of the last 63 bits of the trace id. 2^63: every trace.
};

struct telemetry_plan {
    bool records = true; // False: otel.sdk.disabled.
    bool sends = true;   // False: otel.traces.exporter is none.
    bool follows_caller = true;
    trace_sampler sampler;
    std::string host, port, path; // Of the collector.
    std::string header_lines;     // `name: value\r\n` for each of them. A secret.
    std::vector<std::pair<std::string, std::string>> resource;
    std::chrono::nanoseconds timeout{std::chrono::seconds{10}}, delay{std::chrono::seconds{5}};
    std::size_t queue = 2048, batch = 512;
    std::string left_out; // Of the propagators.
};
// Every fault at once: for `--jumper-check` and the start (D-88).
std::vector<Fault> telemetry_faults(const otel_settings& all, const sampler_settings& sampler, const own_telemetry_settings& own);
// Throws jumper::Error with the same faults.
telemetry_plan plan_of(const otel_settings& all, const sampler_settings& sampler, const own_telemetry_settings& own);

} // namespace jumper::detail
