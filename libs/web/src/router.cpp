#include "router.hpp"

#include "base/src/ids.hpp"
#include "base/src/text.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace jumper {
namespace detail {
namespace {

constexpr const char* json_types = "application/json, application/*+json";

kept_route read_line(const route& from) {
    kept_route out;
    out.call = from;
    const std::size_t space = from.line.find(' ');
    out.method = from.line.substr(0, space);
    std::string_view path = from.line.substr(space + 1);
    out.length = path.size();
    while (path.size() > 1) { // `/a/{b}`
        path.remove_prefix(1);
        const std::string_view text = path.substr(0, path.find('/'));
        path.remove_prefix(text.size());
        const bool is_parameter = text.front() == '{';
        out.parts.push_back({is_parameter ? text.substr(1, text.size() - 2) : text, is_parameter});
        if (is_parameter) ++out.parameters, out.length -= text.size() - 1;
        if (path.empty()) break;
    }
    return out;
}
bool matches(const kept_route& route, std::string_view path) {
    path.remove_prefix(1);
    std::size_t at = 0;
    while (at < route.parts.size()) {
        const kept_route::part& part = route.parts[at++];
        const std::size_t end = path.find('/');
        if (!part.is_parameter && path.substr(0, end) != part.text) return false;
        if (end == std::string_view::npos) {
            path = {};
            break;
        }
        path.remove_prefix(end + 1);
    }
    return at == route.parts.size() && path.empty();
}

// Two routes of one method that can match one path, and neither is more specific.
void refuse_rivals(const std::vector<kept_route>& routes) {
    std::vector<Fault> faults;
    for (std::size_t one = 0; one < routes.size(); ++one) {
        for (std::size_t other = one + 1; other < routes.size(); ++other) {
            const kept_route &left = routes[one], &right = routes[other];
            if (left.method != right.method || left.parts.size() != right.parts.size() || left.parameters != right.parameters || left.length != right.length) continue;
            bool same = true, meet = true;
            for (std::size_t at = 0; at < left.parts.size(); ++at) {
                const kept_route::part &ours = left.parts[at], &theirs = right.parts[at];
                same = same && ours.is_parameter == theirs.is_parameter && (ours.is_parameter || ours.text == theirs.text);
                meet = meet && (ours.is_parameter || theirs.is_parameter || ours.text == theirs.text);
            }
            const std::string first(left.call.line), second(right.call.line), first_at = place_of(left.call.at), second_at = place_of(right.call.at);
            if (same)
                faults.push_back({codes::same_route, "the route " + first + " is listed twice.", "take one of them out.", second_at,
                                  {{"route", first, {}}, {"seen_at", first_at, first_at}, {"seen_at", second_at, second_at}}});
            else if (meet)
                faults.push_back({codes::rival_routes, first + " and " + second + " can match one path, and neither is more specific.",
                                  "give one of them a text where the other has a parameter.", second_at, {{"route", first, first_at}, {"route", second, second_at}}});
        }
    }
    if (faults.empty()) return;
    const Code code = faults.front().code;
    throw Error(code, "the routes do not go together.", std::move(faults));
}

std::string_view media_type(std::string_view value) noexcept { return trimmed(value.substr(0, value.find(';'))); }
bool is_json(std::string_view type) noexcept {
    return same_but_for_case(type, "application/json") || (type.size() > 5 && same_but_for_case(type.substr(type.size() - 5), "+json"));
}
// `;q=0`, `; Q=0.00`
bool is_refused(std::string_view entry) noexcept {
    for (std::size_t at = entry.find(';'); at != std::string_view::npos; at = entry.find(';', at + 1)) {
        const std::string_view rest = entry.substr(at + 1), one = trimmed(rest.substr(0, rest.find(';')));
        if (one.size() < 3 || lowered(one[0]) != 'q') continue;
        const std::string_view value = trimmed(trimmed(one.substr(1)).substr(1));
        if (trimmed(one.substr(1)).front() == '=' && value.starts_with('0') && value.find_first_not_of("0.") == std::string_view::npos) return true;
    }
    return false;
}
bool admits_json(const std::optional<std::string>& accept) {
    if (!accept) return true;
    bool out = false;
    each_entry(*accept, [&out](std::string_view entry) {
        const std::string_view type = media_type(entry);
        if ((is_json(type) || type == "*/*" || same_but_for_case(type, "application/*")) && !is_refused(entry)) out = true;
    });
    return out;
}

} // namespace

router::router(All<route_set> sets, All<Middleware> middlewares, const collected_objects& objects, const server_settings& settings, Logs& logs)
    : objects_(objects), limits_{static_cast<std::size_t>(settings.max_json_nesting), static_cast<std::size_t>(settings.max_json_list_items)}, log_(logs.logger("jumper.web")) {
    for (const route_set& set : sets)
        for (const route& one : set.routes()) routes_.push_back(read_line(one));
    refuse_rivals(routes_);
    std::stable_sort(routes_.begin(), routes_.end(), [](const kept_route& one, const kept_route& other) {
        return one.parameters != other.parameters ? one.parameters < other.parameters : one.length > other.length;
    });
    for (Middleware& one : middlewares) middlewares_.push_back(&one);
    std::stable_sort(middlewares_.begin(), middlewares_.end(), [](const Middleware* one, const Middleware* other) { return one->order() < other->order(); });
}

void router::check() const {
    std::vector<Fault::Detail> forgotten;
    std::string names;
    for (const auto& [object, name] : objects_.all) {
        if (dynamic_cast<const Middleware*>(object) == nullptr) continue;
        if (std::any_of(middlewares_.begin(), middlewares_.end(), [one = object](const Middleware* listed) { return static_cast<const jumper_collected*>(listed) == one; })) continue;
        forgotten.push_back({"middleware", name, {}});
        names += (names.empty() ? "" : ", ") + name;
    }
    if (forgotten.empty()) return;
    const std::string reason = "a middleware is built and never called: " + names + ".";
    throw Error(codes::middleware_not_listed, reason, {{codes::middleware_not_listed, reason, "add .as<jumper::Middleware>() to its line.", {}, std::move(forgotten)}});
}

const kept_route* router::find(std::string_view method, std::string_view path) const {
    if (method == "HEAD") method = "GET";
    for (const kept_route& one : routes_)
        if (one.method == method && matches(one, path)) return &one;
    return nullptr;
}

void router::prepare(request_state& request, context_state& context) {
    const kept_route* const found = request.path_can_match ? find(request.text(request.method), request.path) : nullptr;
    request.route = found;
    if (found != nullptr) context.name = found->call.line;
    const std::optional<Trace> callers = trace_of(request.header("traceparent"));
    request.has_callers_trace = callers.has_value();
    context.trace = callers ? *callers : new_trace();
}

Task<Response> router::answer(Request request) {
    std::shared_ptr<const request_state> arrived = request.state();
    return go_on(0, std::move(arrived), std::move(request));
}

Task<Response> router::go_on(std::size_t place, std::shared_ptr<const request_state> arrived, Request request) {
    std::exception_ptr failure;
    try {
        if (place == middlewares_.size()) co_return co_await call(std::move(arrived), std::move(request));
        co_return co_await middlewares_[place]->handle(std::move(request), Next(std::make_shared<chain>(*this, place + 1, std::move(arrived))));
    } catch (const Cancelled&) { throw; } catch (...) {
        failure = std::current_exception();
    }
    co_return failed(std::move(failure));
}

Task<Response> router::call(std::shared_ptr<const request_state> arrived, Request request) {
    const auto* const route = static_cast<const kept_route*>(arrived->route);
    if (route == nullptr) co_return without_route(*arrived);
    if (route->call.takes_json) {
        const std::optional<std::string> type = request.header("content-type");
        if (!type || !is_json(media_type(*type))) co_return problem_answer(415, "This route reads JSON.").with_header("accept", json_types);
    }
    if (route->call.gives_json && !admits_json(request.header("accept"))) co_return problem_answer(406, "This route answers with JSON.").with_header("accept", json_types);
    taking in{*route, std::move(arrived), std::move(request), limits_, false, {}};
    if (route->call.awaits) {
        const Response answer = co_await route->call.awaits(in);
        log_once(answer);
        co_return answer;
    }
    const Response answer = co_await plain_handler([&in] { return in.route.call.plain(in); });
    log_once(answer);
    co_return answer;
}

Response router::without_route(const request_state& request) const {
    std::vector<std::string_view> methods;
    const auto add = [&methods](std::string_view one) {
        if (std::find(methods.begin(), methods.end(), one) == methods.end()) methods.push_back(one);
    };
    const bool is_options = request.text(request.method) == "OPTIONS";
    for (const kept_route& one : routes_) {
        if (!request.path_can_match || !matches(one, request.path)) continue;
        add(one.method);
        if (is_options && one.method == "GET") add("HEAD");
    }
    if (methods.empty()) return problem_answer(404, "There is nothing at this path.");
    if (is_options) add("OPTIONS");
    std::string allow;
    for (const std::string_view one : methods) allow += (allow.empty() ? "" : ",") + std::string(one);
    if (is_options) return Response{200}.with_header("allow", allow);
    return problem_answer(405, "This path has no such method.").with_header("allow", allow);
}

Response router::failed(std::exception_ptr failure) const {
    Response answer = answer_failure(std::move(failure));
    log_once(answer);
    return answer;
}
// Only what made the answer calls this, so a middleware that passes it on logs nothing again.
void router::log_once(const Response& answer) const {
    if (!answer.state()->is_unexpected) return;
    try {
        std::rethrow_exception(answer.failure());
    } catch (const std::exception& known) { log_.error("a request failed {route}: {said}", Context::current().name(), known); } catch (...) {
        log_.error("a request failed {route}: something that is no std::exception was thrown", Context::current().name());
    }
}

void web_parts(StarterRegistry& starter) {
    server_parts(starter);
    starter.add<web_starter>();
    starter.add<router>(deps<All<route_set>, All<Middleware>, collected_objects, server_settings, Logs>{}).as<request_handler>().on_start(&router::check);
}

} // namespace detail

Middleware::~Middleware() = default;

Task<Response> Next::operator()(Request request) {
    detail::chain& rest = *rest_;
    if (std::exchange(rest.used, true)) {
        const std::string route = Context::current().name(), reason = "a middleware called next twice for one request.";
        throw Error(codes::next_called_twice, reason, {{codes::next_called_twice, reason, {}, {}, {{"route", route, {}}}}});
    }
    return rest.of.go_on(rest.place, rest.arrived, std::move(request));
}

} // namespace jumper
