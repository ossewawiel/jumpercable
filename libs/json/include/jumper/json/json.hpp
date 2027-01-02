// jumper-json: a struct to JSON and back, through its field list. One include for the module.
// The reader takes text from a stranger. Contracts: WEB-04, WEB-11, and two limits of WEB-07. Records: D-62, D-87, D-89.
//
//     const std::string text = jumper::to_json(order);                     // {"id":7,"customer":"ann","lines":[{"sku":"a-1","quantity":2}]}
//     const auto order = jumper::from_json<shop::Order>(text);             // a jumper::Result<shop::Order>
//     if (!order) return order.error();                                    // one fault for each field that failed
//
// In this file, in this order: `JsonLimits`, `to_json`, `from_json`, `Json`, the codes.
//
// What is written:
//   - A struct becomes an object, with one member for each field of its list, in the order of the list. The field
//     `time_to_pay` is the member `timeToPay`, `line_2` is `line2`, and `named{"house_number"}` gives `houseNumber`. For a name that
//     somebody else fixed, such as `event_id`, see `json_name` in <jumper/base/describe.hpp>. A field that the list skips
//     is not written.
//   - An empty std::optional is written as `null`. A field marked `secret` is written as `"******"`, to whoever
//     gets the text: a struct that carries a secret to another service has a field without that mark.
//   - A field marked `omit_empty` is left out, with its name, when it is an empty std::optional, an empty std::string
//     or an empty std::vector, bytes too. A std::optional that holds an empty text or an empty list is written: it
//     holds something. The mark looks at its own field, and not at the fields of a struct inside. It does not compile
//     beside `secret`: a secret field is always written, as `"******"`. The outermost value is always written. Reading
//     does not look at the mark, and rule 4 below decides. A std::optional whose member is absent becomes empty, so it
//     always reads back as it was. A text or a list whose member is absent keeps the default of the struct. So it reads
//     back as it was when that default is empty, and as the default when it is not.
//   - A whole number is written as its digits. A `float` or a `double` is written in the shortest form that reads back as
//     the same value, and always with a fraction: `0.0`, `9.0003`. Not-a-number and infinity are written as `null`.
//   - A duration is written as a text in ISO 8601: `"PT1M30S"`.
//   - A moment in time is written as a text in UTC, `"2026-12-29T10:15:30Z"`, and bytes as a text in Base64,
//     `"3q2+7w=="`: <jumper/base/describe.hpp> has both forms. A moment outside the years 0000 to 9999 is written as
//     `null`, and `null` reads back as the default of the struct. For a time that may be "never", use a std::optional.
//   - A std::string holds UTF-8. A byte that is no UTF-8 is written as U+FFFD, so the output is always JSON.
//
// What is read. The text comes from outside, so every rule here is a refusal or a limit:
//   1. The text is one value of RFC 8259 in UTF-8, with nothing but white space around it. The reader refuses a comment, a
//      single quote, a comma before `}` or `]`, a number that starts with `+` or with a zero before another digit, `NaN`,
//      a control character, a lone surrogate or a byte that is no UTF-8 in a text, a byte order mark, and a second value.
//      It also refuses the escape `\u0000`, which RFC 8259 allows: no text that it gives holds a NUL.
//   2. A value may sit inside `JsonLimits::nesting` lists and objects, and one more is refused. The lists of one text
//      may hold `JsonLimits::list_items` items together, and one more is refused. `Json::parse` counts each member of
//      an object as an item too, because it keeps every member.
//   3. A member is matched to a field by its name, exactly, after the escapes of the name are read: `"\u0069d"` is
//      `id`. That decides what comes twice, too. A member that no field has is skipped, and it must still be JSON.
//      When a member comes twice, the last one counts, as if the earlier ones were not there: an earlier one must be
//      JSON, and it gives no fault of its field. Two fields of one struct with one name in JSON do not compile.
//   4. A field whose member is absent or `null` keeps the default of the struct, and a std::optional becomes empty.
//      A field marked `required` fails then. The rules of the list are checked for every field, also for one that
//      kept its default: an absent `customer` with `not_blank` is a fault. A rule on a std::optional holds for its
//      value, and an empty one breaks no rule.
//   5. A `bool` reads `true` and `false`. A whole number reads a number without fraction and exponent that fits its
//      type. A `float` or a `double` reads any number that fits. A std::string reads a text, and also a number or a
//      `bool`, with the letters that it has in the text: `1e2` gives `1e2`. A duration reads a text, as the settings
//      read it or in ISO 8601. A moment in time and bytes read a text, in the form that <jumper/base/describe.hpp>
//      gives. A std::vector reads a list, and a struct reads an object. Nothing else is converted: `"5"` is no
//      number, `1.5` is no whole number, no number is a moment in time, and no list of numbers is bytes.
//   6. A value of the wrong kind, a broken rule and a missing required value are one fault each. The reader goes on
//      after each of them, so one answer names every field that failed. The faults come in the order of the field
//      list, and the items of a list in their order. After 100 faults the reader stops, and the error holds those 100.
//      Text that is no JSON, and a value over a limit, end the reading with one fault.
//   7. A fault names the field as JSON writes it, `lines[0].quantity`, and the rule. It never holds the value that was
//      sent, and no part of the text. When the outermost value is of the wrong kind, such as a list or `null` for a
//      struct, the fault has a `rule` and no `field`.
#pragma once

