// Pass one: runs every module and every starter, which only write rows.
#include "decide.hpp"
#include <algorithm>
#include <cstdio>
#include <print>

namespace jumper {

std::size_t detail::Writer::row(type_id self, const type_id* needs, std::size_t count, std::source_location at) {
    Unit u;
    u.name = name_of(self);
    u.starter = starter_;
    u.gives = {self};
    u.needs = {needs, needs + count};
    u.at = at;
    list_->units.push_back(std::move(u));
    return list_->units.size() - 1;
}
void detail::Writer::gives(std::size_t row, type_id what) {
    auto& all = list_->units[row].gives;
    if (!std::ranges::contains(all, what)) all.push_back(what);
}
void detail::Writer::when(std::size_t row, const Condition& c) {
    list_->units[row == whole_starter ? starter_ : row].conditions.push_back(
        {c.asks, c.text ? c.text : "", c.value ? c.value : "", c.value == nullptr, c.unset_too, c.type});
}
void detail::Writer::order(const char* first, const char* second) {
    const auto& mine = list_->units[starter_].name;
    list_->orders.push_back({first ? first : mine, second ? second : mine});
}

namespace {
detail::List collect(const std::vector<Listed>& listed) {
    detail::List list;
    for (const Listed& l : listed) {
        if (l.module) {
            Registry app(list);
            l.module(app);
            continue;
        }
        Unit u;
        u.name = l.name;
        u.is_starter = true;
        u.at = l.at;
        u.describe = l.describe;
        list.units.push_back(std::move(u));
        Parts parts(list, list.units.size() - 1);
        l.describe(parts);
    }
    return list;
}
}  // namespace

Application::Application(const std::vector<Listed>& list, Properties properties) : decision_(new Decision(decide(collect(list), std::move(properties)))) {}
Application::~Application() = default;
std::string Application::conditions() const { return as_json(*decision_); }
std::string Application::faults() const { return as_text(*decision_); }

int run_list(int argc, char** argv, const std::vector<Listed>& list) try {
    std::string_view command;
    Properties properties;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (!arg.starts_with("--")) { command = arg; continue; }
        const auto equals = std::min(arg.find('='), arg.size());
        properties[std::string(arg.substr(2, equals - 2))] = arg.substr(std::min(equals + 1, arg.size()));
    }
    const Application app(list, std::move(properties));
    if (command == "conditions") std::print("{}", app.conditions());
    else std::print(stderr, "{}", app.faults());
    return app.faults().empty() ? 0 : 1;  // The trial builds no component. Trial 2 did that.
} catch (const std::exception& e) {
    std::println(stderr, "{}", e.what());
    return 1;
}

}  // namespace jumper
