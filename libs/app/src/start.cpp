#include "application_state.hpp"

#include "base/src/fields.hpp"
#include "base/src/text.hpp"
#include "config/src/settings.hpp"

#include <algorithm>
#include <set>

namespace jumper {
namespace detail {
namespace {

std::string said(const std::exception_ptr& failure) {
    try {
        std::rethrow_exception(failure);
    } catch (const std::exception& known) { return known.what(); } catch (...) {
        return "something that is no std::exception";
    }
}
// A failure of one component, and behind it the faults that it carried itself.
void add_failure(std::vector<Fault>& to, Code code, const rows::item& item, const std::string& what) {
    const std::exception_ptr failure = std::current_exception();
    const std::string words = said(failure), name = name_of(item), where = place_of(item.at);
    to.push_back({code, what + " " + name + " failed: " + words, {}, where, {{"component", name, where}, {"said", words, {}}}});
    try {
        std::rethrow_exception(failure);
    } catch (const Error& known) { to.insert(to.end(), known.faults().begin(), known.faults().end()); } catch (...) {
        static_cast<void>(0); // Its text is in the fault already.
    }
}
[[noreturn]] void refuse(std::vector<Fault> faults) { throw StartupFailed(codes::startup_failed, "the application did not start.", std::move(faults)); }

const std::vector<type_id>& types_built_in() {
    static const std::vector<type_id> all = {&identity<Logger>,       &identity<Logs>,  &identity<Config>,           &identity<Events>,
                                             &identity<Availability>, &identity<Clock>, &identity<collected_objects>};
    return all;
}

} // namespace

void* application_state::built_in(type_id type, const rows::item& wanted_by) {
    if (type == &identity<Logger>) return &logs.logger(logger_name(wanted_by.self->name));
    if (type == &identity<Logs>) return &logs_component;
    if (type == &identity<Config>) return &config;
    if (type == &identity<Events>) return &events;
    if (type == &identity<Availability>) return &availability;
    if (type == &identity<Clock>) return &clock_component;
    if (type == &identity<collected_objects>) return &collected;
    return nullptr;
}

bool application_state::holds(const condition_row& condition) const {
    bool out = false;
    if (condition.asks == condition_row::asks_kind::profile) {
        out = std::ranges::contains(config.state().profiles, std::string_view(condition.text));
    } else {
        const setting* const found = config.state().find(plain_key(condition.text));
        if (found == nullptr) out = condition.unset_too;
        else if (condition.value != nullptr) out = same_but_for_case(found->value, condition.value);
        else out = read_bool(found->value) != false;
    }
    return out != condition.negated;
}

void application_state::wire() {
    wired = {};
    collected = {};
    std::vector<Fault> before;
    std::set<Module> modules;
    std::set<std::string_view> names;
    for (const listed& one : list) {
        if (one.module != nullptr ? !modules.insert(one.module).second : !names.insert(one.name).second) {
            const std::string name = one.module != nullptr ? "a module" : "the starter " + std::string(one.name);
            before.push_back({codes::listed_twice, name + " is in the list twice.", "list it once.", one.module != nullptr ? std::string{} : place_of(one.at), {}});
            continue;
        }
        if (one.module != nullptr) {
            Registry registry(wired);
            one.module(registry);
        } else {
            wired.starters.push_back({one.name, one.at, {}});
            StarterRegistry registry(wired, wired.starters.size() - 1);
            one.parts(registry);
        }
    }
    order = make_plan(wired, types_built_in(), [this](const condition_row& one) { return holds(one); });
    std::vector<Fault>& faults = order.faults;
    faults.insert(faults.begin(), before.begin(), before.end());

    // The settings: bound here, so that a check sees every fault in them, and a start has them before it builds anything.
    const config_state& values = config.state();
    known_keys known;
    stopping = {};
    bind_fields(values, shape_of<stop_settings>(), &stopping, "jumper.stop", faults);
    known.add(shape_of<stop_settings>(), "jumper.stop");
    known.add("jumper.profiles.active");
    objects.assign(wired.items.size(), nullptr);
    std::vector<bool> sound(wired.items.size(), false); // The settings that were bound without a fault.
    for (std::size_t row = 0; row < wired.items.size(); ++row) {
        const rows::item& item = wired.items[row];
        for (const condition_row& condition : item.conditions)
            if (condition.asks == condition_row::asks_kind::property) known.add(condition.text);
        if (!item.settings) continue;
        known.add(*item.settings->fields, item.settings->prefix); // Also when a condition switched it off.
        if (!order.used[row]) continue;
        if (!same_list(*item.settings->fields, item.settings->mark)) {
            const std::string type = name_of(item), where = place_of(item.at);
            faults.push_back({codes::two_field_lists, "two files of the program do not agree about the field list of " + type + ".",
                              "include the header with the field list of " + type + " in every file that uses the struct.", where,
                              {{"type", type, {}}, {"seen_at", where, where}}});
            continue;
        }
        objects[row] = item.make_settings();
        const std::size_t so_far = faults.size();
        bind_fields(values, *item.settings->fields, objects[row], item.settings->prefix, faults);
        sound[row] = faults.size() == so_far;
    }
    for (const rows::starter& starter : wired.starters)
        for (const condition_row& condition : starter.conditions)
            if (condition.asks == condition_row::asks_kind::property) known.add(condition.text);
    for (const rows::check& check : wired.checks)
        for (const condition_row& condition : check.conditions)
            if (condition.asks == condition_row::asks_kind::property) known.add(condition.text);
    const std::size_t known_so_far = faults.size();
    known.find_unknown(values, faults);
    for (std::size_t at = known_so_far; at < faults.size(); ++at) // Such a key is a fault of every struct above it.
        for (std::size_t row = 0; row < sound.size(); ++row)
            if (sound[row] && is_under(plain_key(faults[at].detail("key")->value), plain_key(wired.items[row].settings->prefix))) sound[row] = false;
    for (const settings_source& source : values.sources) { // Levels have the names of loggers, and no field list.
        for (const auto& [plain, from] : source.values) {
            if (!plain.starts_with("logging.level.") || read_level(from.value)) continue;
            faults.push_back({codes::unreadable_value, "the setting " + from.key + " is `" + from.value + "`, and that is no level.",
                              "write trace, debug, info, warn, error or off.", from.source,
                              {{"key", from.key, {}}, {"value", from.value, {}}, {"source", from.source, {}}, {"type", "level", {}}}});
        }
    }
    for (const plan::check& check : order.checks) run(check, sound);
}

// A check never reads a struct that is half bound (D-88).
void application_state::run(const plan::check& check, const std::vector<bool>& sound) {
    if (!std::ranges::all_of(check.settings, [&sound](std::size_t row) { return sound[row]; })) return;
    std::vector<const void*> settings;
    for (const std::size_t row : check.settings) settings.push_back(objects[row]);
    const rows::check& one = wired.checks[check.number];
    try {
        const std::vector<Fault> found = one.row.run(settings.data());
        order.faults.insert(order.faults.end(), found.begin(), found.end());
    } catch (...) { // Its text stays out: it could hold a secret.
        const rows::starter& starter = wired.starters[one.starter];
        const std::string where = place_of(one.row.at);
        order.faults.push_back({codes::check_failed, "a check of the starter " + starter.name + " threw an exception.", "repair the check, or ask whoever wrote the starter.", where,
                                {{"starter", starter.name, place_of(starter.at)}, {"check", where, where}}});
    }
}

void application_state::build(std::size_t row) {
    const rows::item& item = wired.items[row];
    if (!item.settings) {
        std::vector<void*> found;
        for (std::size_t at = 0; at < item.need_count; ++at) {
            const plan::source& source = order.needs[row][at];
            if (source.built_in) {
                found.push_back(built_in(item.needs[at].type, item));
                continue;
            }
            std::vector<void*> given;
            for (const auto& [other, cast] : source.from) given.push_back(cast != nullptr ? cast(objects[other]) : objects[other]);
            if (!source.all) {
                found.push_back(given.front());
                continue;
            }
            // In the order in which the components were built.
            std::vector<std::size_t> places(given.size());
            for (std::size_t one = 0; one < places.size(); ++one) places[one] = one;
            std::ranges::sort(places, {}, [&](std::size_t one) { return std::ranges::find(order.build_order, source.from[one].first) - order.build_order.begin(); });
            auto kept = std::make_unique<std::vector<void*>>();
            for (const std::size_t one : places) kept->push_back(given[one]);
            lists[row].push_back({kept->data(), kept->size()});
            found.push_back(&lists[row].back());
            list_items.push_back(std::move(kept));
        }
        objects[row] = item.make(found.data());
        if (objects[row] == nullptr) throw std::runtime_error("the function that makes it returned no object");
        if (item.collected_in != nullptr)
            if (jumper_collected* const one = item.collected_in(objects[row])) collected.all.emplace_back(one, name_of(item));
    }
    const std::lock_guard lock(listening);
    for (const auto& [event, call] : item.listeners) listeners.push_back({event, row, call});
}

} // namespace detail

void Application::start() {
    using life = detail::application_state::life;
    detail::application_state& all = *state_;
    const auto began = std::chrono::steady_clock::now();
    {
        const std::lock_guard lock(all.mutex);
        if (all.phase == life::incomplete) throw Error(*all.outcome);
        if (all.phase != life::idle) throw Error(codes::already_running, "start() was called on an application that already runs.");
        all.phase = life::starting;
        all.acting = std::this_thread::get_id();
    }
    std::vector<Fault> faults;
    try {
        all.wire();
        faults = std::move(all.order.faults);
    } catch (const std::exception& failure) { faults.push_back({codes::startup_failed, failure.what(), {}, {}, {}}); }
    all.liveness = Liveness::correct;
    all.started.assign(all.wired.items.size(), false);
    all.lists.assign(all.wired.items.size(), {});
    for (std::size_t row = 0; row < all.lists.size(); ++row) all.lists[row].reserve(all.wired.items[row].need_count); // They never move.
    {
        const std::lock_guard lock(all.listening);
        all.delivers = true;
    }
    if (faults.empty()) {
        for (const std::size_t row : all.order.build_order) {
            try {
                all.build(row);
            } catch (...) {
                detail::add_failure(faults, codes::constructor_failed, all.wired.items[row], "the constructor of");
                break;
            }
        }
    }
    if (faults.empty()) {
        for (const std::size_t row : all.order.start_order) {
            try {
                for (const detail::kept_call& step : all.wired.items[row].starts) step.run(all.objects[row], step.bytes, nullptr);
                all.started[row] = true;
            } catch (...) {
                detail::add_failure(faults, codes::start_function_failed, all.wired.items[row], "a start function of");
                break;
            }
        }
    }
    if (faults.empty()) {
        all.readiness = Readiness::accepting_traffic;
        try {
            all.publish(ReadinessChanged{Readiness::accepting_traffic});
        } catch (...) { faults.push_back({codes::start_function_failed, "a listener of ReadinessChanged failed: " + detail::said(std::current_exception()), {}, {}, {}}); }
    }
    if (faults.empty()) {
        all.set_life(life::running);
        all.log.info("started in {took}", std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began));
        return;
    }
    all.readiness = Readiness::refusing_traffic;
    std::vector<Fault> stuck = all.take_down(true);
    if (stuck.empty()) {
        all.set_life(life::idle);
    } else {
        faults.insert(faults.end(), stuck.begin(), stuck.end());
        all.set_life(life::incomplete, detail::incomplete_stop(std::move(stuck)));
    }
    detail::refuse(std::move(faults));
}

} // namespace jumper