#include <jumper/base/describe.hpp>
#include <jumper/base/error.hpp>
#include <jumper/base/result.hpp>
#include <jumper/base/type.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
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

/// What the reader refuses to follow. The server of the web starter sets it from `server.max-json-nesting` and
/// `server.max-json-list-items`.
struct JsonLimits {
    /// How many lists and objects a value may sit inside. `[[1]]` has two around the 1. One more than this is refused.
    std::size_t nesting = 1000;
    /// How many items the lists of one text may hold together. `[[1,2],[3]]` has five: two lists and three numbers. One
    /// more than this is refused, when the reader comes to it. A list that no field has counts too: the limit is one of
    /// the text, and not of the struct. The members of an object do not count in `from_json`: a struct has a fixed
    /// number of fields, and a member that no field has is not kept. `Json::parse` keeps every member, so there each
    /// member counts as an item.
    /// Why it is there: an item is kept with the size of its type, whatever the text gave for it. A `{}` is three bytes
    /// with its comma, and it becomes a whole struct. So a list takes the items of the text times the size of an item,
    /// and a rule such as `size(1, 500)` does not help, because the rules are checked after the reading.
    /// It holds for every text that is read, also for the answer of another service: `jumper::HttpClient` takes an
    /// answer of 10MB, and `from_json` refuses a list of more than 10,000 items in it until the caller passes a larger
    /// number.
    std::size_t list_items = 10000;
};

