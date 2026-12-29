// How the library names a type: by the address of one variable, and with the text that the compiler prints for it.
// Nothing here is called by a user, except jumper::type.
#pragma once

#include <cstddef>
#include <string_view>
#include <type_traits>

// A name in this header may be the same as a global name in the user's file. That is no fault, so the compiler stays quiet about it here.
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(push)
#pragma warning(disable : 4456 4457 4458 4459)
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wshadow"
#endif

namespace jumper {

/// Stands for T where no value of T is wanted, for example in `describe(jumper::type<Order>)`. T may be only declared.
template <class T> struct type {};

namespace detail {

// Each compiler writes the name of a type into the text of a function that has it as an argument.
#if defined(__clang__) || defined(__GNUC__)
#define JUMPER_DETAIL_THIS_FUNCTION __PRETTY_FUNCTION__
#else
#define JUMPER_DETAIL_THIS_FUNCTION __FUNCSIG__
#endif
template <class T> constexpr std::string_view text_with_type() noexcept { return JUMPER_DETAIL_THIS_FUNCTION; }
template <auto Pointer> constexpr std::string_view text_with_member() noexcept { return JUMPER_DETAIL_THIS_FUNCTION; }
#undef JUMPER_DETAIL_THIS_FUNCTION

// "shop::Orders", also for a type that is only declared. The text is for people and for reports. It is never the identity.
template <class T> constexpr std::string_view type_name() noexcept {
    constexpr std::string_view known_text = text_with_type<int>();
    constexpr std::size_t before = known_text.rfind("int");
    constexpr std::size_t after = known_text.size() - before - 3;
    std::string_view found = text_with_type<T>();
    found.remove_prefix(before);
    found.remove_suffix(after);
    for (const std::string_view word : {std::string_view{"struct "}, std::string_view{"class "}, std::string_view{"union "}})
        if (found.substr(0, word.size()) == word) found.remove_prefix(word.size());
    return found;
}

// The identity of T is the address of this variable. A name is not safe: two files may each have a private class with one name
// (trial 2). The variable is not const, because a linker may fold equal constants into one.
struct type_record {
    std::string_view name;
};
template <class T> inline constinit type_record identity{type_name<T>()};
using type_id = const type_record*;

// One for each program or shared library. Two different addresses in one application mean that a module sits in a shared
// library, where `identity` no longer names one type (D-42).
inline constinit char image_mark{};

// A text that the library keeps as a pointer, so it must live as long as the program: a string literal, or an array with
// static storage. The constructor runs while the file compiles, and the compiler refuses the address of a local array there.
// So `char key[] = "a"; jumper::property(key);` inside a function does not compile.
class text_in_quotes {
public:
    template <std::size_t N> consteval text_in_quotes(const char (&text)[N]) noexcept : text_(text) {}
    constexpr const char* get() const noexcept { return text_; }

private:
    const char* text_;
};

// True for `Store`. False for `Store&`, `const Store` and `Store*`.
template <class T> inline constexpr bool plain = std::is_same_v<T, std::remove_cv_t<std::remove_pointer_t<std::remove_reference_t<T>>>>;

// Always false, and it depends on T. A static_assert on it fires only when the function is used.
template <class...> inline constexpr bool never = false;

} // namespace detail
} // namespace jumper

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
