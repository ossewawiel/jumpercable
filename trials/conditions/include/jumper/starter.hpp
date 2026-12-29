// What a module file and a starter file include. C++20. A condition is plain data here. The code that decides is in src/.
#pragma once
#include <cstddef>
#include <source_location>
#include <type_traits>
#include <typeinfo>

namespace jumper {

template <class T> struct type {};     // Stands for T, also when T is only declared
template <class... D> struct deps {};  // What a constructor takes

namespace detail {
template <class T> inline const std::type_info* identity = &typeid(type<T>);  // Its address is the identity of T. See trial 2.
using type_id = const std::type_info* const*;
template <class T> inline constexpr bool plain = std::is_same_v<T, std::remove_cvref_t<std::remove_pointer_t<T>>>;
template <class> inline constexpr bool never = false;
struct List;
}  // namespace detail

struct Condition {
    enum class Asks : unsigned char { property, present, missing, starter };
    Asks asks;
    const char* text = nullptr;   // The key, or the name of the starter
    const char* value = nullptr;  // The wanted value, or null for "anything but false"
    bool unset_too = false;
    detail::type_id type = nullptr;
};
struct Property : Condition {
    constexpr Property is(const char* wanted) const { auto p = *this; p.value = wanted; return p; }
    constexpr Property or_unset() const { auto p = *this; p.unset_too = true; return p; }
};
constexpr Property property(const char* key) { return {{Condition::Asks::property, key}}; }  // Set, and not "false"
constexpr Condition starter(const char* name) { return {Condition::Asks::starter, name}; }   // In the list in main, and active
template <class T> constexpr Condition present() {  // Another component gives a T
    static_assert(detail::plain<T>, "write the plain type in present<...>, without &, * or const");
    return {Condition::Asks::present, nullptr, nullptr, false, &detail::identity<T>};
}
template <class T> constexpr Condition missing() {  // No other component gives a T
    static_assert(detail::plain<T>, "write the plain type in missing<...>, without &, * or const");
    return {Condition::Asks::missing, nullptr, nullptr, false, &detail::identity<T>};
}

namespace detail {

inline constexpr std::size_t whole_starter = static_cast<std::size_t>(-1);

// Fills the list. Every function is in src/, so a module file compiles no code that works on the list.
class Writer {
public:
    Writer(List& list, std::size_t starter) : list_(&list), starter_(starter) {}
    std::size_t row(type_id self, const type_id* needs, std::size_t count, std::source_location at);
    void gives(std::size_t row, type_id what);
    void when(std::size_t row, const Condition& condition);
    void order(const char* first, const char* second);  // Null stands for this starter

    template <class C, class... D> std::size_t add(std::source_location at) {
        constexpr bool plain_types = (plain<C> && ... && plain<D>);
        constexpr bool fits = std::is_constructible_v<C, D&...>;
        static_assert(plain_types, "write the plain type here, without &, * or const");
        static_assert(!plain_types || fits, "the listed dependencies do not match a constructor of this component");
        const type_id needs[] = {&identity<D>..., nullptr};
        return row(&identity<C>, needs, sizeof...(D), at);
    }
    template <class C, class I> void as(std::size_t row) {
        constexpr bool fits = plain<I> && std::is_convertible_v<C*, std::remove_reference_t<I>*>;
        static_assert(fits, "this component is not an I. In .as<I>(), I must be a public base class of the component");
        if constexpr (fits) gives(row, &identity<I>);
    }
    template <class... X> void when_all(std::size_t row, const X&... conditions) {
        constexpr bool fits = sizeof...(X) > 0 && (std::is_convertible_v<const X&, const Condition&> && ...);
        static_assert(fits, "write a condition here: jumper::property(\"key\"), jumper::present<T>(), jumper::missing<T>() or jumper::starter(\"name\")");
        if constexpr (fits) (when(row, conditions), ...);
    }

private:
    List* list_;
    std::size_t starter_;
};

}  // namespace detail

// A user's component. It is always there.
template <class C> class Added {
public:
    Added(detail::Writer to, std::size_t row) : to_(to), row_(row) {}
    template <class I> Added as() { to_.template as<C, I>(row_); return *this; }
    template <class... X> Added when(X...) {
        static_assert(detail::never<C>, "a user's own component is always there. Put it into a jumper::Starter of your own to give it a condition");
        return *this;
    }
private:
    detail::Writer to_;
    std::size_t row_;
};

// A starter's component. It is there when the starter is active and all its own conditions hold.
template <class C> class Part {
public:
    Part(detail::Writer to, std::size_t row) : to_(to), row_(row) {}
    template <class I> Part as() { to_.template as<C, I>(row_); return *this; }
    template <class... X> Part when(X... conditions) { to_.when_all(row_, conditions...); return *this; }
private:
    detail::Writer to_;
    std::size_t row_;
};

class Registry {  // What a user's module receives
public:
    explicit Registry(detail::List& list) : to_(list, detail::whole_starter) {}
    template <class C, class... D> Added<C> add(deps<D...> = {}, std::source_location at = std::source_location::current()) {
        return {to_, to_.template add<C, D...>(at)};
    }
private:
    detail::Writer to_;
};

class Parts {  // What a starter receives
public:
    Parts(detail::List& list, std::size_t starter) : to_(list, starter) {}
    template <class C, class... D> Part<C> add(deps<D...> = {}, std::source_location at = std::source_location::current()) {
        return {to_, to_.template add<C, D...>(at)};
    }
    // C is the default I. It steps aside when something else gives an I, or another C.
    template <class I, class C = I, class... D> Part<C> add_default(deps<D...> = {}, std::source_location at = std::source_location::current()) {
        Part<C> part{to_, to_.template add<C, D...>(at)};
        if constexpr (!std::is_same_v<I, C>) part.template as<I>().when(missing<I>());
        return part.when(missing<C>());
    }
    template <class... X> Parts& when(X... conditions) { to_.when_all(detail::whole_starter, conditions...); return *this; }  // For the whole starter
    // Two starters have a default for one type: who goes first? The other one need not be in the program.
    Parts& yields_to(const char* starter) { to_.order(starter, nullptr); return *this; }
    Parts& wins_over(const char* starter) { to_.order(nullptr, starter); return *this; }
private:
    detail::Writer to_;
};

using Module = void (*)(Registry&);

struct Starter {
    const char* name;
    void (*describe)(Parts&);
    std::source_location at;
    constexpr Starter(const char* n, void (*d)(Parts&), std::source_location a = std::source_location::current()) : name(n), describe(d), at(a) {}
};

}  // namespace jumper
