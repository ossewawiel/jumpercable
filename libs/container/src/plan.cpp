// From the list to an order: which components there are, what each one gets, and in which order they are built and
// started. Every fault is found in one run, before anything is built (CTR-02 to CTR-05).
#include "rows.hpp"

#include "base/src/fields.hpp"

#include <algorithm>
#include <map>
#include <set>
#include <tuple>

namespace jumper::detail {
namespace {

class planner {
public:
    planner(const rows& list, const std::vector<type_id>& built_in, const std::function<bool(const condition_row&)>& holds)
        : list_(list), built_in_(built_in), holds_(holds) {}

    plan make() {
        choose();
        out_.needs.resize(list_.items.size());
        for (std::size_t row = 0; row < list_.items.size(); ++row)
            if (out_.used[row]) resolve(row);
        for (std::size_t number = 0; number < list_.checks.size(); ++number) plan_check(number);
        // By the names, so the order of the list in `main` never changes a report.
        std::stable_sort(out_.checks.begin(), out_.checks.end(), [this](const plan::check& one, const plan::check& other) { return starter_of(one).name < starter_of(other).name; });
        order();
        return std::move(out_);
    }

private:
    using details = std::vector<Fault::Detail>;
    void add(Code code, std::string reason, std::string fix, std::string where, details facts) {
        out_.faults.push_back({code, std::move(reason), std::move(fix), std::move(where), std::move(facts)});
    }

    bool all_hold(const std::vector<condition_row>& conditions) {
        return std::all_of(conditions.begin(), conditions.end(), [this](const condition_row& one) {
            return one.asks == condition_row::asks_kind::starter ? starter_is_on(one.text) : holds_(one);
        });
    }
    bool starter_is_on(std::string_view name) {
        for (std::size_t at = 0; at < list_.starters.size(); ++at)
            if (list_.starters[at].name == name) return starter_is_on(at);
        return false;
    }
    bool starter_is_on(std::size_t at) {
        if (const auto known = starters_.find(at); known != starters_.end()) return known->second;
        if (!asked_.insert(at).second) { // Its own answer is still being worked out.
            const rows::starter& starter = list_.starters[at];
            add(codes::condition_cycle, "the conditions of the starter " + starter.name + " wait for each other in a circle.", {}, place_of(starter.at),
                {{"starter", starter.name, place_of(starter.at)}});
            return false;
        }
        const bool on = all_hold(list_.starters[at].conditions);
        starters_[at] = on;
        return on;
    }
    void choose() {
        for (const rows::item& item : list_.items) {
            if (item.image != &image_mark)
                add(codes::shared_library, name_of(item) + " is listed in a shared library.", "link its module statically.", place_of(item.at), {{"component", name_of(item), place_of(item.at)}});
            out_.used.push_back((item.starter == no_starter || starter_is_on(item.starter)) && all_hold(item.conditions));
        }
    }

    // Every way in which the row gives the type. A null cast: as it is.
    static std::optional<void* (*)(void*) noexcept> gives(const rows::item& item, type_id type) {
        if (item.self == type) return nullptr;
        for (const auto& [given, cast] : item.gives)
            if (given == type) return cast;
        return std::nullopt;
    }

    const rows::starter& starter_of(const plan::check& one) const { return list_.starters[list_.checks[one.number].starter]; }
    void plan_check(std::size_t number) {
        const rows::check& one = list_.checks[number];
        const std::string by = "the starter " + list_.starters[one.starter].name, where = place_of(one.row.at);
        if (one.row.image != &image_mark) add(codes::shared_library, "a check of " + by + " is listed in a shared library.", "link the starter statically.", where, {{"component", by, where}});
        if (!starter_is_on(one.starter) || !all_hold(one.conditions)) return;
        plan::check made{number, {}};
        for (std::size_t at = 0; at < one.row.count; ++at) {
            const need_row& need = one.row.settings[at];
            plan::source source;
            for (std::size_t other = 0; other < list_.items.size(); ++other) // A component of the type is no help: nothing is built yet.
                if (out_.used[other] && list_.items[other].settings && list_.items[other].self == need.type && (need.tag == nullptr || list_.items[other].tag == need.tag))
                    source.from.emplace_back(other, nullptr);
            check(by, where, need, source);
            if (source.from.size() == 1) made.settings.push_back(source.from.front().first);
        }
        if (made.settings.size() == one.row.count) out_.checks.push_back(std::move(made));
    }

