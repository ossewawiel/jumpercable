// Field lists: the names, types, defaults and rules of a struct's fields, written once beside the struct (D-04).
// Settings, JSON, validation, SQL rows and the published schema all read the same list.
//
//     struct Line { std::string sku; int quantity = 1; };
//     constexpr auto describe(jumper::type<Line>) {
//         using namespace jumper;
//         return fields(field<&Line::sku>(not_empty), field<&Line::quantity>("How many.", at_least(1), at_most(99)));
//     }
//
// Rules for the list:
//   - `describe` is constexpr, and it sits in the namespace of the struct, in one header that every user of the struct's
//     list includes. A nested struct's list comes before the list that uses it. A struct may hold itself in a
//     std::vector, and two structs may hold each other: then the structs come first, and their lists follow.
//   - Every field is in the list, as `field<&T::name>(...)` or as `skip<&T::name>()`. A forgotten field does not compile.
//   - Only a plain struct can be described: no constructor, no private field, no base class.
//   - A field is a bool, a number, a std::string, a std::chrono duration, a moment in time, bytes, a std::vector or
//     std::optional of those, or a struct with its own list.
//   - The name of a field is its C++ name. Each reader spells it in its own way: `time_to_pay` is `time-to-pay` in
//     settings, `timeToPay` in JSON and `time_to_pay` in SQL (D-38). `json_name{"event_id"}` fixes the name in JSON.
//
// A moment in time and bytes (D-83):
//   - A moment in time is a std::chrono::system_clock::time_point, or another std::chrono::sys_time that counts whole
//     seconds or a decimal part of them in 64 bits: std::chrono::sys_seconds, std::chrono::sys_time<std::chrono::milliseconds>.
//     It is a moment in UTC, and it keeps no zone and no offset.
//   - The type of the field decides the unit and the range. Digits below a microsecond that the type cannot hold are
//     cut off, toward the past, as on the way into a database. Everything else that it cannot hold is refused: half a
//     second for a field in whole seconds. The unit of std::chrono::system_clock::time_point is the compiler's own
//     choice, and with GCC it ends in the year 2262. For one unit with every compiler and for a later year, such as
//     9999, write std::chrono::sys_time<std::chrono::microseconds>, which is what a database holds, and fill it with
//     std::chrono::floor<std::chrono::microseconds>(clock.now()).
//   - A date without a time is no field in 0.1: a std::chrono::sys_days or a std::chrono::year_month_day does not
//     compile. The field is a std::string that holds `2010-09-07`. Nothing here checks that the text is a date: the
//     database does, at the cast in the statement.
//   - Bytes are a std::vector<std::byte>, and no other type: bytes of a fixed size take `size(16, 16)`. A std::vector
//     of numbers is a list of numbers. A std::vector of char, of signed char, of unsigned char or of char8_t is
//     neither, and does not compile.
//   - As text, in JSON and in settings, a moment is the date-time of RFC 3339, section 5.6. The query of a request
//     reads it too.
//       - Written: in UTC, with seconds, and with 3, 6 or 9 digits of a second, as few as hold the value, and none for
//         a whole second: `2026-12-29T10:15:30Z`, `2026-12-29T10:15:30.250Z`.
//       - Read: with `Z` or with an offset, `2026-12-29T12:15:30+02:00`, and with 1 to 9 digits of a second. `t` and
//         `z` are read as `T` and `Z`.
//       - Refused: the empty text, a text without `Z` or an offset, an offset without its colon or without its minutes,
//         a time without its seconds, a second 60, an hour 24, a day that its month does not have, more than 9 digits
//         of a second, a year that is not four digits, a space in place of the `T`, white space around the text, and
//         a moment that in UTC lies outside the years 0000 to 9999. A number is no moment either: nobody can tell
//         seconds from milliseconds.
//   - As text, in JSON and in settings, bytes are Base64 by RFC 4648, section 4: `3q2+7w==`. The query of a request
//     reads no bytes.
//       - Written: the letters, the digits, `+` and `/`, with `=` to fill the last group of four, and no line break.
//         No bytes are the empty text.
//       - Read: exactly what is written, so each value has one text. Refused: white space, a line break, a last
//         group without its `=`, `-` or `_`, and a last group with bits that belong to no byte, as `3q2+7x==`. A list
//         of numbers is no bytes either.
#pragma once

#include <jumper/base/type.hpp>

#include <array>
#include <bit>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ratio>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

// A name in this header may be the same as a global name in the user's file. That is no fault, so the compiler stays quiet about it here.
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(push)
#pragma warning(disable : 4456 4457 4458 4459)
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wshadow"
#endif

