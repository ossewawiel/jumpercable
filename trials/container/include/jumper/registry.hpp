// What a module file includes: the list of components. C++20. The code that reads the list is in src/, and it has no templates.
#pragma once
#include <cstddef>
#include <source_location>
#include <type_traits>
#include <typeinfo>
#include <utility>

namespace jumper {

template <class T> struct type {};               // Stands for T, also when T is only declared
template <class... D> struct deps {};            // What a constructor takes, in the same order
template <class Tag, class T> struct tagged {};  // Inside deps: the T that was added with .tag<Tag>()

class Registry;

namespace detail {

// The address of this variable is the identity of T. A name or a type_info can be equal for two private classes in two files. The variable is
// not const, because a linker may fold equal constants into one.
template <class T> inline const std::type_info* identity = &typeid(type<T>);
using type_id = const std::type_info* const*;

struct type_ref {
    type_id id;
    type_id tag;  // Or null
};

template <class D> struct need {
    using object = D;
    static type_ref ref() { return {&identity<D>, nullptr}; }
};
template <class Tag, class T> struct need<tagged<Tag, T>> {
    using object = T;
    static type_ref ref() { return {&identity<T>, &identity<Tag>}; }
};
template <class D> using object_of = typename need<D>::object;

template <class T> inline constexpr bool plain = std::is_same_v<T, std::remove_cvref_t<std::remove_pointer_t<T>>>;
template <class> inline constexpr bool never = false;

struct component {
    type_ref self;
    const type_ref* needs;
    std::size_t count;
    void* (*make)(void* const* needs);
    void (*destroy)(void* object);
    std::source_location at;
    type_id default_for;  // Null for a user component
};

template <class C, class... D, std::size_t... I> void* make(void* const* needs, std::index_sequence<I...>) {
    static_cast<void>(needs);
    return new C(*static_cast<D*>(needs[I])...);
}

}  // namespace detail

// What add() returns, to say more about the component.
template <class C> class Added {
public:
    template <class I> Added as();   // Also gives the component to whoever needs an I
    template <class Tag> Added tag();  // Tells it apart from another component of the same type
private:
    friend class Registry;
    Added(Registry& registry, std::size_t index) : registry_(&registry), index_(index) {}
    Registry* registry_;
    std::size_t index_;
};

class Registry {
public:
    Registry();
    ~Registry();
    Registry(const Registry&) = delete;
    Registry& operator=(const Registry&) = delete;

    template <class C, class... D> Added<C> add(deps<D...> = {}, std::source_location at = std::source_location::current()) {
        return put<C, D...>(at, nullptr);
    }
    // For a starter: C is the default I. It steps aside when the user adds an I, or another C.
    template <class I, class C = I, class... D> Added<C> add_default(deps<D...> = {}, std::source_location at = std::source_location::current()) {
        auto added = put<C, D...>(at, &detail::identity<I>);
        if constexpr (!std::is_same_v<I, C>) added.template as<I>();
        return added;
    }
    template <class T> T& get() {
        static_assert(detail::never<T>, "components are not looked up by type. Name it in jumper::deps<...>, and take it in the constructor");
    }

    struct Nodes;
    const Nodes& nodes() const { return *nodes_; }

private:
    template <class> friend class Added;

    template <class C, class... D> Added<C> put(std::source_location at, detail::type_id default_for) {
        // One mistake gives one sentence, so each check waits for the ones before it.
        constexpr bool names = (detail::plain<C> && ... && detail::plain<detail::object_of<D>>);
        constexpr bool real = !std::is_abstract_v<C>;
        constexpr bool fits = std::is_constructible_v<C, detail::object_of<D>&...>;
        static_assert(names, "write the plain type here, without &, * or const. The constructor still takes a reference");
        static_assert(!names || real, "an abstract class cannot be built. Add the class that implements it, then .as<TheAbstractClass>()");
        static_assert(!names || !real || fits, "the listed dependencies do not match a constructor of this component. "
                                               "Write jumper::deps<...> with the types that the constructor takes by reference, in the same order");
        if constexpr (names && real && fits) {
            const detail::type_ref needs[] = {detail::need<D>::ref()..., {}};
            return {*this, record({detail::need<C>::ref(), needs, sizeof...(D),
                [](void* const* a) { return detail::make<C, detail::object_of<D>...>(a, std::index_sequence_for<D...>{}); },
                [](void* p) { delete static_cast<C*>(p); }, at, default_for})};
        } else {
            return {*this, 0};
        }
    }
    std::size_t record(const detail::component&);
    void provide(std::size_t index, detail::type_ref, void* (*cast)(void*));
    void mark(std::size_t index, detail::type_id tag);
    Nodes* nodes_;
};

template <class C> template <class I> Added<C> Added<C>::as() {
    constexpr bool plain = detail::plain<I>;
    constexpr bool fits = std::is_convertible_v<C*, std::remove_reference_t<I>*>;
    static_assert(plain, "write the plain type in .as<...>(), without &, * or const");
    static_assert(!plain || fits, "this component is not an I. In .as<I>(), I must be a public base class of the component");
    if constexpr (plain && fits) registry_->provide(index_, detail::need<I>::ref(), [](void* p) -> void* { return static_cast<I*>(static_cast<C*>(p)); });
    return *this;
}
template <class C> template <class Tag> Added<C> Added<C>::tag() {
    registry_->mark(index_, &detail::identity<Tag>);
    return *this;
}

}  // namespace jumper
