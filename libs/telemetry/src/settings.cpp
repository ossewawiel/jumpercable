#include "settings.hpp"

#include "base/src/text.hpp"
#include "http/src/message.hpp"

#include <jumper/base/error.hpp>
#include <jumper/base/version.hpp>
#include <jumper/config/config.hpp>
#include <jumper/telemetry/telemetry.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <optional>
#include <string_view>
#include <system_error>

#if defined(_WIN32)
#if !defined(NOMINMAX)
#define NOMINMAX
#endif
#if !defined(WIN32_LEAN_AND_MEAN)
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace jumper::detail {
namespace {

std::string name_of_program() {
#if defined(_WIN32)
    std::wstring name(32768, L'\0');
    name.resize(GetModuleFileNameW(nullptr, name.data(), static_cast<DWORD>(name.size())));
    const std::filesystem::path program(name);
#else
    std::error_code none;
    const std::filesystem::path program = std::filesystem::read_symlink("/proc/self/exe", none);
#endif
    const std::u8string text = program.stem().u8string();
    return {text.begin(), text.end()};
}

// `%20` is a space. Nothing: a `%` without two digits.
std::optional<std::string> decoded(std::string_view text) {
    std::string out;
    for (std::size_t at = 0; at < text.size(); ++at) {
        if (text[at] != '%') {
            out += text[at];
            continue;
        }
        if (at + 2 >= text.size() || hex_digit(text[at + 1]) < 0 || hex_digit(text[at + 2]) < 0) return std::nullopt;
        out += static_cast<char>(hex_digit(text[at + 1]) * 16 + hex_digit(text[at + 2]));
        at += 2;
    }
    return out;
}
using pairs = std::vector<std::pair<std::string, std::string>>;
std::optional<pairs> pairs_of(std::string_view list) {
    pairs out;
    bool good = true;
    each_entry(list, [&](std::string_view one) {
        if (one.empty()) return; // A comma at the end.
        const std::size_t sign = one.find('='); // The first: a value may end in `=`.
        const std::string_view key = trimmed(one.substr(0, sign));
        std::optional<std::string> value = sign == std::string_view::npos || key.empty() ? std::nullopt : decoded(trimmed(one.substr(sign + 1)));
        if (value) out.emplace_back(key, std::move(*value));
        else good = false;
    });
    if (!good) return std::nullopt;
    return out;
}

struct address {
    std::string host, port, path;
};
// Gives the word for what is wrong with it, or nothing.
const char* read_address(std::string_view text, address& out) {
    const std::size_t begin = text.find("://");
    if (begin == std::string_view::npos) return "address";
    if (same_but_for_case(text.substr(0, begin), "https")) return "tls";
    if (!same_but_for_case(text.substr(0, begin), "http")) return "address";
    if (std::any_of(text.begin(), text.end(), [](char letter) { return letter <= ' ' || letter > '~'; })) return "address"; // It becomes a line of a request.
    text.remove_prefix(begin + 3);
    const std::size_t end = std::min(text.find_first_of("/?#"), text.size());
    std::string_view place = text.substr(0, end);
    out.path = text.substr(end);
    if (place.find('@') != std::string_view::npos || out.path.find('#') != std::string::npos) return "address";
    const std::size_t colon = place.starts_with('[') ? place.find(':', std::min(place.find(']'), place.size() - 1)) : place.find(':');
    out.port = colon == std::string_view::npos ? "80" : std::string(place.substr(colon + 1));
    place = place.substr(0, colon);
    if (place.starts_with('[')) {
        if (!place.ends_with(']')) return "address";
        place = place.substr(1, place.size() - 2);
    }
    out.host = place;
    const std::optional<whole> port = read_whole(out.port);
    if (out.host.empty() || !port || port->negative || port->size == 0 || port->size > 65535) return "address";
    return nullptr;
}
// Its scheme, host and port: a path and a query can hold a key.
std::string shown_address(std::string_view text) {
    address read;
    if (const char* const why = read_address(text, read); why != nullptr && std::string_view(why) != "tls") return "******";
    const std::size_t begin = text.find("://") + 3;
    const std::string_view place = text.substr(begin, text.find_first_of("/?#", begin) - begin);
    return place.find('@') != std::string_view::npos ? "******" : std::string(text.substr(0, begin)) + std::string(place);
}

struct reader {
    std::vector<Fault> faults;

    void refuse(const char* key, std::string shown, const char* why, std::string reason, std::string fix = {}) {
        faults.push_back({codes::telemetry_setting_refused, "the setting " + std::string(key) + " " + reason, std::move(fix), {}, {{"key", key, {}}, {"value", std::move(shown), {}}, {"why", why, {}}}});
    }
    void one_of(const char* key, std::string_view given, std::initializer_list<std::string_view> known, const char* why) {
        if (given.empty() || std::find(known.begin(), known.end(), given) != known.end()) return;
        std::string all;
        for (const std::string_view one : known) all += (all.empty() ? "" : " or ") + std::string(one);
        refuse(key, std::string(given), why, "is `" + std::string(given) + "`, and jumper-telemetry cannot follow that.", "use " + all + ".");
    }
    void unreadable(const char* key, const std::string& given, const char* wanted) {
        faults.push_back({codes::unreadable_value, "the setting " + std::string(key) + " is `" + given + "`, and that is no " + wanted + ".", {}, {}, {{"key", key, {}}, {"value", given, {}}, {"type", wanted, {}}}});
    }
    void time(const char* key, const std::string& given, std::chrono::nanoseconds& out) {
        if (given.empty()) return;
        const auto read = read_duration(given);
        if (read && *read > std::chrono::nanoseconds::zero()) out = *read;
        else unreadable(key, given, "duration above zero");
    }
    void count(const char* key, const std::string& given, std::size_t& out) {
        if (given.empty()) return;
        const auto read = read_whole(given);
        if (read && !read->negative && read->size >= 1 && read->size <= 1000000) out = static_cast<std::size_t>(read->size);
        else unreadable(key, given, "number from 1 to 1000000");
    }
};

telemetry_plan read_plan(const otel_settings& all, const sampler_settings& sampler, const own_telemetry_settings& own, std::vector<Fault>& faults) {
    telemetry_plan plan;
    reader read;
    plan.follows_caller = own.follow_caller;
    if (!all.sdk.disabled.empty()) {
        if (const std::optional<bool> disabled = read_bool(all.sdk.disabled)) plan.records = !*disabled;
        else read.unreadable("otel.sdk.disabled", all.sdk.disabled, "bool");
    }

    read.one_of("otel.traces.exporter", all.traces.exporter, {"otlp", "none"}, "exporter");
    plan.sends = all.traces.exporter != "none";
    read.one_of("otel.metrics.exporter", all.metrics.exporter, {"otlp", "none"}, "exporter");
    if (plan.records && (all.metrics.exporter.empty() || all.metrics.exporter == "otlp")) // Silence would mean that metrics go out.
        read.refuse("otel.metrics.exporter", "otlp", "exporter", "is `otlp`, also when nobody sets it, and the thin slice sends no metrics.", "set otel.metrics.exporter to none.");
    read.one_of("otel.exporter.otlp.protocol", all.exporter.otlp.protocol, {"http/protobuf"}, "protocol");
    read.one_of("otel.exporter.otlp.compression", all.exporter.otlp.compression, {"none"}, "compression");

    // The sampler.
    const std::string name = all.traces.sampler.empty() ? "parentbased_always_on" : all.traces.sampler;
    plan.sampler.asks_the_caller = name.starts_with("parentbased_");
    const std::string_view kind = plan.sampler.asks_the_caller ? std::string_view(name).substr(12) : std::string_view(name);
    if (kind == "always_off") plan.sampler.below = 0;
    else if (kind == "traceidratio") {
        const std::optional<double> share = sampler.arg.empty() ? std::optional<double>(1.0) : read_real(sampler.arg);
        if (!share || !(*share >= 0 && *share <= 1)) read.refuse("otel.traces.sampler.arg", sampler.arg, "ratio", "is `" + sampler.arg + "`, and a share goes from 0 to 1.");
        else plan.sampler.below = static_cast<std::uint64_t>(std::ldexp(*share, 63));
    } else if (kind != "always_on")
        read.refuse("otel.traces.sampler", name, "sampler", "is `" + name + "`, and there is no such sampler.",
                    "use always_on, always_off or traceidratio, alone or with parentbased_ before it.");

    // The collector.
    const bool has_own = !all.exporter.otlp.traces.endpoint.empty();
    const char* const key = has_own ? "otel.exporter.otlp.traces.endpoint" : "otel.exporter.otlp.endpoint";
    const std::string& given = has_own ? all.exporter.otlp.traces.endpoint : all.exporter.otlp.endpoint;
    const std::string where = given.empty() ? std::string("http://localhost:4318") : given;
    address collector;
    const char* why = read_address(where, collector);
    if (why == nullptr && !has_own && collector.path.find('?') != std::string::npos) why = "address"; // A path is added to it.
    if (why != nullptr)
        read.refuse(key, shown_address(where), why, std::string_view(why) == "tls" ? "asks for https, and this version has no TLS." : "is no address of the form http://host:port, or has a user or a query in it.",
                    std::string_view(why) == "tls" ? "send to a collector on the same host or in the same pod, with http." : std::string{});
    if (!has_own) {
        while (collector.path.ends_with('/')) collector.path.pop_back();
        collector.path += "/v1/traces";
    } else if (!collector.path.starts_with('/')) collector.path = '/' + collector.path;
    plan.host = std::move(collector.host), plan.port = std::move(collector.port), plan.path = std::move(collector.path);

    if (const auto lines = pairs_of(all.exporter.otlp.headers)) {
        for (const auto& [line, value] : *lines) {
            const bool is_plain = std::all_of(value.begin(), value.end(), [](char letter) { return letter == '\t' || (letter >= ' ' && letter <= '~'); });
            if (is_token(line) && is_plain) plan.header_lines += line + ": " + value + "\r\n";
            else read.refuse("otel.exporter.otlp.headers", "******", "pairs", "has a name or a value that no header line can hold.");
        }
    } else read.refuse("otel.exporter.otlp.headers", "******", "pairs", "is no list of key=value.");

    // Who sends.
    if (const auto facts = pairs_of(all.resource.attributes)) plan.resource = *facts;
    else read.refuse("otel.resource.attributes", all.resource.attributes, "pairs", "is no list of key=value.");
    const auto set = [&plan](const char* fact, std::string value, bool wins) {
        const auto found = std::find_if(plan.resource.begin(), plan.resource.end(), [fact](const auto& one) { return one.first == fact; });
        if (found == plan.resource.end()) plan.resource.emplace_back(fact, std::move(value));
        else if (wins) found->second = std::move(value);
    };
    if (!all.service.name.empty()) set("service.name", all.service.name, true);
    else set("service.name", "unknown_service:" + name_of_program(), false);
    set("telemetry.sdk.name", "jumpercable", true);
    set("telemetry.sdk.language", "cpp", true);
    set("telemetry.sdk.version", std::string(version()), true);

    read.time("otel.exporter.otlp.timeout", all.exporter.otlp.timeout, plan.timeout);
    read.time("otel.bsp.schedule.delay", all.bsp.schedule.delay, plan.delay);
    read.count("otel.bsp.max.queue.size", all.bsp.max.queue.size, plan.queue);
    read.count("otel.bsp.max.export.batch.size", all.bsp.max.to_export.batch.size, plan.batch);
    if (all.bsp.max.to_export.batch.size.empty()) plan.batch = std::min(plan.batch, plan.queue);
    if (plan.batch > plan.queue)
        read.refuse("otel.bsp.max.export.batch.size", std::to_string(plan.batch), "batch", "is larger than the queue, which holds " + std::to_string(plan.queue) + " spans.");

    if (!all.propagators.empty()) {
        bool has_ours = false;
        each_entry(all.propagators, [&](std::string_view one) {
            if (one == "tracecontext") has_ours = true;
            else if (!one.empty()) plan.left_out += (plan.left_out.empty() ? "" : ", ") + std::string(one);
        });
        if (!has_ours) read.refuse("otel.propagators", all.propagators, "propagator", "leaves out tracecontext, the only form that this version reads and sends.", "add tracecontext to the list.");
    }
    faults = std::move(read.faults);
    return plan;
}

} // namespace

std::vector<Fault> telemetry_faults(const otel_settings& all, const sampler_settings& sampler, const own_telemetry_settings& own) {
    std::vector<Fault> faults;
    static_cast<void>(read_plan(all, sampler, own, faults));
    return faults;
}
telemetry_plan plan_of(const otel_settings& all, const sampler_settings& sampler, const own_telemetry_settings& own) {
    std::vector<Fault> faults;
    telemetry_plan plan = read_plan(all, sampler, own, faults);
    if (faults.empty()) return plan;
    const Code code = faults.front().code;
    throw Error(code, "the settings of telemetry cannot be followed.", std::move(faults));
}

} // namespace jumper::detail
