// Trial 7, part 1: which form of a route gives the best first message for WEB-01? Throwaway code.
#pragma once
#include <cstddef>
#include <string>
#include <string_view>
#include <type_traits>

namespace trial {

constexpr std::size_t braces_in(std::string_view pattern) noexcept {
    std::size_t count = 0;
    for (const char letter : pattern) count += letter == '{';
    return count;
}
template <class A> inline constexpr bool is_path_value = std::is_same_v<A, std::string> || (std::is_integral_v<A> && !std::is_same_v<A, bool>);
template <class F> struct handler;
template <class C, class R, class... A> struct handler<R (C::*)(A...)> {
    static constexpr std::size_t path_values = (std::size_t{is_path_value<std::remove_cvref_t<A>>} + ... + 0);
};

// ---- Form A: the pattern is an argument. Its constructor runs while the file compiles, as jumper::detail::log_message does.
void the_handler_takes_no_value_for_the_1st_parameter_in_braces(); // Never defined. Its name is the compiler's message.
void the_handler_takes_no_value_for_the_2nd_parameter_in_braces();
void the_1st_value_of_the_handler_has_no_parameter_in_braces();
void the_2nd_value_of_the_handler_has_no_parameter_in_braces();
template <class F> class pattern_for {
public:
    template <std::size_t N> consteval pattern_for(const char (&text)[N]) : text_(text, N - 1) {
        const std::size_t braces = braces_in(text_), values = handler<F>::path_values;
        if (braces > values && values == 0) the_handler_takes_no_value_for_the_1st_parameter_in_braces();
        if (braces > values && values == 1) the_handler_takes_no_value_for_the_2nd_parameter_in_braces();
        if (values > braces && braces == 0) the_1st_value_of_the_handler_has_no_parameter_in_braces();
        if (values > braces && braces == 1) the_2nd_value_of_the_handler_has_no_parameter_in_braces();
    }
private:
    std::string_view text_;
};

// ---- Form B: the pattern is in the angle brackets, so a static_assert can read it.
template <std::size_t N> struct text {
    char letters[N]{};
    consteval text(const char (&from)[N]) noexcept {
        for (std::size_t at = 0; at < N; ++at) letters[at] = from[at];
    }
    constexpr std::string_view view() const noexcept { return {letters, N - 1}; }
};
// The name of the parameter in braces with this number, as a type, so that the compiler prints it.
template <text Pattern, std::size_t Number> struct parameter_in_braces {};
template <class Parameter> inline constexpr bool handler_takes_a_value_for = false;

template <class C> class Routes {
public:
    template <class F> void get(pattern_for<std::type_identity_t<F>>, F) {} // form A
    template <text Pattern, class F> void route(F) {                       // form B
        constexpr std::size_t braces = braces_in(Pattern.view()), values = handler<F>::path_values;
        static_assert(!(braces > values && values == 0) || handler_takes_a_value_for<parameter_in_braces<Pattern, 1>>,
                      "jumper: the handler takes no value for the 1st parameter in braces of the pattern. A handler takes one std::string or one whole number for each parameter in braces, in the order of the pattern");
        static_assert(!(braces > values && values == 1) || handler_takes_a_value_for<parameter_in_braces<Pattern, 2>>,
                      "jumper: the handler takes no value for the 2nd parameter in braces of the pattern. A handler takes one std::string or one whole number for each parameter in braces, in the order of the pattern");
        static_assert(!(values > braces && braces == 0),
                      "jumper: the 1st std::string or whole number that the handler takes has no parameter in braces in the pattern. Write the pattern with braces: \"GET /orders/{id}\"");
        static_assert(!(values > braces && braces == 1),
                      "jumper: the 2nd std::string or whole number that the handler takes has no parameter in braces in the pattern. Write the pattern with braces: \"GET /orders/{id}/lines/{line}\"");
    }
};

struct Order {};
class Api {
public:
    Order find(long long id);
    Order line(long long id, int line);
    Order all();
};

} // namespace trial