namespace detail {

struct json_node; // A value that was read. Only the library sees inside.

// A bool, a number, a std::string, a duration, a moment in time, bytes, a struct with a field list, and a std::vector or
// std::optional of those. A std::vector of char, of signed char, of unsigned char or of char8_t is neither bytes nor a
// list of numbers.
template <class T>
inline constexpr bool can_be_json = std::is_integral_v<T> || std::is_same_v<T, float> || std::is_same_v<T, double> || std::is_same_v<T, std::string> ||
                                    is_duration<T>::value || is_moment<T>::value || described<T>;
template <class T>
inline constexpr bool can_be_json<std::vector<T>> = is_bytes<std::vector<T>> || (can_be_json<T> && why_no_field<std::vector<T>> == no_field::none);
template <class T> inline constexpr bool can_be_json<std::optional<T>> = can_be_json<T>;

// The mark of the struct that T is or holds: see `mark_of` in <jumper/base/describe.hpp>. It is worked out in the file of
// the caller, as a default argument, so that two files with two lists for one struct are found (JUMPER-BASE-0003).
template <class T> consteval list_mark json_mark() {
    if constexpr (is_list<T>::value || is_optional<T>::value) return json_mark<typename T::value_type>();
    else return mark_of<T>();
}

// A field of the list of T that is an enum. 0.1 has no such field, and the sentence of the field list does not name it,
// so the users of a list ask here first. It looks at the fields of T itself, and not at the structs inside.
// A std::byte is an enum to the compiler, and no enum of a user: a std::vector<std::byte> is bytes.
template <class V> inline constexpr bool holds_an_enum = std::is_enum_v<typename inside<typename inside<V>::type>::type> && !std::is_same_v<typename inside<typename inside<V>::type>::type, std::byte>;
template <class L> inline constexpr bool lists_an_enum = false;
template <class S, class... E> inline constexpr bool lists_an_enum<list_of<S, E...>> = ((!E::skipped && holds_an_enum<typename E::value>) || ...);
template <class T> consteval bool has_enum_field() {
    if constexpr (is_list<T>::value || is_optional<T>::value) return has_enum_field<typename T::value_type>();
    else if constexpr (described<T>) return lists_an_enum<std::remove_cvref_t<decltype(describe(type<T>{}))>>;
    else return false;
}

// ---- The name of a field in JSON, and two fields of one struct with one name.

// A name, letter by letter, as JSON spells it: `time_to_pay` gives the letters of `timeToPay`. Each `_` is dropped, and
// a small letter after it becomes a capital, but not at the start of the name. An exact name is read as it stands.
// The writer and the reader spell with this too, so what the check compares is what goes over the line.
struct json_speller {
    std::string_view name;
    bool exact = false;
    std::size_t at = 0;
    constexpr int next() noexcept { // -1 at the end of the name.
        bool capital = false;
        for (; !exact && at < name.size() && name[at] == '_'; ++at) capital = at > 0;
        if (at == name.size()) return -1;
        const char letter = name[at++];
        return static_cast<unsigned char>(capital && letter >= 'a' && letter <= 'z' ? static_cast<char>(letter - 'a' + 'A') : letter);
    }
};
// What `json_name` gives (D-66, need 1).
template <class W> constexpr std::string_view exact_json_name(const W& entry) noexcept {
    if constexpr (requires { entry.json; }) return entry.json;
    else return {};
}
constexpr bool same_in_json(const written& one, const written& other) noexcept {
    const std::string_view exact_one = exact_json_name(one), exact_other = exact_json_name(other);
    json_speller left{exact_one.empty() ? one.name : exact_one, !exact_one.empty()};
    json_speller right{exact_other.empty() ? other.name : exact_other, !exact_other.empty()};
    for (;;) {
        const int ours = left.next(), theirs = right.next();
        if (ours != theirs) return false;
        if (ours < 0) return true;
    }
}
// The spelling of a name as one number. Letters are compared only when two numbers are equal, so a struct with a hundred
// long names stays far below the limit that a compiler has for work in a constant.
constexpr std::uint64_t json_name_mark(const written& entry) noexcept {
    const std::string_view exact = exact_json_name(entry);
    json_speller name{exact.empty() ? entry.name : exact, !exact.empty()};
    std::uint64_t mark = 14695981039346656037ull;
    for (int letter = name.next(); letter >= 0; letter = name.next()) mark = (mark ^ static_cast<std::uint64_t>(letter)) * 1099511628211ull;
    return mark;
}
template <class S, class... E> consteval bool own_json_names_differ(const list_of<S, E...>& list) {
    const bool skipped[] = {E::skipped...};
    std::uint64_t marks[sizeof...(E)]{};
    for (std::size_t one = 0; one < sizeof...(E); ++one) marks[one] = json_name_mark(list.entries[one]);
    for (std::size_t one = 0; one < sizeof...(E); ++one)
        for (std::size_t other = one + 1; other < sizeof...(E); ++other)
            if (marks[one] == marks[other] && !skipped[one] && !skipped[other] && same_in_json(list.entries[one], list.entries[other])) return false;
    return true;
}
// One constant for each struct, so each struct has the whole limit for itself.
template <class T> inline constexpr bool own_json_names = own_json_names_differ(describe(type<T>{}));
// The walk over a struct and the structs inside it. `Path` holds the structs that it is inside, as `marks` does in
// <jumper/base/describe.hpp>, so it ends in a struct that holds itself.
template <class... Path> struct json_names {
    template <class T> static consteval bool differ() {
        if constexpr (is_list<T>::value || is_optional<T>::value) return differ<typename T::value_type>();
        else if constexpr (!described<T> || (std::is_same_v<T, Path> || ...)) return true;
        else return json_names<Path..., T>::differ_in(describe(type<T>{}));
    }
    template <class S, class... E> static consteval bool differ_in(const list_of<S, E...>&) {
        return own_json_names<S> && ((E::skipped || differ<typename E::value>()) && ...);
    }
};
// The sentence, once. Everything that reads or writes a struct as JSON asks here: `to_json`, `from_json`, a route.
template <class T> struct json_names_checked {
    static constexpr bool differ = json_names<>::differ<T>();
    static_assert(differ, "jumper: two fields of this struct, or of a struct inside it, have one name in JSON. JSON spells event_id as eventId, and drops "
                          "each _ in that way. Rename one of the two fields, or give it another name with named{\"...\"}");
};

// The reader and the writer walk the table of the field list. No template sees a user's type twice.
std::string write_json(const shape& fields, list_mark mark, const void* object);
// Null: `object` is filled. Otherwise the error that `from_json` returns.
std::unique_ptr<Error> read_json(std::string_view text, const JsonLimits& limits, const shape& fields, list_mark mark, void* object);

} // namespace detail

