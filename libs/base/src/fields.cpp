#include "fields.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

namespace jumper::detail {

namespace {

template <class T> bool put_whole(void* field, whole number) noexcept {
    using wide = std::conditional_t<std::is_signed_v<T>, std::int64_t, std::uint64_t>;
    wide value = 0;
    if constexpr (std::is_signed_v<T>) {
        const auto most = static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
        if (number.size > most + (number.negative ? 1u : 0u)) return false;
        value = number.negative ? static_cast<std::int64_t>(0u - number.size) : static_cast<std::int64_t>(number.size);
    } else {
        if (number.negative && number.size != 0) return false;
        value = number.size;
    }
    if (value < wide{std::numeric_limits<T>::min()} || value > wide{std::numeric_limits<T>::max()}) return false;
    const T fitted = static_cast<T>(value);
    std::memcpy(field, &fitted, sizeof fitted);
    return true;
}
template <class T> whole take_whole(const void* field) noexcept {
    T value;
    std::memcpy(&value, field, sizeof value);
    if constexpr (std::is_signed_v<T>) {
        const auto wide = static_cast<std::int64_t>(value);
        return {wide < 0, wide < 0 ? 0u - static_cast<std::uint64_t>(wide) : static_cast<std::uint64_t>(wide)};
    } else return {false, value};
}

// -1, 0 or 1: how the number stands to the bound.
int against(whole number, std::int64_t bound) noexcept {
    const bool below_zero = number.negative && number.size != 0;
    if (below_zero != (bound < 0)) return below_zero ? -1 : 1;
    const std::uint64_t size = bound < 0 ? 0u - static_cast<std::uint64_t>(bound) : static_cast<std::uint64_t>(bound);
    if (number.size == size) return 0;
    return (number.size < size) != below_zero ? -1 : 1;
}

std::string call(std::string_view name, std::string_view value) { return std::string(name) + "(" + std::string(value) + ")"; }
std::string text_of(std::int64_t number) {
    std::string out;
    append_number(out, number);
    return out;
}
std::string text_of(double number) {
    std::string out;
    append_number(out, number);
    return out;
}

std::size_t size_of(const shape& type, const void* field) {
    switch (type.kind) {
    case field_kind::text: return static_cast<const std::string*>(field)->size();
    case field_kind::bytes: return static_cast<const std::vector<std::byte>*>(field)->size();
    case field_kind::list:
    case field_kind::optional: return type.size(field);
    case field_kind::boolean:
    case field_kind::integer:
    case field_kind::real:
    case field_kind::duration:
    case field_kind::object:
    case field_kind::moment: break;
    }
    return 0;
}

bool holds(const field_rule& rule, const shape& type, const void* field) {
    using kind = field_rule::check_kind;
    const auto number = [&] { return get_whole(type, field); };
    const auto real = [&] { return type.kind == field_kind::real ? get_real(type, field) : 0.0; };
    switch (rule.check) {
    case kind::at_least:
        return type.kind == field_kind::real ? real() >= static_cast<double>(rule.bound) : against(number(), rule.bound) >= 0;
    case kind::at_most:
        return type.kind == field_kind::real ? real() <= static_cast<double>(rule.bound) : against(number(), rule.bound) <= 0;
    case kind::at_least_real: return real() >= rule.real;
    case kind::at_most_real: return real() <= rule.real;
    case kind::at_least_time: return type.get_nanoseconds(field) >= rule.bound;
    case kind::at_most_time: return type.get_nanoseconds(field) <= rule.bound;
    case kind::not_empty: return size_of(type, field) != 0;
    case kind::not_blank: {
        const std::string& text = *static_cast<const std::string*>(field);
        return text.find_first_not_of(" \t\n\v\f\r") != std::string::npos;
    }
    case kind::size_at_least: return size_of(type, field) >= static_cast<std::uint64_t>(rule.bound);
    case kind::size_at_most: return size_of(type, field) <= static_cast<std::uint64_t>(rule.bound);
    }
    return true;
}

// `size(1, 30)` stands in the table as two rules, one after the other.
std::string words_of(const field_rule& rule, const field_rules& all) {
    using kind = field_rule::check_kind;
    switch (rule.check) {
    case kind::at_least: return call("at_least", text_of(rule.bound));
    case kind::at_most: return call("at_most", text_of(rule.bound));
    case kind::at_least_real: return call("at_least", text_of(rule.real));
    case kind::at_most_real: return call("at_most", text_of(rule.real));
    case kind::at_least_time: return call("at_least", duration_text(std::chrono::nanoseconds{rule.bound}));
    case kind::at_most_time: return call("at_most", duration_text(std::chrono::nanoseconds{rule.bound}));
    case kind::not_empty: return "not_empty";
    case kind::not_blank: return "not_blank";
    case kind::size_at_least:
        if (&rule + 1 != all.end()) return call("size", text_of(rule.bound) + ", " + text_of((&rule + 1)->bound));
        break;
    case kind::size_at_most:
        if (&rule != all.begin()) return call("size", text_of((&rule - 1)->bound) + ", " + text_of(rule.bound));
        break;
    }
    return "size";
}

std::uint64_t mark_below(const shape& type, std::vector<const shape*>& path);
// The walk that `marks` in <jumper/base/describe.hpp> does while a file compiles, over the tables that the program has.
std::uint64_t mark_whole(const shape& object, std::vector<const shape*>& path) {
    path.push_back(&object);
    std::uint64_t mark = object.mark;
    for (const member& one : object.members) mark = mixed(mark, mark_below(*one.type, path));
    path.pop_back();
    return mark;
}
std::uint64_t mark_below(const shape& type, std::vector<const shape*>& path) {
    const shape* held = &type;
    while (held->kind == field_kind::list || held->kind == field_kind::optional) held = held->inner;
    if (held->kind != field_kind::object) return 0;
    if (std::find(path.begin(), path.end(), held) != path.end()) return 1;
    return mark_whole(*held, path);
}

} // namespace

bool set_whole(const shape& type, void* field, whole number) noexcept {
    switch (type.width) {
    case 1: return type.is_signed ? put_whole<std::int8_t>(field, number) : put_whole<std::uint8_t>(field, number);
    case 2: return type.is_signed ? put_whole<std::int16_t>(field, number) : put_whole<std::uint16_t>(field, number);
    case 4: return type.is_signed ? put_whole<std::int32_t>(field, number) : put_whole<std::uint32_t>(field, number);
    default: return type.is_signed ? put_whole<std::int64_t>(field, number) : put_whole<std::uint64_t>(field, number);
    }
}
whole get_whole(const shape& type, const void* field) noexcept {
    switch (type.width) {
    case 1: return type.is_signed ? take_whole<std::int8_t>(field) : take_whole<std::uint8_t>(field);
    case 2: return type.is_signed ? take_whole<std::int16_t>(field) : take_whole<std::uint16_t>(field);
    case 4: return type.is_signed ? take_whole<std::int32_t>(field) : take_whole<std::uint32_t>(field);
    default: return type.is_signed ? take_whole<std::int64_t>(field) : take_whole<std::uint64_t>(field);
    }
}
bool set_real(const shape& type, void* field, double number) noexcept {
    if (type.width == sizeof(double)) {
        *static_cast<double*>(field) = number;
        return true;
    }
    if (std::abs(number) > static_cast<double>(std::numeric_limits<float>::max())) return false;
    *static_cast<float*>(field) = static_cast<float>(number);
    return true;
}
double get_real(const shape& type, const void* field) noexcept {
    return type.width == sizeof(double) ? *static_cast<const double*>(field) : double{*static_cast<const float*>(field)};
}

void check_rules(const member& of, const void* field, const std::function<void(std::string rule)>& broken) {
    const shape* type = of.type;
    if (type->kind == field_kind::optional) { // A rule holds for the value when there is one.
        if (type->size(field) == 0) return;
        field = type->at(const_cast<void*>(field), 0);
        type = type->inner;
    }
    std::string said;
    for (const field_rule& rule : of.rules) {
        if (holds(rule, *type, field)) continue;
        std::string words = words_of(rule, of.rules);
        if (words == said) continue; // Both halves of one `size`.
        said = words;
        broken(std::move(words));
    }
}

bool read_value(const shape& type, bool is_byte_count, std::string_view text, void* field) {
    switch (type.kind) {
    case field_kind::boolean: {
        const std::optional<bool> value = read_bool(text);
        if (value) *static_cast<bool*>(field) = *value;
        return value.has_value();
    }
    case field_kind::integer: {
        const std::optional<whole> value = is_byte_count ? read_byte_count(text) : read_whole(text);
        return value && set_whole(type, field, *value);
    }
    case field_kind::real: {
        const std::optional<double> value = read_real(text);
        return value && set_real(type, field, *value);
    }
    case field_kind::text: *static_cast<std::string*>(field) = text; return true;
    case field_kind::duration: {
        const std::optional<std::chrono::nanoseconds> value = read_duration(text);
        return value && type.set_nanoseconds(field, value->count());
    }
    case field_kind::moment: not_in_the_slice("a moment in time as a text");
    case field_kind::bytes: not_in_the_slice("bytes as a text");
    case field_kind::object:
    case field_kind::list:
    case field_kind::optional: break;
    }
    return false;
}

std::string_view kind_name(field_kind kind) noexcept {
    switch (kind) {
    case field_kind::boolean: return "bool";
    case field_kind::integer: return "whole_number";
    case field_kind::real: return "number";
    case field_kind::text: return "text";
    case field_kind::duration: return "duration";
    case field_kind::object: return "object";
    case field_kind::list: return "list";
    case field_kind::optional: return "optional";
    case field_kind::moment: return "date_time";
    case field_kind::bytes: return "base64";
    }
    return "";
}

bool same_list(const shape& fields, std::uint64_t seen) noexcept {
    std::vector<const shape*> path;
    return mark_below(fields, path) == seen;
}
void check_mark(const shape& fields, list_mark seen, std::string_view type_name) {
    // The walk over a list costs more than the check is worth for each request. So each thread remembers what agreed.
    struct agreed {
        const shape* fields = nullptr;
        std::uint64_t mark = 0;
    };
    thread_local agreed known[64];
    agreed& last = known[reinterpret_cast<std::uintptr_t>(&fields) / alignof(shape) % 64];
    if (last.fields == &fields && last.mark == seen.value) return;
    if (same_list(fields, seen.value)) {
        last = {&fields, seen.value};
        return;
    }
    const std::string name(type_name);
    Fault fault{codes::two_field_lists, "two files of the program do not agree about the field list of " + name + ".",
                "include the header with the field list of " + name + " in every file that uses the struct.", {}, {}};
    fault.details.push_back({"type", name, {}});
    throw Error(codes::two_field_lists, fault.reason, {std::move(fault)});
}

void not_in_the_slice(std::string_view what) {
    static constexpr Code code{"JUMPER-SLICE-0001"};
    throw Error(code, "the thin slice does not have this: " + std::string(what));
}

} // namespace jumper::detail
