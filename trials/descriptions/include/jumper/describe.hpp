// What a user writes beside a type, and the table that the library reads. C++20. Names no other library.
#pragma once
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace jumper {

// The table. It holds data and a few small functions, so the code that reads it needs no templates.

enum class kind : unsigned char {
    boolean, short_int, normal_int, long_int, long_long_int, unsigned_short, unsigned_int, unsigned_long, unsigned_long_long,
    float_number, double_number, text, duration, object, list, optional
};

struct rule {
    enum class what : unsigned char { min, max, min_time, max_time, not_empty } check;
    std::int64_t bound = 0;  // A time in nanoseconds
};

struct shape;

class rule_list {  // A few rules, kept in place
public:
    constexpr void add(rule r) {
        if (count == all.size()) throw "jumper: a field takes at most four rules";
        all[count++] = r;
    }
    constexpr const rule* begin() const { return all.data(); }
    constexpr const rule* end() const { return all.data() + count; }
    constexpr bool empty() const { return count == 0; }
private:
    std::array<rule, 4> all{};
    std::size_t count = 0;
};

struct member {
    std::string_view name;
    std::string_view text;
    const shape* type;
    void* (*in)(void* object);
    rule_list rules;
    bool secret;
};

struct shape {
    kind what;
    std::string_view type;
    std::span<const member> members{};                             // object
    const shape* inner = nullptr;                                  // list, optional
    std::size_t (*size)(const void*) = nullptr;                    // list, optional: 0 or 1
    void* (*at)(void*, std::size_t) = nullptr;                     // list, optional
    void* (*add)(void*) = nullptr;                                 // list, optional
    void (*clear)(void*) = nullptr;                                // list, optional
    bool (*set_nanoseconds)(void*, std::int64_t) = nullptr;        // duration. False if the unit is too coarse
    std::int64_t (*get_nanoseconds)(const void*) = nullptr;        // duration
};

// What a user writes.

template <class T> struct type {};
struct named { std::string_view name; };
struct secret_t {};
inline constexpr secret_t secret{};
// Each kind of rule has its own type, so a static_assert can say in words that it does not fit a field.
struct number_rule : rule {};
struct time_rule : rule {};
struct content_rule : rule {};
constexpr number_rule min(std::int64_t bound) { return {{rule::what::min, bound}}; }
constexpr number_rule max(std::int64_t bound) { return {{rule::what::max, bound}}; }
constexpr time_rule min(std::chrono::nanoseconds bound) { return {{rule::what::min_time, bound.count()}}; }
constexpr time_rule max(std::chrono::nanoseconds bound) { return {{rule::what::max_time, bound.count()}}; }
inline constexpr content_rule not_empty{{rule::what::not_empty}};

namespace detail {

// Each compiler writes the name of a field or a type in the text of a function that has it as an argument.
#if defined(_MSC_VER)
#define JUMPER_THIS_FUNCTION __FUNCSIG__
#else
#define JUMPER_THIS_FUNCTION __PRETTY_FUNCTION__
#endif
template <auto Pointer> constexpr std::string_view signature_of() { return JUMPER_THIS_FUNCTION; }
template <class T> constexpr std::string_view signature_of_type() { return JUMPER_THIS_FUNCTION; }
#undef JUMPER_THIS_FUNCTION

constexpr bool in_a_name(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || static_cast<unsigned char>(c) > 127;
}

// The last name in a compiler's text, after cutting what every such text ends with.
constexpr std::string_view last_name(std::string_view text, std::size_t tail) {
    text.remove_suffix(tail);
    while (!text.empty() && !in_a_name(text.back())) text.remove_suffix(1);
    std::size_t start = text.size();
    while (start > 0 && in_a_name(text[start - 1])) --start;
    return text.substr(start);
}

struct sample { int xyzzy; };
constexpr std::size_t tail_of(std::string_view text) { return text.size() - (text.rfind("xyzzy") + 5); }
template <auto Pointer> constexpr std::string_view name_of() {
    return last_name(signature_of<Pointer>(), tail_of(signature_of<&sample::xyzzy>()));
}
template <class T> constexpr std::string_view type_name() {
    constexpr std::string_view known = signature_of_type<sample>();
    constexpr std::size_t tail = known.size() - (known.rfind("sample") + 6);
    return last_name(signature_of_type<T>(), tail);
}
template <class P> struct parts;
template <class S, class M> struct parts<M S::*> { using object = S; using member = M; };

// Converts to anything, so it can stand in for each field when we ask how many a struct takes.
struct anything { template <class T> operator T() const { throw "never called"; } };  // Clang wants a body for a type in an unnamed namespace
template <class S, std::size_t... I> constexpr bool takes(std::index_sequence<I...>) {
    return requires { S{(void(I), anything{})...}; };
}

template <auto Pointer> inline constexpr std::string_view name = name_of<Pointer>();  // Worked out once

// What a list says about one field. The type of the field is in the type of the entry.
struct written {
    std::string_view name;
    std::string_view text{};
    rule_list rules{};
    bool secret = false;
};
template <auto Pointer, bool Skipped> struct entry : written {
    static constexpr auto pointer = Pointer;
    static constexpr bool skipped = Skipped;
    using object = typename parts<decltype(Pointer)>::object;
    using value = typename parts<decltype(Pointer)>::member;
};

// Plain loops and arrays. With std::tuple and recursion, this header took most of the compile time.
template <std::size_t N> constexpr bool repeats(const std::array<std::string_view, N>& names) {
    for (std::size_t a = 0; a < N; ++a)
        for (std::size_t b = a + 1; b < N; ++b)
            if (names[a] == names[b]) return true;
    return false;
}

template <class S, class... E> struct list_of { std::array<written, sizeof...(E)> entries; };

template <class T> struct is_list : std::false_type {};
template <class T> struct is_list<std::vector<T>> : std::true_type {};
template <class T> struct is_optional : std::false_type {};
template <class T> struct is_optional<std::optional<T>> : std::true_type {};
template <class T> struct is_duration : std::false_type {};
template <class R, class P> struct is_duration<std::chrono::duration<R, P>> : std::true_type {};

template <class Value, class Option> constexpr bool fits() {
    if constexpr (std::is_same_v<Option, number_rule>) return std::is_arithmetic_v<Value> && !std::is_same_v<Value, bool>;
    else if constexpr (std::is_same_v<Option, time_rule>) return is_duration<Value>::value;
    else if constexpr (std::is_same_v<Option, content_rule>) return std::is_same_v<Value, std::string> || is_list<Value>::value;
    else return true;
}

constexpr void apply(written& e, const char* text) { e.text = text; }
constexpr void apply(written& e, named other) { e.name = other.name; }
constexpr void apply(written& e, secret_t) { e.secret = true; }
constexpr void apply(written& e, rule r) { e.rules.add(r); }

}  // namespace detail

template <auto Pointer, class... Options> consteval auto field(Options... options) {
    using entry = detail::entry<Pointer, false>;
    static_assert((detail::fits<typename entry::value, Options>() && ...),
                  "jumper: this rule does not fit the type of the field. A number takes min(1), a duration min(1s), a string or a list not_empty");
    entry e{{detail::name<Pointer>}};
    (detail::apply(e, options), ...);
    return e;
}

// Says that a field stays out on purpose.
template <auto Pointer> consteval auto skip() { return detail::entry<Pointer, true>{{detail::name<Pointer>}}; }

template <class First, class... Rest> consteval auto fields(First first, Rest... rest) {
    using S = typename First::object;
    constexpr std::size_t listed = 1 + sizeof...(Rest);
    static_assert((std::is_same_v<S, typename Rest::object> && ...), "jumper: every field in one list must belong to the same struct");
    static_assert(std::is_aggregate_v<S>, "jumper: only a plain struct can be described: no constructor, no private field");
    constexpr bool repeated = detail::repeats(std::array{detail::name<First::pointer>, detail::name<Rest::pointer>...});
    static_assert(!repeated, "jumper: a field is listed twice");
    if constexpr (std::is_aggregate_v<S> && !repeated) {
        static_assert(!detail::takes<S>(std::make_index_sequence<listed + 1>{}),
                      "jumper: the struct has a field that is not in its list. Add field<&T::name>(), or skip<&T::name>() to leave it out");
        static_assert(detail::takes<S>(std::make_index_sequence<listed>{}),
                      "jumper: cannot count the fields of this struct. A C array or a reference cannot be described");
    }
    return detail::list_of<S, First, Rest...>{{first, rest...}};
}

template <class T> concept described = requires { describe(type<T>{}); };

namespace detail {

template <class T> struct shape_for { static const shape value; };

template <class S> struct table_for {
    static constexpr auto list = describe(type<S>{});
    template <class Owner, class... E> static constexpr std::size_t count(const list_of<Owner, E...>&) {
        static_assert(std::is_same_v<Owner, S>, "jumper: this list belongs to another struct");
        return (std::size_t{!E::skipped} + ... + 0);
    }
    static constexpr std::size_t size = count(list);
    template <class... E> static constexpr std::array<member, size> make(const list_of<S, E...>& from) {
        std::array<member, size> out{};
        std::size_t n = 0, next = 0;
        (add<E>(out, n, from.entries[next++]), ...);
        return out;
    }
    template <class E> static constexpr void add(std::array<member, size>& out, std::size_t& n, const written& e) {
        if constexpr (!E::skipped)
            out[n++] = {e.name, e.text, &shape_for<typename E::value>::value,
                        [](void* object) -> void* { return &(static_cast<S*>(object)->*E::pointer); }, e.rules, e.secret};
    }
    static const std::array<member, size> members;
};
template <class S> constinit const std::array<member, table_for<S>::size> table_for<S>::members = table_for<S>::make(table_for<S>::list);

template <class T> constexpr shape make_shape() {
    if constexpr (std::is_same_v<T, bool>) return {.what = kind::boolean, .type = "bool"};
    else if constexpr (std::is_same_v<T, short>) return {.what = kind::short_int, .type = "short"};
    else if constexpr (std::is_same_v<T, int>) return {.what = kind::normal_int, .type = "int"};
    else if constexpr (std::is_same_v<T, long>) return {.what = kind::long_int, .type = "long"};
    else if constexpr (std::is_same_v<T, long long>) return {.what = kind::long_long_int, .type = "long long"};
    else if constexpr (std::is_same_v<T, unsigned short>) return {.what = kind::unsigned_short, .type = "unsigned short"};
    else if constexpr (std::is_same_v<T, unsigned>) return {.what = kind::unsigned_int, .type = "unsigned"};
    else if constexpr (std::is_same_v<T, unsigned long>) return {.what = kind::unsigned_long, .type = "unsigned long"};
    else if constexpr (std::is_same_v<T, unsigned long long>) return {.what = kind::unsigned_long_long, .type = "unsigned long long"};
    else if constexpr (std::is_same_v<T, float>) return {.what = kind::float_number, .type = "float"};
    else if constexpr (std::is_same_v<T, double>) return {.what = kind::double_number, .type = "double"};
    else if constexpr (std::is_same_v<T, std::string>) return {.what = kind::text, .type = "string"};
    else if constexpr (is_duration<T>::value) {
        using std::chrono::nanoseconds;
        return {.what = kind::duration, .type = "duration",
                .set_nanoseconds = [](void* p, std::int64_t n) {
                    const auto value = std::chrono::duration_cast<T>(nanoseconds{n});
                    if (std::chrono::duration_cast<nanoseconds>(value).count() != n) return false;
                    *static_cast<T*>(p) = value;
                    return true;
                },
                .get_nanoseconds = [](const void* p) { return std::int64_t{std::chrono::duration_cast<nanoseconds>(*static_cast<const T*>(p)).count()}; }};
    } else if constexpr (is_list<T>::value) {
        using item = typename T::value_type;
        static_assert(!std::is_same_v<item, bool>, "jumper: a std::vector<bool> has no items to point at. Use another type");
        return {.what = kind::list, .type = "list", .inner = &shape_for<item>::value,
                .size = [](const void* p) { return static_cast<const T*>(p)->size(); },
                .at = [](void* p, std::size_t i) -> void* { return &(*static_cast<T*>(p))[i]; },
                .add = [](void* p) -> void* { return &static_cast<T*>(p)->emplace_back(); },
                .clear = [](void* p) { static_cast<T*>(p)->clear(); }};
    } else if constexpr (is_optional<T>::value) {
        return {.what = kind::optional, .type = "optional", .inner = &shape_for<typename T::value_type>::value,
                .size = [](const void* p) { return std::size_t{static_cast<const T*>(p)->has_value()}; },
                .at = [](void* p, std::size_t) -> void* { return &**static_cast<T*>(p); },
                .add = [](void* p) -> void* { return &static_cast<T*>(p)->emplace(); },
                .clear = [](void* p) { static_cast<T*>(p)->reset(); }};
    } else {
        static_assert(described<T>, "jumper: this type has no field list. Write describe(jumper::type<T>) beside it, before its first use");
        if constexpr (described<T>) return {.what = kind::object, .type = type_name<T>(), .members = table_for<T>::members};
    }
}
template <class T> constinit const shape shape_for<T>::value = make_shape<T>();

}  // namespace detail

template <class T> const shape& shape_of() { return detail::shape_for<T>::value; }

}  // namespace jumper