/// The value as JSON text, in UTF-8 and on one line. T is a struct with a field list, a bool, a number, a std::string,
/// a duration, a moment in time, a std::vector<std::byte>, or a std::vector or std::optional of those.
template <class T> std::string to_json(const T& value, detail::list_mark mark = detail::json_mark<T>()) {
    constexpr bool fits = detail::can_be_json<T>;
    constexpr bool no_enum = !detail::has_enum_field<T>();
    constexpr bool named_once = detail::json_names_checked<T>::differ;
    static_assert(fits, "jumper: to_json takes a struct with a field list, a bool, a number, a std::string, a duration, a "
                        "std::chrono::system_clock::time_point, a std::vector<std::byte>, or a std::vector or "
                        "std::optional of those. A struct needs constexpr auto describe(jumper::type<T>) in its own namespace, in a header that this file includes");
    static_assert(no_enum, "jumper: a field of this struct is an enum, and a field list has no enum in 0.1. Make the field a std::string, and write its word "
                           "where the struct is filled");
    if constexpr (fits && no_enum && named_once) return detail::write_json(detail::shape_of<T>(), mark, &value);
    else return {};
}

/// Reads a T from JSON text that may come from anybody. It returns the T, or a jumper::Error with JUMPER-JSON-0006 and
/// one fault for each thing that is wrong: see the rules at the top. It throws nothing for a wrong text.
///
///     const auto order = jumper::from_json<shop::Order>(request.body());
///     if (!order) throw jumper::Problem{400, order.error()};              // <jumper/web/web.hpp>
template <class T> Result<T> from_json(std::string_view text, JsonLimits limits = {}, detail::list_mark mark = detail::json_mark<T>()) {
    constexpr bool fits = detail::can_be_json<T> && std::is_default_constructible_v<T>;
    constexpr bool no_enum = !detail::has_enum_field<T>();
    constexpr bool named_once = detail::json_names_checked<T>::differ;
    static_assert(fits, "jumper: from_json reads a struct with a field list, a bool, a number, a std::string, a duration, a "
                        "std::chrono::system_clock::time_point, a std::vector<std::byte>, or a std::vector or "
                        "std::optional of those. A struct needs constexpr auto describe(jumper::type<T>) in its own namespace, in a header that this file includes");
    static_assert(no_enum, "jumper: a field of this struct is an enum, and a field list has no enum in 0.1. Make the field a std::string, and check its words "
                           "where the struct is used");
    T value{};
    if constexpr (fits && no_enum && named_once) {
        if (const std::unique_ptr<Error> refused = detail::read_json(text, limits, detail::shape_of<T>(), mark, &value)) return *refused;
    }
    return value;
}

