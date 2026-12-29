// jumper-telemetry, a part that only the library needs: the checked names, the value of an attribute, and what
// stands behind `Telemetry::span`. <jumper/telemetry/telemetry.hpp> includes this header. Nothing here is for a
// program to name.
#pragma once

#include <jumper/async/async.hpp>
#include <jumper/base/error.hpp>

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <type_traits>
#include <utility>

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
struct telemetry_state; // What the telemetry of one application is made from. Only the library sees inside.
struct counter_state;
struct histogram_state;
struct span_state;
void telemetry_parts(StarterRegistry& starter);

void the_name_of_a_span_is_not_empty(); // Never defined. Its name is the compiler's message.
void the_name_of_an_attribute_starts_with_a_letter_and_has_letters_digits_dots_and_underscores();
void the_name_of_an_instrument_starts_with_a_letter_and_has_letters_digits_and_the_marks_underscore_dot_dash_and_slash();
void the_name_of_an_instrument_has_at_most_255_characters();
void a_unit_has_at_most_63_characters_and_no_space();
void the_type_of_an_error_is_one_word_of_letters_digits_dots_dashes_and_underscores();

constexpr bool is_a_letter(char letter) noexcept { return (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z'); }
constexpr bool is_a_digit(char letter) noexcept { return letter >= '0' && letter <= '9'; }

// The name of a span: a text in quotes, so that it is the same for every call (D-75).
class span_name {
public:
    template <std::size_t N> consteval span_name(const char (&text)[N]) : text_(text, N - 1) {
        if (text_.empty()) the_name_of_a_span_is_not_empty();
    }
    constexpr std::string_view text() const noexcept { return text_; }

private:
    std::string_view text_;
};

// The name of an attribute: `shop.channel`.
class attribute_name {
public:
    template <std::size_t N> consteval attribute_name(const char (&text)[N]) : text_(text, N - 1) {
        if (text_.empty() || !is_a_letter(text_.front())) the_name_of_an_attribute_starts_with_a_letter_and_has_letters_digits_dots_and_underscores();
        for (const char letter : text_)
            if (!is_a_letter(letter) && !is_a_digit(letter) && letter != '.' && letter != '_')
                the_name_of_an_attribute_starts_with_a_letter_and_has_letters_digits_dots_and_underscores();
    }
    constexpr std::string_view text() const noexcept { return text_; }

private:
    std::string_view text_;
};

// The name of a counter or of a histogram, by OpenTelemetry's rule: `shop.orders.placed`.
class instrument_name {
public:
    template <std::size_t N> consteval instrument_name(const char (&text)[N]) : text_(text, N - 1) {
        if (text_.empty() || !is_a_letter(text_.front()))
            the_name_of_an_instrument_starts_with_a_letter_and_has_letters_digits_and_the_marks_underscore_dot_dash_and_slash();
        for (const char letter : text_)
            if (!is_a_letter(letter) && !is_a_digit(letter) && letter != '_' && letter != '.' && letter != '-' && letter != '/')
                the_name_of_an_instrument_starts_with_a_letter_and_has_letters_digits_and_the_marks_underscore_dot_dash_and_slash();
        if (text_.size() > 255) the_name_of_an_instrument_has_at_most_255_characters();
    }
    constexpr std::string_view text() const noexcept { return text_; }

private:
    std::string_view text_;
};

// A unit, as UCUM writes it: `s`, `By`, `{order}`.
class unit_name {
public:
    template <std::size_t N> consteval unit_name(const char (&text)[N]) : text_(text, N - 1) {
        if (text_.size() > 63) a_unit_has_at_most_63_characters_and_no_space();
        for (const char letter : text_)
            if (letter <= ' ' || letter > '~') a_unit_has_at_most_63_characters_and_no_space();
    }
    constexpr std::string_view text() const noexcept { return text_; }

private:
    std::string_view text_;
};

// What `Span::fail` takes: a word that is the same for every failure of one kind, `out_of_stock`.
class error_type {
public:
    template <std::size_t N> consteval error_type(const char (&text)[N]) : text_(text, N - 1) {
        if (text_.empty()) the_type_of_an_error_is_one_word_of_letters_digits_dots_dashes_and_underscores();
        for (const char letter : text_)
            if (!is_a_letter(letter) && !is_a_digit(letter) && letter != '.' && letter != '-' && letter != '_')
                the_type_of_an_error_is_one_word_of_letters_digits_dots_dashes_and_underscores();
    }
    constexpr std::string_view text() const noexcept { return text_; }

private:
    std::string_view text_;
};

// The value of an attribute, as the library takes it. A text is a view: the library copies it before the call returns.
struct attribute_value {
    enum class value_kind : unsigned char { whole, natural, real, truth, text };
    value_kind kind = value_kind::text;
    long long whole = 0;
    unsigned long long natural = 0;
    double real = 0;
    std::string_view text{};
};
template <class V>
inline constexpr bool is_attribute_value =
    (std::is_arithmetic_v<V> && !std::is_same_v<V, wchar_t> && !std::is_same_v<V, char8_t> && !std::is_same_v<V, char16_t> && !std::is_same_v<V, char32_t> &&
     !std::is_same_v<V, char>) ||
    (std::is_convertible_v<const V&, std::string_view> && !std::is_null_pointer_v<V>);
template <class V> attribute_value attribute_value_of(const V& value) noexcept {
    attribute_value out;
    if constexpr (std::is_same_v<V, bool>) {
        out.kind = attribute_value::value_kind::truth;
        out.natural = value ? 1 : 0;
    } else if constexpr (std::is_floating_point_v<V>) {
        out.kind = attribute_value::value_kind::real;
        out.real = static_cast<double>(value);
    } else if constexpr (std::is_integral_v<V> && std::is_signed_v<V>) {
        out.kind = attribute_value::value_kind::whole;
        out.whole = static_cast<long long>(value);
    } else if constexpr (std::is_integral_v<V>) {
        out.kind = attribute_value::value_kind::natural;
        out.natural = static_cast<unsigned long long>(value);
    } else if constexpr (std::is_pointer_v<V>) { // A `const char*` may be null.
        out.text = value ? std::string_view(value) : std::string_view();
    } else if constexpr (std::is_convertible_v<const V&, std::string_view>) {
        out.text = std::string_view(value);
    }
    return out;
}

// What `Counter::add` adds for `by`: nothing for a number below zero, because a counter only grows.
template <class N> constexpr std::uint64_t counted(N by) noexcept {
    constexpr bool is_a_count = std::is_integral_v<N> && !std::is_same_v<N, bool>;
    static_assert(is_a_count, "jumper: a counter counts whole things: placed.add(3). For 2.5 of something, record it in a histogram");
    if constexpr (is_a_count) return by > 0 ? static_cast<std::uint64_t>(by) : 0;
    else return 0;
}

// Takes any argument, and is the worst match for each: a function with these parameters catches what no other takes.
struct anything {
    template <class T> constexpr anything(const T&) noexcept {}
};

template <class R> inline constexpr bool is_a_pool_call = false; // What `jumper::blocking` gives.
template <class R> inline constexpr bool is_a_pool_call<pool_call<R>> = true;

// One span that runs. It begins in the constructor and ends in the destructor.
class span_scope {
public:
    span_scope(telemetry_state& telemetry, span_name name);                  // Around plain code: the new span is in use on this thread until the scope ends.
    span_scope(telemetry_state& telemetry, span_name name, task_base& work); // Around a task: the task runs under the new span.
    ~span_scope();
    span_scope(const span_scope&) = delete;
    span_scope& operator=(const span_scope&) = delete;
    // Inside a `catch`: the exception that is handled there makes the span an error, unless it is a jumper::Cancelled.
    void failed_by_what_is_caught() noexcept;

private:
    span_state* span_;
};
// The body is here and not in the library, because `T` is a type of the program.
template <class T> Task<T> in_span(telemetry_state& telemetry, span_name name, Task<T> work) {
    span_scope here(telemetry, name, work.promise());
    try {
        co_return co_await std::move(work);
    } catch (...) {
        here.failed_by_what_is_caught();
        throw;
    }
}
} // namespace detail

} // namespace jumper

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
