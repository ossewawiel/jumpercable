// What the modules and the starters listed, and the plan that follows from it. For the library's own sources only.
#pragma once

#include <jumper/base/describe.hpp>
#include <jumper/container/container.hpp>

#include <chrono>
#include <functional>
#include <optional>
#include <source_location>
#include <string>
#include <utility>
#include <vector>

namespace jumper::detail {

struct rows {
    struct bound { // A settings struct.
        const shape* fields;
        std::uint64_t mark;
        std::string prefix;
    };
    struct item {
        type_id self{};
        std::source_location at;
        const void* image{};
        std::size_t starter = no_starter;
        const need_row* needs = nullptr;
        std::size_t need_count = 0;
        void* (*make)(void* const* needs) = nullptr;
        void* (*make_settings)() = nullptr;
        void (*destroy)(void* object) noexcept = nullptr;
        collected_finder collected_in = nullptr;
        std::optional<bound> settings;
        std::vector<std::pair<type_id, void* (*)(void*) noexcept>> gives;
        type_id tag = nullptr;
        std::vector<condition_row> conditions;
        Phase phase = Phase::application;
        std::vector<kept_call> starts;
        std::vector<std::pair<kept_call, std::chrono::milliseconds>> stops;
        std::vector<std::pair<type_id, kept_call>> listeners;
    };
    struct starter {
        std::string name;
        std::source_location at;
        std::vector<condition_row> conditions;
    };
    struct check { // Of the settings of a starter: `StarterRegistry::check`.
        std::size_t starter;
        check_row row;
        std::vector<condition_row> conditions;
    };
    std::vector<item> items;
    std::vector<starter> starters;
    std::vector<check> checks;
};
// `writer` gives one number for a component and for a check. A check has this bit, and its place in its own list.
inline constexpr std::size_t is_check = ~(~std::size_t{0} >> 1);

std::string place_of(const std::source_location& at); // `orders.cpp:14`
std::string name_of(const rows::item& item);          // `shop::Orders`

struct plan {
    struct source { // Where one need comes from.
        bool built_in = false;
        bool all = false;
        std::vector<std::pair<std::size_t, void* (*)(void*) noexcept>> from; // The row, and the cast. A null cast: the object itself.
    };
    std::vector<std::vector<source>> needs; // For each row, one for each need.
    std::vector<bool> used;                 // For each row: its conditions hold.
    std::vector<std::size_t> build_order;
    std::vector<std::size_t> start_order;
    struct check { // One whose conditions hold, and whose structs are all there.
        std::size_t number; // In `rows::checks`.
        std::vector<std::size_t> settings; // The rows of the structs that it reads, in its order.
    };
    std::vector<check> checks; // In the order in which they run.
    std::vector<Fault> faults;
};
// `holds` answers a condition about a property or a profile.
plan make_plan(const rows& list, const std::vector<type_id>& built_in, const std::function<bool(const condition_row&)>& holds);

// A component of every application, for the library alone: every built object whose class only works when something
// collects it, such as a jumper::Middleware. The module that collects them looks for one that it did not get (D-61).
struct collected_objects {
    std::vector<std::pair<jumper_collected*, std::string>> all; // With the class in `add<...>`.
};

} // namespace jumper::detail