/// A JSON value that was read, for a text whose form no struct can give: a list of anything, or an object that may
/// lack any member. It finds a member by a name that the caller knows. It cannot list the names of an object.
///
///     const auto events = jumper::Json::parse(request.body());            // a jumper::Result<jumper::Json>
///     if (!events || events->kind() != jumper::Json::Kind::list) return refuse("the body must be a JSON array");
///     for (std::size_t at = 0; at < events->size(); ++at) {
///         const std::optional<std::string> id = (*events)[at]["event_id"].as_text();
///         if (!id) reject(at, "event_id is required");
///     }
///
/// A Json is a value that never changes. A copy is cheap, and a part of it, such as `events[0]`, keeps the whole alive.
/// It is for reading. To write JSON, describe a struct and call `jumper::to_json`.
class Json {
public:
    enum class Kind : unsigned char { null, boolean, number, text, list, object };

    /// The value `null`.
    Json() noexcept = default;

    /// Reads one value, by rules 1 and 2 at the top. It returns the value, or a jumper::Error with JUMPER-JSON-0006.
    static Result<Json> parse(std::string_view text, JsonLimits limits = {});

    Kind kind() const noexcept;
    /// The items of a list, or the members of an object. 0 for every other kind.
    std::size_t size() const noexcept;
    /// An item of a list, from 0. The value `null` when this is no list, or when it has no such item. It never throws.
    Json operator[](std::size_t index) const noexcept;
    /// A member of an object, by its exact name. When the name comes twice, the last one. The value `null` when this is
    /// no object, or when it has no such member. So an absent member and a member that is `null` read the same.
    Json operator[](std::string_view name) const noexcept;

    /// The value when it is of that kind, and nothing otherwise. Nothing is converted: a text is no number.
    /// `if (order["paid"].as_bool())` asks whether the member is a bool, and is true for `false` too: write
    /// `if (order["paid"].as_bool() == true)`.
    std::optional<bool> as_bool() const noexcept;
    /// A whole number beyond 2 to the power of 53 loses digits in a `double`: read such a number into a struct.
    /// A number that no `double` holds, such as `1E400`, gives nothing.
    std::optional<double> as_number() const noexcept;
    std::optional<std::string> as_text() const;

private:
    std::shared_ptr<const detail::json_node> node_; // Null: the value `null`.
};

namespace codes {
// Each fault carries its facts as details (jumper::Fault::Detail). None of them holds a value that was sent.

/// The text is no JSON by rule 1. Details: `at` (how many bytes of the text come before the place).
inline constexpr Code malformed_json{"JUMPER-JSON-0001"};
/// A value of a kind that its field does not read, by rule 5. Details: `field`, and `rule`: the kind that the field
/// reads, as `bool`, `whole_number`, `number`, `text`, `duration`, `date_time`, `base64`, `list` or `object`. No `field` for
/// the outermost value. A moment in time that the type of its field cannot hold has `date_time` too.
inline constexpr Code wrong_kind{"JUMPER-JSON-0002"};
/// A value that breaks a rule of its field. Details: `field`, and `rule`, as the list writes it: `at_least(1)`.
inline constexpr Code broken_json_rule{"JUMPER-JSON-0003"};
/// A field marked `required` whose member is absent or `null`. Details: `field`, and `rule`: `required`.
inline constexpr Code missing_member{"JUMPER-JSON-0004"};
/// A value sits inside more lists and objects than `JsonLimits::nesting`. Details: `limit`.
inline constexpr Code nested_too_deep{"JUMPER-JSON-0005"};
/// What `from_json` and `Json::parse` return. Its faults are the codes above, and JUMPER-JSON-0007.
inline constexpr Code json_refused{"JUMPER-JSON-0006"};
/// The lists of the text hold more items than `JsonLimits::list_items`. For `Json::parse` the members of objects count
/// too. Details: `limit`.
inline constexpr Code too_many_items{"JUMPER-JSON-0007"};
} // namespace codes

} // namespace jumper

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