namespace jumper {
namespace detail {

// ---- The table that the readers walk. It is plain data and a few small functions, so no reader needs a template.

// A new kind comes at the end. A reader in the library names every kind in a `switch` without a `default`, so every
// compiler of the build stops at a reader that forgot one. A kind that a reader does not read is a fault of that reader, as
// its header says: it is never read as another kind. `moment` is a moment in time, and `bytes` a std::vector<std::byte>.
enum class field_kind : unsigned char { boolean, integer, real, text, duration, object, list, optional, moment, bytes };

struct field_rule {
    enum class check_kind : unsigned char {
        at_least, at_most, at_least_real, at_most_real, at_least_time, at_most_time, not_empty, not_blank, size_at_least, size_at_most
    };
    check_kind check;
    std::int64_t bound = 0; // A whole number, a size, or a time in nanoseconds.
    double real = 0;        // at_least_real, at_most_real
};

void a_field_takes_at_most_six_rules(); // Never defined. Its name is the compiler's message.
void two_fields_of_one_list_have_one_json_name();
void a_json_name_is_not_empty_and_holds_no_control_character_and_only_utf_8();
void the_bound_of_a_rule_fits_in_64_bits_with_a_sign();
void omit_empty_needs_a_size_that_begins_at_0();

class field_rules {
public:
    constexpr void add(field_rule one) {
        if (count_ == all_.size()) a_field_takes_at_most_six_rules();
        all_[count_++] = one;
    }
    constexpr const field_rule* begin() const noexcept { return all_.data(); }
    constexpr const field_rule* end() const noexcept { return all_.data() + count_; }

private:
    std::array<field_rule, 6> all_{};
    std::size_t count_ = 0;
};

struct shape;

// A moment in time, as the table hands it over: whole seconds since 1970-01-01T00:00:00Z, counted as
// std::chrono::system_clock counts them, and from 0 to 999,999,999 nanoseconds after them.
struct moment_parts {
    std::int64_t seconds;
    std::int32_t nanoseconds;
};

struct member {
    std::string_view name; // The C++ name, or what `named` gives.
    std::string_view text; // The description, for the schema (CFG-10).
    const shape* type;
    void* (*in)(void* object);
    field_rules rules;
    bool secret;   // Covers everything inside the field. The value never reaches a fault, a log or a dump (CFG-07).
    bool required; // The source must give the value. The default in the code does not count.
    bool bytes;    // A number of bytes that accepts "10MB" (CFG-06).
    std::string_view json{}; // What `json_name` gives. Empty: the JSON reader spells `name` in its own way.
    bool omit_empty = false; // The JSON writer leaves the field out when it is empty. No reader looks at it.
};

struct shape {
    field_kind kind;
    std::string_view name;
    std::size_t width = 0;                                  // integer, real: the size of the type
    bool is_signed = false;                                 // integer
    std::span<const member> members{};                      // object
    std::uint64_t mark = 0;                                 // object: the mark of its own list. See `own_mark`.
    const shape* inner = nullptr;                           // list, optional
    std::size_t (*size)(const void*) = nullptr;             // list, optional: 0 or 1
    void* (*at)(void*, std::size_t) = nullptr;              // list, optional
    void* (*add)(void*) = nullptr;                          // list, optional
    void (*clear)(void*) = nullptr;                         // list, optional
    bool (*set_nanoseconds)(void*, std::int64_t) = nullptr; // duration. False when the field's unit is too coarse.
    std::int64_t (*get_nanoseconds)(const void*) = nullptr; // duration
    bool (*set_moment)(void*, moment_parts) = nullptr;      // moment. False when the type cannot hold the moment. See `moment_count`.
    moment_parts (*get_moment)(const void*) = nullptr;      // moment
};

// ---- What the user's words turn into.

struct number_rule {
    field_rule rule;
};
struct real_rule {
    field_rule rule;
};
template <class N> constexpr std::int64_t whole_bound(N bound) {
    if (!std::in_range<std::int64_t>(bound)) the_bound_of_a_rule_fits_in_64_bits_with_a_sign();
    return static_cast<std::int64_t>(bound);
}
template <class N>
concept whole_number = std::integral<N> && !std::same_as<N, bool> && !std::same_as<N, char>;
struct time_rule {
    field_rule rule;
};
struct content_rule {
    field_rule rule;
};
struct text_rule {
    field_rule rule;
};
struct size_rule {
    field_rule low, high;
};
struct secret_option {};
struct required_option {};
struct bytes_option {};
struct omit_empty_option {};
// Beside `omit_empty`, on a text or a list: a size that begins above 0 refuses what the writer left out.
template <class Option> constexpr void may_be_empty(const Option&) noexcept {}
constexpr void may_be_empty(const size_rule& rule) {
    if (rule.low.bound > 0) omit_empty_needs_a_size_that_begins_at_0();
}

} // namespace detail

/// Gives the field another name. Write it as a C++ name: `named{"house_number"}`. Each reader still spells it its own way:
/// in JSON `named{"event_id"}` is `eventId`.
struct named {
    std::string_view name;
};
/// The name of the field in JSON, letter for letter, for a name that somebody else fixed: `json_name{"event_id"}`,
/// `json_name{"@type"}`. Only JSON uses it, and the query of a request, which has the names of JSON. Settings and SQL
/// still spell the name of the field in their own way. Two fields of one list with one `json_name` do not compile.
/// It is not empty, and holds no control character and only UTF-8: anything else does not compile.
struct json_name {
    std::string_view name;
};
/// The value is never printed: it shows as `******` in logs, faults, dumps and JSON (CFG-07).
inline constexpr detail::secret_option secret{};
/// The value must be given. The default in the code does not count. Bean Validation calls this `@NotNull`.
inline constexpr detail::required_option required{};
/// The number is a count of bytes. It also reads `512KB` and `10MB`, in steps of 1024 (CFG-06).
inline constexpr detail::bytes_option bytes{};
/// The JSON writer leaves the field out, with its name, when it is empty: a std::optional without a value, a
/// std::string without a character, a std::vector without an item. On a std::optional that is what Jackson calls
/// `NON_NULL`: one that holds an empty text is written. On a std::string or a std::vector it is Jackson's `NON_EMPTY`.
/// Only the JSON writer uses it, and <jumper/json/json.hpp> says how such a field reads back. It is for a field that
/// can be empty. A number, a bool, a time and a struct are always written, and the mark does not compile there. It does
/// not compile beside `required`, and not beside `secret`, which is always written. On a std::string or a std::vector
/// it does not compile beside a rule that refuses an empty value: `not_empty`, `not_blank`, or a `size` that begins
/// above 0.
inline constexpr detail::omit_empty_option omit_empty{};
/// A text or a list has at least one item, and a std::vector<std::byte> at least one byte.
inline constexpr detail::content_rule not_empty{{detail::field_rule::check_kind::not_empty}};
/// A text has at least one character that is no white space.
inline constexpr detail::text_rule not_blank{{detail::field_rule::check_kind::not_blank}};
/// The smallest and the largest number, both allowed: `at_least(1)`, `at_most(99)`. Bean Validation calls them `@Min` and
/// `@Max`. A bound with a fraction, such as `at_least(0.5)`, needs a field that is a `float` or a `double`.
template <detail::whole_number N> constexpr detail::number_rule at_least(N bound) { return {{detail::field_rule::check_kind::at_least, detail::whole_bound(bound)}}; }
template <detail::whole_number N> constexpr detail::number_rule at_most(N bound) { return {{detail::field_rule::check_kind::at_most, detail::whole_bound(bound)}}; }
template <std::floating_point N> constexpr detail::real_rule at_least(N bound) noexcept {
    return {{detail::field_rule::check_kind::at_least_real, 0, static_cast<double>(bound)}};
}
template <std::floating_point N> constexpr detail::real_rule at_most(N bound) noexcept {
    return {{detail::field_rule::check_kind::at_most_real, 0, static_cast<double>(bound)}};
}
/// The shortest and the longest time: `at_least(1s)`, `at_most(std::chrono::minutes{5})`.
constexpr detail::time_rule at_least(std::chrono::nanoseconds bound) noexcept {
    return {{detail::field_rule::check_kind::at_least_time, bound.count()}};
}
constexpr detail::time_rule at_most(std::chrono::nanoseconds bound) noexcept {
    return {{detail::field_rule::check_kind::at_most_time, bound.count()}};
}
/// A text or a list has from `low` to `high` items, both included: `size(1, 30)`. A std::vector<std::byte> has that many bytes.
template <detail::whole_number L, detail::whole_number H> constexpr detail::size_rule size(L low, H high) {
    return {{detail::field_rule::check_kind::size_at_least, detail::whole_bound(low)}, {detail::field_rule::check_kind::size_at_most, detail::whole_bound(high)}};
}
// Not ours: the names that Bean Validation and Spring users reach for first (AG-07). They are in brackets because <windows.h>
// defines macros with these names.
template <class... A> constexpr detail::number_rule(min)(A...) {
    static_assert(detail::never<A...>, "jumper: write at_least(1) for the smallest number. The name min clashes with a macro of <windows.h>");
    return {};
}
template <class... A> constexpr detail::number_rule(max)(A...) {
    static_assert(detail::never<A...>, "jumper: write at_most(99) for the largest number. The name max clashes with a macro of <windows.h>");
    return {};
}

namespace detail {

// ---- The name of a field, from the text that the compiler prints for a pointer to it.

constexpr bool in_a_name(char letter) noexcept {
    return (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z') || (letter >= '0' && letter <= '9') || letter == '_' ||
           static_cast<unsigned char>(letter) > 127;
}
constexpr std::string_view last_name(std::string_view found, std::size_t tail) noexcept {
    found.remove_suffix(tail);
    while (!found.empty() && !in_a_name(found.back())) found.remove_suffix(1);
    std::size_t start = found.size();
    while (start > 0 && in_a_name(found[start - 1])) --start;
    return found.substr(start);
}
struct name_sample {
    int xyzzy;
};
template <auto Pointer> constexpr std::string_view name_of_member() noexcept {
    constexpr std::string_view known_text = text_with_member<&name_sample::xyzzy>();
    constexpr std::size_t tail = known_text.size() - (known_text.rfind("xyzzy") + 5);
    return last_name(text_with_member<Pointer>(), tail);
}
template <auto Pointer> inline constexpr std::string_view member_name = name_of_member<Pointer>(); // Worked out once.
static_assert(member_name<&name_sample::xyzzy> == "xyzzy", "jumper: this compiler does not print the name of a field. Field lists need GCC 14, Clang 20 or Visual Studio 2026");

template <class P> struct member_parts {
    using object = void;
    using value = void;
};
template <class S, class M> struct member_parts<M S::*> {
    using object = S;
    using value = M;
};

// ---- One entry of a list. The type of the field is in the type of the entry.

struct written {
    std::string_view name;
    std::string_view text{};
    field_rules rules{};
    bool secret = false;
    bool required = false;
    bool bytes = false;
    std::string_view json{};
    bool omit_empty = false;
};
template <auto Pointer, bool Skipped> struct entry : written {
    static constexpr auto pointer = Pointer;
    static constexpr bool skipped = Skipped;
    using object = typename member_parts<decltype(Pointer)>::object;
    using value = typename member_parts<decltype(Pointer)>::value;
};
template <class S, class... E> struct list_of {
    std::array<written, sizeof...(E)> entries;
};

template <class T> struct is_list : std::false_type {};
template <class T> struct is_list<std::vector<T>> : std::true_type {};
template <class T> struct is_optional : std::false_type {};
template <class T> struct is_optional<std::optional<T>> : std::true_type {};
template <class T> struct is_duration : std::false_type {};
template <class R, class P> struct is_duration<std::chrono::duration<R, P>> : std::true_type {};
template <class T> struct inside {
    using type = T;
};
template <class T> struct inside<std::optional<T>> {
    using type = T;
};
template <class T> struct inside<std::vector<T>> {
    using type = T;
};
template <class T> inline constexpr bool is_number = std::is_arithmetic_v<T> && !std::is_same_v<T, bool>;
// A moment in time: a time of the system clock that counts whole seconds, or a decimal part of them, in 64 bits.
template <class T> struct is_moment : std::false_type {};
template <class D>
    requires(std::signed_integral<typename D::rep> && sizeof(typename D::rep) == sizeof(std::int64_t) && D::period::num == 1 && 1'000'000'000 % D::period::den == 0)
struct is_moment<std::chrono::sys_time<D>> : std::true_type {};
template <class T> inline constexpr bool is_bytes = std::is_same_v<T, std::vector<std::byte>>;

// A type that is no field, where the compiler can say what to write in its place. A std::vector and a std::optional
// are asked for what they hold.
enum class no_field : unsigned char { none, date, other_time, small_numbers };
template <class T> inline constexpr no_field why_no_field = std::is_same_v<T, std::chrono::year_month_day> ? no_field::date : no_field::none;
template <class C, class D>
inline constexpr no_field why_no_field<std::chrono::time_point<C, D>> = is_moment<std::chrono::time_point<C, D>>::value                 ? no_field::none
                                                                         : std::ratio_greater_equal_v<typename D::period, std::ratio<86400>> ? no_field::date
                                                                                                                                             : no_field::other_time;
template <class T> inline constexpr no_field why_no_field<std::optional<T>> = why_no_field<T>;
template <class T>
inline constexpr no_field why_no_field<std::vector<T>> =
    std::is_same_v<T, char> || std::is_same_v<T, signed char> || std::is_same_v<T, unsigned char> || std::is_same_v<T, char8_t> ? no_field::small_numbers : why_no_field<T>;

template <class Option>
inline constexpr bool is_option = std::is_convertible_v<Option, std::string_view> || std::is_same_v<Option, named> || std::is_same_v<Option, json_name> ||
                                  std::is_same_v<Option, secret_option> ||
                                  std::is_same_v<Option, required_option> || std::is_same_v<Option, bytes_option> || std::is_same_v<Option, omit_empty_option> ||
                                  std::is_same_v<Option, number_rule> ||
                                  std::is_same_v<Option, real_rule> ||
                                  std::is_same_v<Option, time_rule> || std::is_same_v<Option, content_rule> || std::is_same_v<Option, text_rule> ||
                                  std::is_same_v<Option, size_rule>;

// A rule on an optional field holds for the value when there is one, as in Bean Validation.
template <class Field, class Option> constexpr bool fits() noexcept {
    using value = typename inside<Field>::type;
    using set = std::conditional_t<is_optional<Field>::value, value, Field>;
    if constexpr (std::is_same_v<Option, number_rule>) return is_number<set>;
    else if constexpr (std::is_same_v<Option, real_rule>) return std::is_floating_point_v<set>;
    else if constexpr (std::is_same_v<Option, time_rule>) return is_duration<set>::value;
    else if constexpr (std::is_same_v<Option, content_rule> || std::is_same_v<Option, size_rule>) return std::is_same_v<set, std::string> || is_list<set>::value;
    else if constexpr (std::is_same_v<Option, text_rule>) return std::is_same_v<set, std::string>;
    else if constexpr (std::is_same_v<Option, bytes_option>) return std::is_integral_v<value> && !std::is_same_v<value, bool>;
    else return true;
}

constexpr void apply(written& to, std::string_view text) noexcept { to.text = text; }
constexpr void apply(written& to, named other) noexcept { to.name = other.name; }
// A name that JSON can carry: not empty, no control character, and UTF-8 by RFC 3629.
constexpr bool is_json_name(std::string_view name) noexcept {
    std::size_t follow = 0;           // How many bytes of one character are still to come.
    unsigned low = 0x80, high = 0xBF; // What the next of them may be.
    for (const char letter : name) {
        const unsigned byte = static_cast<unsigned char>(letter);
        if (follow != 0) {
            if (byte < low || byte > high) return false;
            --follow;
            low = 0x80;
            high = 0xBF;
        } else if (byte >= 0xC2 && byte <= 0xF4) {
            follow = byte < 0xE0 ? 1 : byte < 0xF0 ? 2 : 3;
            low = byte == 0xE0 ? 0xA0 : byte == 0xF0 ? 0x90 : 0x80;
            high = byte == 0xED ? 0x9F : byte == 0xF4 ? 0x8F : 0xBF;
        } else if (byte < 0x20 || byte > 0x7E) {
            return false;
        }
    }
    return !name.empty() && follow == 0;
}
constexpr void apply(written& to, json_name exact) {
    if (!is_json_name(exact.name)) a_json_name_is_not_empty_and_holds_no_control_character_and_only_utf_8();
    to.json = exact.name;
}
constexpr void apply(written& to, secret_option) noexcept { to.secret = true; }
constexpr void apply(written& to, required_option) noexcept { to.required = true; }
constexpr void apply(written& to, bytes_option) noexcept { to.bytes = true; }
constexpr void apply(written& to, omit_empty_option) noexcept { to.omit_empty = true; }
constexpr void apply(written& to, number_rule one) { to.rules.add(one.rule); }
constexpr void apply(written& to, real_rule one) { to.rules.add(one.rule); }
constexpr void apply(written& to, time_rule one) { to.rules.add(one.rule); }
constexpr void apply(written& to, content_rule one) { to.rules.add(one.rule); }
constexpr void apply(written& to, text_rule one) { to.rules.add(one.rule); }
constexpr void apply(written& to, size_rule both) {
    to.rules.add(both.low);
    to.rules.add(both.high);
}

// Converts to anything, so it can stand in for each field when we ask how many values a struct takes.
struct any_field {
    template <class T> operator T() const { throw "never called"; }
};
template <class S, std::size_t... I> constexpr bool takes(std::index_sequence<I...>) noexcept {
    return requires { S{(static_cast<void>(I), any_field{})...}; };
}

// Plain loops and arrays. With std::tuple and recursion this header took most of the compile time (trial 1).
template <std::size_t N> constexpr bool repeats(const std::array<std::string_view, N>& all) noexcept {
    for (std::size_t one = 0; one < N; ++one)
        for (std::size_t other = one + 1; other < N; ++other)
            if (all[one] == all[other]) return true;
    return false;
}

} // namespace detail

/// One field of the list. After the address of the field come, in any order: a description in quotes, `named{...}`,
/// `json_name{...}`, `secret`, `required`, `bytes`, `omit_empty`, and rules: `at_least`, `at_most`, `not_empty`, `not_blank`, `size`.
/// A moment in time takes no rule in 0.1, and `bytes` is no mark for a std::vector<std::byte>: it marks a number.
template <auto Pointer, class... Options> consteval auto field(Options... options) {
    using made = detail::entry<Pointer, false>;
    constexpr bool is_field = std::is_member_object_pointer_v<decltype(Pointer)>;
    constexpr bool known = (detail::is_option<Options> && ...);
    constexpr detail::no_field refused = detail::why_no_field<typename made::value>;
    constexpr bool fitting = !is_field || !known || refused != detail::no_field::none || (detail::fits<typename made::value, Options>() && ...);
    constexpr bool omits = (std::is_same_v<Options, detail::omit_empty_option> || ...);
    constexpr bool can_be_empty = detail::is_optional<typename made::value>::value || detail::is_list<typename made::value>::value || std::is_same_v<typename made::value, std::string>;
    static_assert(is_field, "jumper: write field<&T::name>(), with the address of a field of the struct");
    static_assert(refused != detail::no_field::date, "jumper: a date without a time is no field in 0.1. Make the field a std::string that holds 2010-09-07, and cast "
                                                     "it in a statement: :birth_date::date on the way in, and birth_date::text on the way out. A moment in "
                                                     "time is a std::chrono::sys_time<std::chrono::microseconds>");
    static_assert(refused != detail::no_field::other_time,
                  "jumper: this time is no moment that a field can hold. A moment in time is a std::chrono::sys_time<std::chrono::microseconds>, "
                  "or another std::chrono::sys_time that counts whole seconds or a decimal part of them in 64 bits. A time of another clock, a time "
                  "without a zone and a time that is counted in fractions are none");
    static_assert(refused != detail::no_field::small_numbers,
                  "jumper: bytes are a std::vector<std::byte>. A std::vector of char, of signed char, of unsigned char or of char8_t is neither "
                  "bytes nor a list of numbers: for a list of small numbers, write std::vector<int>");
    static_assert(!is_field || known, "jumper: after field<&T::name> come a description in quotes, named{...}, json_name{...}, secret, required, bytes, omit_empty, or a rule: "
                                      "at_least(1), at_most(99), not_empty, not_blank, size(1, 30)");
    static_assert(fitting, "jumper: this rule does not fit the type of the field. A number takes at_least(1) and at_most(99), a float or a double also "
                           "at_least(0.5), a duration at_least(1s), a std::string or a std::vector takes not_empty and size(1, 30), a std::string takes "
                           "not_blank, and bytes needs a whole number. A std::vector<std::byte> takes not_empty and size(1, 30) for its bytes, and "
                           "needs no mark: the word bytes marks a number that counts bytes. A moment in time takes none of these");
    static_assert(!is_field || !omits || refused != detail::no_field::none || can_be_empty,
                  "jumper: omit_empty is for a field that can be empty: a std::string, a std::vector or a std::optional. A number, a bool, a time "
                  "and a struct are always written. To leave one out, make the field a std::optional");
    static_assert(!omits || !(std::is_same_v<Options, detail::required_option> || ...),
                  "jumper: a field is required or omit_empty, and never both: what the writer leaves out, the reader then refuses");
    static_assert(!omits || !(std::is_same_v<Options, detail::secret_option> || ...),
                  "jumper: a secret field is always written, as \"******\", so omit_empty does nothing there: take one of the two away. Left "
                  "out when it is empty, the field would tell whether a secret is set");
    constexpr bool holds_a_value = detail::is_optional<typename made::value>::value;
    static_assert(!omits || holds_a_value || !((std::is_same_v<Options, detail::content_rule> || std::is_same_v<Options, detail::text_rule>) || ...),
                  "jumper: omit_empty leaves an empty text or list out, and not_empty or not_blank refuses it when it is read back: take one of "
                  "the two away. On a std::optional both fit, because a rule holds for the value inside");
    made one{{is_field ? detail::member_name<Pointer> : std::string_view{}}};
    if constexpr (is_field && known && fitting) (detail::apply(one, options), ...);
    if constexpr (omits && !holds_a_value) (detail::may_be_empty(options), ...);
    return one;
}

/// Says that a field stays out of the list on purpose. No reader sees it.
template <auto Pointer> consteval auto skip() {
    constexpr bool is_field = std::is_member_object_pointer_v<decltype(Pointer)>;
    static_assert(is_field, "jumper: write skip<&T::name>(), with the address of a field of the struct");
    return detail::entry<Pointer, true>{{is_field ? detail::member_name<Pointer> : std::string_view{}}};
}

/// The whole list. `describe(jumper::type<T>)` returns it.
template <class First, class... Rest> consteval auto fields(First first, Rest... rest) {
    using S = typename First::object;
    constexpr std::size_t listed = 1 + sizeof...(Rest);
    constexpr bool one_struct = (std::is_same_v<S, typename Rest::object> && ...);
    constexpr bool is_plain = std::is_aggregate_v<S>;
    constexpr bool repeated = detail::repeats(std::array{detail::member_name<First::pointer>, detail::member_name<Rest::pointer>...});
    static_assert(one_struct, "jumper: every field in one list must belong to the same struct");
    static_assert(!one_struct || is_plain, "jumper: only a plain struct can be described: no constructor, no private field, no base class");
    static_assert(!one_struct || !repeated, "jumper: a field is listed twice");
    if constexpr (one_struct && is_plain && !repeated) {
        constexpr bool forgotten = detail::takes<S>(std::make_index_sequence<listed + 1>{});
        static_assert(!forgotten, "jumper: the struct has a field that is not in its list. Add field<&T::name>() for it, or skip<&T::name>() to leave it out");
        static_assert(forgotten || detail::takes<S>(std::make_index_sequence<listed>{}),
                      "jumper: cannot count the fields of this struct. A C array, a reference or a base class cannot be described");
    }
    const std::array<std::string_view, listed> in_json{first.json, rest.json...};
    for (std::size_t one = 0; one < listed; ++one)
        for (std::size_t other = one + 1; other < listed; ++other)
            if (!in_json[one].empty() && in_json[one] == in_json[other]) detail::two_fields_of_one_list_have_one_json_name();
    return detail::list_of<S, First, Rest...>{{first, rest...}};
}

namespace detail {

template <class T>
concept described = requires { describe(type<T>{}); };

// ---- The mark of a list. The tables below are shared by every file of the program. When two files give different lists
// for one struct, the linker keeps one table and says nothing. So each file works out the mark of the lists that it sees,
// and hands it over with the struct. Each table holds the mark of its own list, and the library works out the same number
// again from the tables that the program really has. When the two differ, the start reports JUMPER-BASE-0003.

constexpr std::uint64_t mixed(std::uint64_t mark, std::uint64_t more) noexcept { return (mark ^ more) * 1099511628211ull; }
constexpr std::uint64_t mixed(std::uint64_t mark, std::string_view more) noexcept {
    for (const char letter : more) mark = mixed(mark, static_cast<unsigned char>(letter));
    return mixed(mark, 0xffu);
}
constexpr std::uint64_t mixed(std::uint64_t mark, const written& one, std::string_view type, bool skipped) noexcept {
    mark = mixed(mixed(mixed(mixed(mark, one.name), one.text), type), one.json);
    mark = mixed(mark, std::uint64_t{skipped} | std::uint64_t{one.secret} << 1 | std::uint64_t{one.required} << 2 | std::uint64_t{one.bytes} << 3 |
                           std::uint64_t{one.omit_empty} << 4);
    for (const field_rule& each : one.rules)
        mark = mixed(mixed(mixed(mark, static_cast<std::uint64_t>(each.check)), static_cast<std::uint64_t>(each.bound)), std::bit_cast<std::uint64_t>(each.real));
    return mark;
}
// One list alone: each entry with its name, description, options and rules, and with the name of its type.
template <class S, class... E> constexpr std::uint64_t own_mark(const list_of<S, E...>& list) noexcept {
    std::uint64_t mark = 14695981039346656037ull;
    std::size_t next = 0;
    ((mark = mixed(mark, list.entries[next++], type_name<typename E::value>(), E::skipped)), ...);
    return mark;
}
// A list together with the lists inside it. The walk starts with the list's own mark. Then each field that is not skipped
// adds one number, in the order of the list: 0 for a field without a list, the result of the same walk for a struct with
// a list, and 1 for a struct that the walk is already inside. A std::vector and a std::optional count as what they hold.
// `Path` holds the structs that the walk is inside, so a struct that holds itself has a mark, and the walk ends:
// `struct Node { std::string name; std::vector<Node> children; };`
// The library does the same walk over the tables, with `shape::mark` and `shape::members`.
template <class... Path> struct marks {
    template <class T> static constexpr std::uint64_t below() noexcept {
        if constexpr (is_list<T>::value || is_optional<T>::value) return below<typename T::value_type>();
        else if constexpr (!described<T>) return 0;
        else if constexpr ((std::is_same_v<T, Path> || ...)) return 1;
        else return marks<Path..., T>::whole(describe(type<T>{}));
    }
    template <class E> static constexpr std::uint64_t with(std::uint64_t mark) noexcept {
        if constexpr (E::skipped) return mark;
        else return mixed(mark, below<typename E::value>());
    }
    template <class S, class... E> static constexpr std::uint64_t whole(const list_of<S, E...>& list) noexcept {
        std::uint64_t mark = own_mark(list);
        ((mark = with<E>(mark)), ...);
        return mark;
    }
};
struct list_mark {
    std::uint64_t value;
};
template <class T> consteval list_mark mark_of() {
    if constexpr (described<T>) return {marks<T>::whole(describe(type<T>{}))};
    else return {0};
}

template <class T> struct shape_for {
    static const shape value;
};

template <class S> struct table_for {
    static constexpr auto list = describe(type<S>{});
    template <class Owner, class... E> static constexpr std::size_t count(const list_of<Owner, E...>&) noexcept {
        static_assert(std::is_same_v<Owner, S>, "jumper: this list belongs to another struct. describe(jumper::type<T>) returns the fields of T");
        return (std::size_t{!E::skipped} + ... + 0);
    }
    static constexpr std::size_t size = count(list);
    template <class Owner, class... E> static constexpr std::array<member, size> make(const list_of<Owner, E...>& from) {
        std::array<member, size> out{};
        std::size_t filled = 0, next = 0;
        (add<E>(out, filled, from.entries[next++]), ...);
        return out;
    }
    template <class E> static constexpr void add(std::array<member, size>& out, std::size_t& filled, const written& from) {
        if constexpr (!E::skipped && std::is_same_v<typename E::object, S>)
            out[filled++] = {from.name,    from.text,     &shape_for<typename E::value>::value,
                             [](void* object) -> void* { return &(static_cast<S*>(object)->*E::pointer); },
                             from.rules,   from.secret,   from.required, from.bytes,
                             from.json,    from.omit_empty};
    }
    static const std::array<member, size> members;
};
template <class S> constinit const std::array<member, table_for<S>::size> table_for<S>::members = table_for<S>::make(table_for<S>::list);

// The moment as `count` ticks of 1 / `in_a_second` seconds. Of what a tick cannot hold, less than a microsecond is cut
// off, toward the past, and a microsecond or more is refused. Each step is checked before it is taken, so nothing overflows.
constexpr bool moment_count(moment_parts at, std::int64_t in_a_second, std::int64_t& count) noexcept {
    const std::int64_t step = 1'000'000'000 / in_a_second;
    if (at.nanoseconds < 0 || at.nanoseconds > 999'999'999 || at.nanoseconds % step >= 1000) return false;
    const std::int64_t part = at.nanoseconds / step;
    if (at.seconds >= 0) {
        if (at.seconds > (INT64_MAX - part) / in_a_second) return false;
        count = at.seconds * in_a_second + part;
    } else {
        if (at.seconds + 1 < (INT64_MIN + (in_a_second - part)) / in_a_second) return false;
        count = (at.seconds + 1) * in_a_second - (in_a_second - part);
    }
    return true;
}

template <class T> constexpr shape make_shape() {
    using std::chrono::nanoseconds;
    if constexpr (std::is_same_v<T, bool>) {
        return {.kind = field_kind::boolean, .name = "bool"};
    } else if constexpr (std::is_integral_v<T>) {
        return {.kind = field_kind::integer, .name = type_name<T>(), .width = sizeof(T), .is_signed = std::is_signed_v<T>};
    } else if constexpr (std::is_same_v<T, float> || std::is_same_v<T, double>) {
        return {.kind = field_kind::real, .name = type_name<T>(), .width = sizeof(T)};
    } else if constexpr (std::is_same_v<T, std::string>) {
        return {.kind = field_kind::text, .name = "string"};
    } else if constexpr (is_duration<T>::value) {
        return {.kind = field_kind::duration,
                .name = "duration",
                .set_nanoseconds =
                    [](void* field, std::int64_t count) {
                        const auto fitted = std::chrono::duration_cast<T>(nanoseconds{count});
                        if (std::chrono::duration_cast<nanoseconds>(fitted).count() != count) return false;
                        *static_cast<T*>(field) = fitted;
                        return true;
                    },
                .get_nanoseconds = [](const void* field) { return std::int64_t{std::chrono::duration_cast<nanoseconds>(*static_cast<const T*>(field)).count()}; }};
    } else if constexpr (is_moment<T>::value) {
        return {.kind = field_kind::moment,
                .name = "date_time",
                .set_moment =
                    [](void* field, moment_parts at) {
                        std::int64_t count = 0;
                        if (!moment_count(at, T::period::den, count)) return false;
                        *static_cast<T*>(field) = T{typename T::duration{static_cast<typename T::rep>(count)}};
                        return true;
                    },
                .get_moment =
                    [](const void* field) {
                        constexpr std::int64_t in_a_second = T::period::den, step = 1'000'000'000 / in_a_second;
                        const std::int64_t count = static_cast<const T*>(field)->time_since_epoch().count();
                        std::int64_t seconds = count / in_a_second, part = count % in_a_second;
                        if (part < 0) --seconds, part += in_a_second;
                        return moment_parts{seconds, static_cast<std::int32_t>(part * step)};
                    }};
    } else if constexpr (is_bytes<T>) {
        return {.kind = field_kind::bytes, .name = "base64"};
    } else if constexpr (is_list<T>::value) {
        using item = typename T::value_type;
        static_assert(!std::is_same_v<item, bool>, "jumper: a std::vector<bool> has no items to point at. Use another type for this field");
        return {.kind = field_kind::list,
                .name = "list",
                .inner = &shape_for<item>::value,
                .size = [](const void* field) { return static_cast<const T*>(field)->size(); },
                .at = [](void* field, std::size_t index) -> void* { return &(*static_cast<T*>(field))[index]; },
                .add = [](void* field) -> void* { return &static_cast<T*>(field)->emplace_back(); },
                .clear = [](void* field) { static_cast<T*>(field)->clear(); }};
    } else if constexpr (is_optional<T>::value) {
        return {.kind = field_kind::optional,
                .name = "optional",
                .inner = &shape_for<typename T::value_type>::value,
                .size = [](const void* field) { return std::size_t{static_cast<const T*>(field)->has_value()}; },
                .at = [](void* field, std::size_t) -> void* { return &**static_cast<T*>(field); },
                .add = [](void* field) -> void* { return &static_cast<T*>(field)->emplace(); },
                .clear = [](void* field) { static_cast<T*>(field)->reset(); }};
    } else {
        // A type that `field` has refused with a sentence of its own gets no second sentence here.
        static_assert(described<T> || why_no_field<T> != no_field::none,
                      "jumper: this type has no field list. A field is a bool, a number, a std::string, a std::chrono duration, a "
                      "std::chrono::sys_time<std::chrono::microseconds>, a std::vector<std::byte>, a std::vector or std::optional of those, or a struct with "
                      "constexpr auto describe(jumper::type<T>) before its first use. Bytes of a fixed size are a std::vector<std::byte> with "
                      "size(16, 16), and a std::chrono::zoned_time is held as its get_sys_time()");
        if constexpr (described<T>) return {.kind = field_kind::object, .name = type_name<T>(), .members = table_for<T>::members, .mark = own_mark(table_for<T>::list)};
        else return {.kind = field_kind::object, .name = {}};
    }
}
template <class T> constinit const shape shape_for<T>::value = make_shape<T>();

template <class T> const shape& shape_of() noexcept { return shape_for<T>::value; }

} // namespace detail
} // namespace jumper

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
