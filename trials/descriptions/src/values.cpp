#include "common.hpp"

#include <array>
#include <charconv>
#include <concepts>
#include <limits>

namespace jumper::detail {
namespace {

struct unit { std::string_view name; std::int64_t nanoseconds; };
constexpr std::array units{unit{"ns", 1}, unit{"us", 1'000}, unit{"ms", 1'000'000}, unit{"s", 1'000'000'000}, unit{"m", 60'000'000'000},
                           unit{"h", 3'600'000'000'000}, unit{"d", 86'400'000'000'000}};

template <class T> bool parse_number(T& out, std::string_view text) {
    if (text.starts_with('+')) text.remove_prefix(1);
    T value{};
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size()) return false;
    out = value;
    return true;
}

bool parse_duration(const shape& type, void* p, std::string_view text) {
    std::int64_t count = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), count);
    const std::string_view name = text.substr(static_cast<std::size_t>(end - text.data()));
    if (error != std::errc{}) return false;
    for (const unit& u : units) {
        if (u.name != (name.empty() ? "ms" : name)) continue;  // Without a unit, Spring reads milliseconds.
        constexpr auto most = std::numeric_limits<std::int64_t>::max();
        if (count > most / u.nanoseconds || count < -(most / u.nanoseconds)) return false;
        return type.set_nanoseconds(p, count * u.nanoseconds);
    }
    return false;
}

std::string print_duration(std::int64_t nanoseconds) {
    for (auto u = units.rbegin(); u != units.rend(); ++u)
        if (nanoseconds % u->nanoseconds == 0) return std::to_string(nanoseconds / u->nanoseconds) + std::string(u->name);
    return {};
}

}  // namespace

bool parse_text(const shape& type, void* p, std::string_view text) {
    if (is_number(type.what)) return with_number(type.what, p, [&](auto& number) { return parse_number(number, text); });
    switch (type.what) {
        case kind::boolean:
            if (text != "true" && text != "false" && text != "t" && text != "f") return false;
            *static_cast<bool*>(p) = text.front() == 't';
            return true;
        case kind::text: *static_cast<std::string*>(p) = text; return true;
        case kind::duration: return parse_duration(type, p, text);
        default: return false;
    }
}

std::string print_text(const shape& type, const void* p) {
    if (is_number(type.what))
        return with_number(type.what, const_cast<void*>(p), [](const auto& number) {
            std::array<char, 64> buffer{};
            return std::string(buffer.data(), std::to_chars(buffer.data(), buffer.data() + buffer.size(), number).ptr);
        });
    switch (type.what) {
        case kind::boolean: return *static_cast<const bool*>(p) ? "true" : "false";
        case kind::text: return *static_cast<const std::string*>(p);
        case kind::duration: return print_duration(type.get_nanoseconds(p));
        default: return {};
    }
}

std::string broken_rule(const member& field, const void* p) {
    for (const rule& r : field.rules) {
        const bool low = r.check == rule::what::min || r.check == rule::what::min_time;
        const std::string words = low ? "at least " : "at most ";
        if (r.check == rule::what::not_empty) {
            const bool empty = field.type->what == kind::text ? static_cast<const std::string*>(p)->empty() : field.type->size(p) == 0;
            if (empty) return "not empty";
        } else if (field.type->what == kind::duration) {
            const std::int64_t value = field.type->get_nanoseconds(p);
            if (low ? value < r.bound : value > r.bound) return words + print_duration(r.bound);
        } else {
            const bool wrong = with_number(field.type->what, const_cast<void*>(p), [&](const auto& number) {
                if constexpr (std::integral<std::remove_cvref_t<decltype(number)>>)
                    return low ? std::cmp_less(number, r.bound) : std::cmp_greater(number, r.bound);
                else  // Written so that "not a number" breaks both.
                    return low ? !(static_cast<double>(number) >= static_cast<double>(r.bound)) : !(static_cast<double>(number) <= static_cast<double>(r.bound));
            });
            if (wrong) return words + std::to_string(r.bound);
        }
    }
    return {};
}

std::string words(const place* p, spelling spell) {
    if (!p) return {};
    std::string before = words(p->above, spell);
    if (p->name.empty()) return before + "[" + std::to_string(p->index) + "]";
    return before + (before.empty() ? "" : ".") + (p->above || spell == camel ? spell(p->name) : std::string(p->name));  // A prefix stays as it is.
}

namespace {
void check_inside(const shape& type, const void* p, const place* here, spelling spell, std::string_view source, bool hidden, std::vector<fault>& faults) {
    void* value = const_cast<void*>(p);
    if (type.what == kind::object) check_rules(type, p, here, spell, source, hidden, faults);
    if (type.what == kind::optional && type.size(p) == 1) check_inside(*type.inner, type.at(value, 0), here, spell, source, hidden, faults);
    if (type.what == kind::list && (type.inner->what == kind::object || type.inner->what == kind::list || type.inner->what == kind::optional))
        for (std::size_t i = 0, size = type.size(p); i < size; ++i) {
            const place item{here, {}, i};
            check_inside(*type.inner, type.at(value, i), &item, spell, source, hidden, faults);
        }
}
}  // namespace

void check_rules(const shape& type, const void* object, const place* here, spelling spell, std::string_view source, bool hidden, std::vector<fault>& faults) {
    for (const member& field : type.members) {
        const void* p = field.in(const_cast<void*>(object));
        const place inside{here, field.name};
        const bool secret_here = hidden || field.secret;
        if (!field.rules.empty())
            if (const std::string rule = broken_rule(field, p); !rule.empty())
                faults.push_back({words(&inside, spell), secret_here ? "******" : print_text(*field.type, p), std::string(source), rule});
        check_inside(*field.type, p, &inside, spell, source, secret_here, faults);
    }
}

}  // namespace jumper::detail
