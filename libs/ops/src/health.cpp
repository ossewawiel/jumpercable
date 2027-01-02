#include "health.hpp"

#include "base/src/context_state.hpp"
#include "base/src/fields.hpp"

#include <jumper/json/json.hpp>
#include <jumper/web/web.hpp>

#include <algorithm>
#include <exception>

namespace jumper::detail {
namespace {

using Status = Health::Status;

const char* text_of(Status status) noexcept {
    switch (status) {
    case Status::down: return "DOWN";
    case Status::out_of_service: return "OUT_OF_SERVICE";
    case Status::up: return "UP";
    case Status::unknown: break;
    }
    return "UNKNOWN";
}
Response json_answer(Status status, std::string body) {
    return Response{status == Status::down || status == Status::out_of_service ? 503 : 200}.with_body(std::move(body), "application/json");
}
// `"status":"UP","details":{"a":1}`
std::string members_of(const Health& health, const std::string& error) {
    std::string made = std::string("\"status\":\"") + text_of(health.status()) + '"', details;
    const auto add = [&details](const std::string& name, const std::string& value) { details += (details.empty() ? "" : ",") + to_json(name) + ':' + value; };
    for (const Health::Detail& one : health.details()) add(one.name, one.quoted ? to_json(one.value) : one.value);
    if (!error.empty()) add("error", to_json(error));
    if (!details.empty()) made += ",\"details\":{" + details + '}';
    return made;
}

// From here on, a plain call of this task runs at once or not at all.
struct never_queue : own_wait {
    bool await_ready() const noexcept { return false; }
    template <class P> bool await_suspend(std::coroutine_handle<P> here) {
        task_base& task = here.promise();
        auto inner = copy_of(task.context);
        inner->never_queues = true;
        task.context = Context(std::move(inner));
        return false;
    }
    void await_resume() const noexcept {}
};

bool is_name(std::string_view name) noexcept {
    const auto is_small = [](char letter) { return letter >= 'a' && letter <= 'z'; };
    return !name.empty() && is_small(name.front()) &&
           std::all_of(name.begin(), name.end(), [&](char letter) { return is_small(letter) || (letter >= '0' && letter <= '9') || letter == '-'; });
}
bool is_taken(std::string_view name) noexcept { return name == "liveness" || name == "readiness" || name == "livenessState" || name == "readinessState"; }

Fault refused_setting(const char* key, const std::string& value, const char* why, std::string reason, std::string fix) {
    return {codes::management_setting_refused, std::move(reason), std::move(fix), {}, {{"key", key, {}}, {"value", value, {}}, {"why", why, {}}}};
}
Fault refused_check(const std::string& name, std::vector<std::string> classes, const char* why, std::string reason, std::string fix) {
    Fault made{codes::health_check_refused, std::move(reason), std::move(fix), {}, {{"name", name, {}}}};
    for (std::string& one : classes) made.details.push_back({"component", std::move(one), {}});
    made.details.push_back({"why", why, {}});
    return made;
}

// What the settings alone tell. What needs the checks themselves is found in `start`.
constexpr const char* group = "management.endpoint.health.group.readiness.include";
std::vector<Fault> management_faults(const exposure_settings& exposure, const health_settings& health, const other_port& other) {
    std::vector<Fault> faults;
    constexpr const char *exposed = "management.endpoints.web.exposure.include", *shown = "management.endpoint.health.show-details";
    for (const std::string& one : exposure.include) {
        if (one == "*") faults.push_back(refused_setting(exposed, one, "wildcard", "`*` serves no endpoint in 0.1.", "name each endpoint that you want."));
        else if (one != "health" && one != "info" && one != "loggers" && one != "metrics" && one != "conditions")
            faults.push_back(refused_setting(exposed, one, "endpoint", "0.1 has no endpoint `" + one + "`.", "write health, info, loggers, metrics or conditions."));
    }
    if (health.show_details != "never" && health.show_details != "always")
        faults.push_back(refused_setting(shown, health.show_details, "details", "the details are shown never or always.", "write never or always."));
    if (other.port) faults.push_back(refused_setting("management.server.port", *other.port, "port", "0.1 has one port for everything.", "take the setting out."));
    if (other.address) faults.push_back(refused_setting("management.server.address", *other.address, "port", "0.1 has one port for everything.", "take the setting out."));
    const std::vector<std::string>& members = health.group.readiness.include;
    if (std::find(members.begin(), members.end(), "readinessState") == members.end())
        faults.push_back(refused_setting(group, "", "member", "readiness always follows the state of the application.", "add readinessState to the list."));
    return faults;
}

} // namespace

health_board::health_board(const every_health_setting& settings, All<HealthCheck> checks, const collected_objects& objects, const Availability& state, EventLoops& loops, Logs& logs)
    : settings_(settings), objects_(objects), state_(state), log_(logs.logger("jumper.ops")), work_(loops) {
    for (HealthCheck& one : checks) {
        checks_.push_back(std::make_unique<watched>());
        checks_.back()->check = &one;
        checks_.back()->name = one.name();
    }
}

void health_board::start() {
    std::vector<Fault> faults;
    // The names.
    const auto class_of = [this](const HealthCheck* check) {
        for (const auto& [object, name] : objects_.all)
            if (dynamic_cast<const HealthCheck*>(object) == check) return name;
        return std::string();
    };
    for (std::size_t at = 0; at < checks_.size(); ++at) {
        const std::string& name = checks_[at]->name;
        if (is_taken(name)) faults.push_back(refused_check(name, {class_of(checks_[at]->check)}, "taken", "the name " + name + " belongs to the library.", "give the health check another name."));
        else if (!is_name(name))
            faults.push_back(refused_check(name, {class_of(checks_[at]->check)}, "letters", "`" + name + "` is no name of a health check.",
                                           "take small letters, digits and `-`, and begin with a letter."));
        for (std::size_t other = 0; other < at; ++other)
            if (checks_[other]->name == name)
                faults.push_back(refused_check(name, {class_of(checks_[other]->check), class_of(checks_[at]->check)}, "twice", "two health checks have the name " + name + ".",
                                               "give one of them another name."));
    }
    for (const auto& [object, name] : objects_.all) {
        const auto* const check = dynamic_cast<const HealthCheck*>(object);
        if (check == nullptr || std::any_of(checks_.begin(), checks_.end(), [check](const auto& one) { return one->check == check; })) continue;
        faults.push_back({codes::health_check_not_listed, "a health check is built and never asked: " + name + ".", "add .as<jumper::HealthCheck>() to its line.", {}, {{"component", name, {}}}});
    }

    // What readiness follows. The names of the checks are known only now.
    for (const std::string& wanted : settings_.health.group.readiness.include) {
        if (wanted == "readinessState") continue;
        const auto found = std::find_if(checks_.begin(), checks_.end(), [&wanted](const auto& one) { return one->name == wanted; });
        if (found != checks_.end()) (*found)->counts_for_readiness = true;
        else faults.push_back(refused_setting(group, wanted, "member", "no health check has the name `" + wanted + "`.", "name a check that the application has, or add it."));
    }
    if (!faults.empty()) {
        const Code code = faults.front().code;
        throw Error(code, "the management endpoints cannot start.", std::move(faults));
    }
    const std::vector<std::string>& included = settings_.exposure.include;
    for (const std::string& one : included)
        if (one != "health") not_in_the_slice("the endpoint " + one);
    if (included.empty()) not_in_the_slice("an application without the endpoint health");

    std::string left_out;
    for (const auto& one : checks_)
        if (!one->counts_for_readiness) left_out += (left_out.empty() ? "" : ", ") + one->name;
    if (!left_out.empty()) log_.info("readiness does not follow {checks}", left_out);
}

// ---- One check.

Task<health_board::answer> health_board::ask(watched& of) {
    std::shared_ptr<flight> run;
    const clock::time_point now = clock::now();
    bool begins = false;
    {
        const std::lock_guard lock(of.mutex);
        if (of.on_its_way) run = of.on_its_way;
        else if (of.last && now - of.last_at < settings_.checks.cache) co_return *of.last;
        else {
            run = of.on_its_way = std::make_shared<flight>();
            run->began = now;
            begins = true;
        }
    }
    if (begins && !work_.start(fly(of, run))) throw Cancelled{}; // The application stops.
    const clock::duration left = run->began + settings_.checks.timeout - now;
    if (left > clock::duration::zero() && co_await first(run->ended.wait(), sleep_for(left)) == 0) co_return run->result;
    co_return answer{Health::down(), "timeout"};
}

Task<> health_board::fly(watched& of, std::shared_ptr<flight> run) {
    answer got;
    bool ran = false, is_new = true;
    std::string said;
    std::exception_ptr cut_off;
    try {
        got.health = co_await with(Context::current().with_name("health check " + of.name), with_timeout(settings_.checks.timeout, [](HealthCheck& check, bool& began) -> Task<Health> {
                                       co_await never_queue{};
                                       co_return co_await plain_handler([&check, &began] {
                                           began = true;
                                           return check.check();
                                       });
                                   }(*of.check, ran)));
    } catch (const Cancelled&) { cut_off = std::current_exception(); } catch (const DeadlineExceeded&) {
        got.error = "timeout";
    } catch (const Error& failed) {
        got.error = !ran && failed.code() == codes::pool_full ? "no_thread" : std::string(failed.code().text());
        said = failed.what();
    } catch (const std::exception& failed) {
        got.error = "exception";
        said = failed.what();
    } catch (...) { got.error = "exception"; }
    if (cut_off) got.error = "timeout"; // A stop. Whoever still waits is cut off as well.
    if (!ran && got.error == "no_thread") {
        const std::lock_guard lock(of.mutex);
        is_new = false;
        if (of.last && clock::now() - of.last_at < settings_.checks.max_age) got = *of.last;
    }
    land(of, *run, std::move(got), is_new && !cut_off, said);
    if (cut_off) std::rethrow_exception(cut_off);
}

void health_board::land(watched& of, flight& run, answer got, bool is_new, const std::string& said) noexcept {
    bool turned = false;
    {
        const std::lock_guard lock(of.mutex);
        const bool is_up = got.health.status() == Status::up;
        turned = of.was_up && !is_up;
        of.was_up = is_up;
        if (is_new) {
            of.last = got;
            of.last_at = clock::now();
        }
        run.result = std::move(got);
        of.on_its_way = nullptr;
    }
    run.ended.complete();
    if (turned) log_.warn("a health check turned from UP {check} {status} {error} {said}", of.name, text_of(run.result.health.status()), run.result.error, said);
}

// ---- The answers.

health_board::answer health_board::live() const { return {state_.liveness() == Liveness::correct ? Health::up() : Health::down(), {}}; }
health_board::answer health_board::ready() const { return {state_.readiness() == Readiness::accepting_traffic ? Health::up() : Health::out_of_service(), {}}; }

Task<std::vector<health_board::part>> health_board::ask_all(bool only_readiness) {
    std::vector<Task<answer>> asked;
    std::vector<part> parts;
    for (const auto& one : checks_) {
        if (only_readiness && !one->counts_for_readiness) continue;
        asked.push_back(ask(*one));
        parts.push_back({one->name, {}});
    }
    if (asked.empty()) co_return parts;
    std::vector<answer> got = co_await jumper::all(std::move(asked));
    for (std::size_t at = 0; at < got.size(); ++at) parts[at].is = std::move(got[at]);
    co_return parts;
}

Response health_board::whole(std::vector<part> parts, bool with_groups) const {
    Status worst = Status::unknown;
    for (const part& one : parts) worst = std::min(worst, one.is.health.status());
    std::string body = std::string("{\"status\":\"") + text_of(worst) + '"';
    if (settings_.health.show_details == "always") {
        std::sort(parts.begin(), parts.end(), [](const part& one, const part& other) { return one.name < other.name; });
        body += ",\"components\":{";
        for (const part& one : parts) body += (&one == parts.data() ? "" : ",") + to_json(one.name) + ":{" + members_of(one.is.health, one.is.error) + '}';
        body += '}';
    }
    if (with_groups) body += R"(,"groups":["liveness","readiness"])";
    return json_answer(worst, body + '}');
}

Task<Response> health_board::all() {
    std::vector<part> parts = co_await ask_all(false);
    parts.push_back({"livenessState", live()});
    parts.push_back({"readinessState", ready()});
    co_return whole(std::move(parts), true);
}
Task<Response> health_board::liveness() {
    const Status is = live().health.status();
    co_return json_answer(is, std::string("{\"status\":\"") + text_of(is) + "\"}");
}
Task<Response> health_board::readiness() {
    std::vector<part> parts = co_await ask_all(true);
    parts.push_back({"readinessState", ready()}); // After the wait: a stop may have begun meanwhile.
    co_return whole(std::move(parts), false);
}
Task<Response> health_board::one(std::string name) {
    const auto found = std::find_if(checks_.begin(), checks_.end(), [&name](const auto& check) { return check->name == name; });
    if (settings_.health.show_details != "always" || found == checks_.end()) throw Problem{404};
    const answer got = co_await ask(**found);
    co_return json_answer(got.health.status(), '{' + members_of(got.health, got.error) + '}');
}

void ops_parts(StarterRegistry& starter) {
    starter.settings<exposure_settings>("management.endpoints.web.exposure");
    starter.settings<health_settings>("management.endpoint.health");
    starter.settings<check_settings>("jumper.health");
    starter.settings<other_port>("management.server");
    starter.settings<database_check_settings>("management.health.db");
    starter.check(deps<exposure_settings, health_settings, other_port>{},
                  [](const exposure_settings& exposure, const health_settings& health, const other_port& other) { return management_faults(exposure, health, other); });
    starter.add<every_health_setting>(deps<exposure_settings, health_settings, check_settings, other_port>{},
                                      [](const exposure_settings& exposure, const health_settings& health, const check_settings& checks, const other_port& other) {
                                          return every_health_setting{exposure, health, checks, other};
                                      });
    starter.add<health_board>(deps<every_health_setting, All<HealthCheck>, collected_objects, Availability, EventLoops, Logs>{}).on_start(&health_board::start).on_stop(&health_board::stop);
    routes(starter, [](Routes<health_board>& r) {
        r.route<"GET /actuator/health">(&health_board::all);
        r.route<"GET /actuator/health/liveness">(&health_board::liveness);
        r.route<"GET /actuator/health/readiness">(&health_board::readiness);
        r.route<"GET /actuator/health/{check}">(&health_board::one);
    });
}

} // namespace jumper::detail