    void resolve(std::size_t row) {
        const rows::item& item = list_.items[row];
        for (std::size_t at = 0; at < item.need_count; ++at) {
            const need_row& need = item.needs[at];
            plan::source source;
            source.all = need.all;
            source.built_in = !need.all && std::find(built_in_.begin(), built_in_.end(), need.type) != built_in_.end();
            if (!source.built_in) {
                for (std::size_t other = 0; other < list_.items.size(); ++other) {
                    if (!out_.used[other] || (need.tag != nullptr && list_.items[other].tag != need.tag)) continue;
                    if (const auto cast = gives(list_.items[other], need.type)) source.from.emplace_back(other, *cast);
                }
                if (!need.all) check(name_of(item), place_of(item.at), need, source);
                if (source.from.size() == 1 && !need.all && list_.items[source.from.front().first].settings && !need.listed) {
                    const std::string type(need.type->name), where = place_of(item.at);
                    add(codes::two_field_lists, "the line " + where + " adds " + name_of(item) + " and did not see the field list of " + type + ".",
                        "include the header with the field list of " + type + " there.", where, {{"type", type, {}}, {"seen_at", where, where}});
                }
            }
            out_.needs[row].push_back(std::move(source));
        }
    }
    void check(const std::string& by, const std::string& where, const need_row& need, const plan::source& source) {
        if (source.from.size() == 1) return;
        const std::string wanted = std::string(need.type->name) + (need.tag != nullptr ? " with the tag " + std::string(need.tag->name) : std::string{});
        details facts = {{"wanted", wanted, {}}, {"wanted_by", by, where}};
        if (source.from.empty()) {
            std::string fix = "add a component that gives a " + wanted + ", or list the starter that has one.";
            for (std::size_t other = 0; other < list_.items.size(); ++other) {
                if (out_.used[other] || !gives(list_.items[other], need.type)) continue;
                facts.push_back({"related", name_of(list_.items[other]), place_of(list_.items[other].at)});
                fix = "a condition keeps " + name_of(list_.items[other]) + " away, which would give it: " + place_of(list_.items[other].at) + ".";
            }
            add(codes::missing_component, by + " needs a " + wanted + ", and nothing gives one.", std::move(fix), where, std::move(facts));
        } else {
            for (const auto& [other, cast] : source.from) facts.push_back({"candidate", name_of(list_.items[other]), place_of(list_.items[other].at)});
            add(codes::two_candidates, by + " needs one " + wanted + ", and " + std::to_string(source.from.size()) + " components give one.",
                "give each a tag with .tag<...>(), and ask for jumper::tagged<Tag, " + wanted + ">.", where, std::move(facts));
        }
    }

    // By the needs, and then by class name, tag and place, so the order is the same in every run.
    void order() {
        using key = std::tuple<std::string_view, std::string_view, std::string_view, std::uint_least32_t, std::size_t>;
        const auto key_of = [this](std::size_t row) {
            const rows::item& item = list_.items[row];
            return key{item.self->name, item.tag != nullptr ? item.tag->name : std::string_view{}, item.at.file_name(), item.at.line(), row};
        };
        std::vector<std::size_t> waits_for(list_.items.size());
        std::vector<std::vector<std::size_t>> wakes(list_.items.size());
        std::set<key> ready;
        std::size_t wanted = 0;
        for (std::size_t row = 0; row < list_.items.size(); ++row) {
            if (!out_.used[row]) continue;
            ++wanted;
            for (const plan::source& source : out_.needs[row])
                for (const auto& [other, cast] : source.from) wakes[other].push_back(row), ++waits_for[row];
            if (waits_for[row] == 0) ready.insert(key_of(row));
        }
        while (!ready.empty()) {
            const std::size_t row = std::get<4>(ready.extract(ready.begin()).value());
            out_.build_order.push_back(row);
            for (const std::size_t next : wakes[row])
                if (--waits_for[next] == 0) ready.insert(key_of(next));
        }
        if (out_.build_order.size() != wanted) find_cycle(waits_for);
        // A need is stronger than a phase: nothing starts before what it needs.
        std::vector<Phase> phase(list_.items.size());
        for (const std::size_t row : out_.build_order) {
            phase[row] = list_.items[row].phase;
            for (const plan::source& source : out_.needs[row])
                for (const auto& [other, cast] : source.from) phase[row] = std::max(phase[row], phase[other]);
        }
        out_.start_order = out_.build_order;
        std::stable_sort(out_.start_order.begin(), out_.start_order.end(), [&](std::size_t one, std::size_t other) { return phase[one] < phase[other]; });
    }

    void find_cycle(const std::vector<std::size_t>& waits_for) {
        std::size_t row = 0;
        while (!out_.used[row] || waits_for[row] == 0) ++row;
        std::vector<std::size_t> path;
        while (std::find(path.begin(), path.end(), row) == path.end()) { // Every row that waits needs another one that waits.
            path.push_back(row);
            const auto next = [&] {
                for (const plan::source& source : out_.needs[row])
                    for (const auto& [other, cast] : source.from)
                        if (waits_for[other] != 0) return other;
                return row;
            };
            row = next();
        }
        path.erase(path.begin(), std::find(path.begin(), path.end(), row));
        std::string way;
        details facts;
        for (const std::size_t one : path) {
            const rows::item& item = list_.items[one];
            way += name_of(item) + " needs ";
            facts.push_back({"component", name_of(item), place_of(item.at)});
        }
        add(codes::dependency_cycle, "components need each other in a circle: " + way + name_of(list_.items[path.front()]) + ".",
            "take one of the needs out of a constructor.", place_of(list_.items[path.front()].at), std::move(facts));
    }

    const rows& list_;
    const std::vector<type_id>& built_in_;
    const std::function<bool(const condition_row&)>& holds_;
    plan out_;
    std::map<std::size_t, bool> starters_;
    std::set<std::size_t> asked_;
};

} // namespace

plan make_plan(const rows& list, const std::vector<type_id>& built_in, const std::function<bool(const condition_row&)>& holds) {
    return planner(list, built_in, holds).make();
}

} // namespace jumper::detail
