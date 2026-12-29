// Form C: the pattern is in the angle brackets, and the first message carries the name of the parameter.
#pragma once
#include "common.hpp"

namespace trial {

// Where the parameter in braces with this number (from 1) begins, and how long its name is.
struct found_name {
    std::size_t start = 0, length = 0;
};
constexpr found_name find_name(std::string_view pattern, std::size_t number) noexcept {
    std::size_t seen = 0;
    for (std::size_t at = 0; at < pattern.size(); ++at) {
        if (pattern[at] != '{') continue;
        if (++seen != number) continue;
        std::size_t end = at + 1;
        while (end < pattern.size() && pattern[end] != '}') ++end;
        return {at + 1, end - at - 1};
    }
    return {};
}
template <text Pattern, std::size_t Number> constexpr auto name_of() noexcept {
    constexpr found_name found = find_name(Pattern.view(), Number);
    char letters[found.length + 1]{};
    for (std::size_t at = 0; at < found.length; ++at) letters[at] = Pattern.letters[found.start + at];
    return text<found.length + 1>(letters);
}
// Never defined. Its name, with the name of the parameter, is the compiler's message.
template <text Name> struct the_handler_takes_no_value_for_the_parameter_in_braces;
template <std::size_t Place> struct this_value_of_the_handler_has_no_parameter_in_braces;

template <class C> class NamedRoutes {
public:
    template <text Pattern, class F> void route(F) {
        constexpr std::size_t braces = braces_in(Pattern.view()), values = handler<F>::path_values;
        if constexpr (braces > values) {
            static_cast<void>(sizeof(the_handler_takes_no_value_for_the_parameter_in_braces<name_of<Pattern, values + 1>()>));
            static_assert(braces <= values, "jumper: a handler takes one std::string or one whole number for each parameter in braces, in the order of the pattern");
        }
    }
};

} // namespace trial
