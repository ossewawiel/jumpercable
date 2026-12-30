// What every reader of a field list does the same way: whole numbers of each width, the rules, and the check that the
// program has one list for each struct. For the library's own sources only.
#pragma once

#include <jumper/base/describe.hpp>
#include <jumper/base/error.hpp>

#include "text.hpp"

#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace jumper::detail {

// False when the number does not fit the type of the field.
bool set_whole(const shape& type, void* field, whole number) noexcept;
whole get_whole(const shape& type, const void* field) noexcept;
// False when the number is too large for a `float`.
bool set_real(const shape& type, void* field, double number) noexcept;
double get_real(const shape& type, const void* field) noexcept;

// Calls `broken` for each rule of the field that its value breaks, with the rule as the list writes it: `at_least(1)`.
void check_rules(const member& of, const void* field, const std::function<void(std::string rule)>& broken);

// One value that a text gives: a setting, or a parameter of a query. False when the text is no such value.
// It reads a bool, a number, a text and a duration. For every other kind it throws: see `not_in_the_slice`.
bool read_value(const shape& type, bool is_byte_count, std::string_view text, void* field);
// What such a field reads, as a fault names it: `bool`, `whole_number`, `number`, `text`, `duration`.
std::string_view kind_name(field_kind kind) noexcept;

// Throws JUMPER-BASE-0003 when the list that the caller saw is not the list that the program has.
void check_mark(const shape& fields, list_mark seen, std::string_view type_name);
bool same_list(const shape& fields, std::uint64_t seen) noexcept;

// The thin slice does not have everything that a header describes. What it lacks stops loudly and never passes silently.
[[noreturn]] void not_in_the_slice(std::string_view what);

// `address` of a field inside its struct. The table has no const form.
inline const void* inside_of(const member& of, const void* object) { return of.in(const_cast<void*>(object)); }

} // namespace jumper::detail
