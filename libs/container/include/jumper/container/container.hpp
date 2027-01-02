// jumper-container: the list of components. One include for the module (AG-05).
// Contracts: CTR-01 to CTR-08, CTR-10, CTR-11, APP-05, APP-06. CTR-09 is not in 0.1.
//
// A module is a function that lists components (P-01). Nothing registers itself, and nothing is looked up by type.
//
//     void orders(jumper::Registry& app) {
//         app.settings<OrderSettings>("orders");                            // a struct with a field list, bound to a prefix
//         app.add<SqlStore>(jumper::deps<Clock>{}).as<Store>();             // SqlStore(Clock&), also given as a Store
//         app.add<Orders>(jumper::deps<Store, OrderSettings>{});            // Orders(Store&, const OrderSettings&)
//     }
//     int main(int argc, char** argv) { return jumper::run(argc, argv, orders); }       // <jumper/app/app.hpp>
//
// Rules:
//   - `jumper::deps<...>` names what the constructor takes, in the same order, as plain types: `Store`, not `Store&`.
//     A list that does not match a constructor does not compile (CTR-11).
//   - A component arrives by reference and lives until the application stops. Keep the reference. A constructor that takes
//     a component by value does not compile.
//   - A struct with a field list arrives as `const T&`, or by value. The file that adds a component which takes such a
//     struct includes its field list. Without the list the start reports JUMPER-BASE-0003, and names that file.
//   - Every component whose conditions hold is built when the application starts, also one that nobody needs.
//   - The order of the lines, of the modules and of the starters never changes the result (CTR-01, APP-05). The components
//     are built in the order of their needs. Two components that do not need each other are built in the order of their
//     class names, so the order is the same in every run and after every change of the list. Two components of one
//     class are built in the order of their tags, and then of the places in the source where they were added.
//   - A component that must only come after another one, and never calls it, lists it in `deps` and takes it without a
//     name: `Reports(Store& store, Migrations&)`. The need alone puts it later, in the build and in each phase.
//   - A missing component, two candidates for one need and a cycle are found together when the application starts, or by
//     `--jumper-check`, before anything is built (CTR-02 to CTR-05).
//   - Constructors and start functions run on the thread that starts the application, one at a time. A component with a
//     thread of its own guards its own data.
//   - Every application also has: `jumper::Logger` (one for each component that asks), `jumper::Logs`, `jumper::Config`,
//     `jumper::Events`, `jumper::Availability` and `jumper::Clock`.
#pragma once

#include <jumper/base/error.hpp>
#include <jumper/base/type.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <source_location>
#include <string_view>
#include <type_traits>
#include <typeinfo>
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

/// What a constructor takes, as plain types in the order of the constructor: `jumper::deps<Store, Clock>{}`.
/// Besides a plain type, an entry may be `jumper::tagged<Tag, T>` or `jumper::All<T>`.
template <class... D> struct deps {};

/// Inside `deps`: the T that was added with `.tag<Tag>()`. The constructor still takes a `T&`.
template <class Tag, class T> struct tagged {};

/// When the start and stop functions of a component run. Start runs from `infrastructure` to `serving`, and stop runs back
/// (APP-02). Inside one phase a component starts after the components that it needs, and stops before them.
/// A need is stronger than a phase: a component never starts before a component that it needs, and never stops after it.
enum class Phase : unsigned char {
    infrastructure, ///< Logs and telemetry: first up, last down.
    resources,      ///< Pools and clients.
    application,    ///< The default: the program's own components and its startup tasks.
    serving,        ///< What takes traffic: last up, first down.
};

namespace detail {

// From <jumper/base/describe.hpp>. A file that adds settings includes that header anyway, for the field list of its struct.
struct shape;
struct list_mark;
template <class T> const shape& shape_of() noexcept;
template <class T> consteval list_mark mark_of();
template <class T> consteval std::uint64_t settings_mark() {
    if constexpr (requires { describe(type<T>{}); }) return mark_of<T>().value;
    else return 0;
}

template <class R> R never_returns(); // Never defined. For a function that only exists to say what to write instead.

struct all_items {
    void* const* first = nullptr; // Each one points at a T.
    std::size_t count = 0;
};

} // namespace detail

/// Every component that gives a T. Write `jumper::All<Check>` in `deps`, and take a `jumper::All<Check>` by value in the
/// constructor. It is a view: copy it freely, and use it while the application lives. It may be empty.
///
///     for (Check& check : checks) check.run();
///
/// The order is the order in which the components were built: by their needs, then by class name, by tag and by the place
/// in the source. It is the same in every run, and it carries no meaning. Where the order matters, T has a function that
/// gives a number, and the class that takes the `All<T>` sorts by it. Spring's `@Order` has no other form here.
template <class T> class All {
public:
    class iterator {
    public:
        T& operator*() const noexcept { return *static_cast<T*>(*at_); }
        iterator& operator++() noexcept {
            ++at_;
            return *this;
        }
        friend bool operator==(const iterator& left, const iterator& right) noexcept { return left.at_ == right.at_; }

    private:
        friend class All;
        explicit iterator(void* const* at) noexcept : at_(at) {}
        void* const* at_;
    };
    iterator begin() const noexcept { return iterator{items_.first}; }
    iterator end() const noexcept { return iterator{items_.first + items_.count}; }
    std::size_t size() const noexcept { return items_.count; }
    bool empty() const noexcept { return items_.count == 0; }

    explicit All(detail::all_items items) noexcept : items_(items) {} // For the container.

private:
    detail::all_items items_;
};

namespace detail {

// ---- One entry of `deps`: what is looked for, and what the constructor receives.

struct need_row {
    type_id type;
    type_id tag;         // Null: no tag was asked for.
    bool all = false;    // Every component of the type.
    bool listed = false; // The file that wrote this row saw a field list for the type. See `lists`.
};

template <class D> inline constexpr bool is_all = false;
template <class T> inline constexpr bool is_all<All<T>> = true;

/// C itself, or a class without a use when C is no class, such as `Store&`. Without it, `void (C::*)()` in Added gives an
/// error of the compiler before the sentence of the library.
struct no_class {};
template <class C> using class_of = std::conditional_t<std::is_class_v<C> || std::is_union_v<C>, C, no_class>;

// `need` is the same in every file of a program. It never asks whether a type has a field list.
template <class D> struct need {
    using object = D;
    using passed = D&;
    static constexpr need_row row(bool listed = false) noexcept { return {&identity<D>, nullptr, false, listed}; }
    static passed pass(void* found) noexcept { return *static_cast<D*>(found); }
};
template <class Tag, class T> struct need<tagged<Tag, T>> {
    using object = T;
    using passed = T&;
    static constexpr need_row row(bool listed = false) noexcept { return {&identity<T>, &identity<Tag>, false, listed}; }
    static passed pass(void* found) noexcept { return *static_cast<T*>(found); }
};
template <class T> struct need<All<T>> {
    using object = T;
    using passed = All<T>;
    static constexpr need_row row(bool listed = false) noexcept { return {&identity<T>, nullptr, true, listed}; }
    static passed pass(void* found) noexcept { return All<T>{*static_cast<const all_items*>(found)}; }
};
template <class D> using object_of = typename need<D>::object;
template <class D> using passed_as = typename need<D>::passed;

// A struct with a field list is a settings struct. Nobody changes it after the start, so it arrives as const, with a tag
// or without one. Only a file that includes the field list can know that a struct has one. So the file that adds a
// component says, for each entry of `deps`, whether it saw a list: `lists<true, false>`. That answer is part of the type
// of everything below, and it is written into the row.
// The limit: a file that adds a component without the field list of a struct that it takes treats the struct as a
// component, and a constructor with a `T&` compiles there. The compiler cannot see that. The start does: the row says
// "no list", the type turns out to be a settings struct, and the start reports JUMPER-BASE-0003 with the file and the line.
// An `All<T>` of a struct with a list does not compile, and without the list the start refuses it in the same way.
template <bool... Listed> struct lists {};
template <class D> consteval bool has_list() noexcept { return requires { describe(type<object_of<D>>{}); }; }
template <class... D> using lists_of = lists<has_list<D>()...>;

// What the constructor or the making function receives.
template <bool Listed, class D> struct handed {
    using type = std::conditional_t<Listed, const object_of<D>&, passed_as<D>>;
};
template <bool Listed, class T> struct handed<Listed, All<T>> {
    using type = All<T>;
};
template <bool Listed, class D> using handed_as = typename handed<Listed, D>::type;

// Stands in for a component when we ask whether a constructor fits. It converts to a reference to the component or to one
// of its base classes, and to nothing else. So a constructor that would take a temporary made from the component, and
// keep a reference to it, does not fit. The test is on pointers, so T may be only declared.
// The second function gives a parameter that takes the component by value two ways to its type. That is ambiguous, so
// such a constructor does not fit either. A reference only ever uses the first function. A class that is only declared
// cannot be tested in this way, and neither can an abstract one, which nobody takes by value.
template <class U>
concept can_be_a_copy = requires { sizeof(U); } && !std::is_abstract_v<U>;
template <class T> struct arriving {
    template <class U>
        requires std::is_convertible_v<T*, std::remove_cv_t<U>*>
    operator U&() const noexcept;
    template <class U>
        requires can_be_a_copy<U> && std::is_convertible_v<T*, std::remove_cv_t<U>*>
    operator U() const noexcept;
};
// Stands in for a settings struct. A `const T&` and a T by value fit. A `T&` does not.
template <class T> struct arriving_settings {
    operator const T&() const noexcept;
};
template <bool Listed, class D> struct tested {
    using type = std::conditional_t<Listed, arriving_settings<object_of<D>>, arriving<object_of<D>>>;
};
template <bool Listed, class T> struct tested<Listed, All<T>> {
    using type = All<T>;
};
template <bool Listed, class D> using tested_as = typename tested<Listed, D>::type;

template <bool Asked, class C, bool... L, class... D> constexpr bool constructor_fits(lists<L...>, deps<D...>) noexcept {
    if constexpr (Asked) return std::is_constructible_v<C, tested_as<L, D>...> && std::is_constructible_v<C, handed_as<L, D>...>;
    else return false;
}

// ---- Classes that are of no use until `All<...>` collects them, such as `jumper::Middleware` (D-61).

// The base of such a class. The start asks every component and every given object for it. It does not find four rare kinds of
// object: JUMPER-WEB-0003 in <jumper/web/web.hpp> names them (D-61).
// It has a virtual function, because Visual Studio gives an empty base class one address in a static_cast and another in a dynamic_cast.
// The name is long, because every class that derives from it sees the name, and it would hide a user's own.
class jumper_collected {
protected:
    jumper_collected() = default;
    virtual ~jumper_collected() = default;
};
using collected_finder = jumper_collected* (*)(void* object); // Null in a row: the object can hold none, or nothing can tell.

template <class T> consteval bool hides_collected() noexcept { return std::is_base_of_v<jumper_collected, T> && !std::is_convertible_v<T*, jumper_collected*>; }
#if defined(__cpp_rtti)
// Asks the object itself. One of a class that was compiled without run-time type information cannot answer: null, and no crash.
template <class T> jumper_collected* ask_for_collected(void* object) {
#if defined(_MSC_VER)
    try {
        return dynamic_cast<jumper_collected*>(static_cast<T*>(object));
    } catch (const std::bad_typeid&) { // What Visual Studio throws for such an object.
        return nullptr;
    }
#else
    // An object with a virtual function begins with a pointer to a table, and the entry before the table is its type (Itanium C++ ABI, 2.5.2).
    const void* const* table = nullptr;
    std::memcpy(&table, object, sizeof table);
    return table[-1] == nullptr ? nullptr : dynamic_cast<jumper_collected*>(static_cast<T*>(object));
#endif
}
#endif
// How to find the `jumper_collected` of an object that is held as a T. When T has it as a base class, the compiler knows the
// place. When the object may be of a class derived from T, only the object itself knows.
template <class T, bool MayBeDerived> consteval collected_finder find_collected() noexcept {
    if constexpr (std::is_convertible_v<T*, jumper_collected*>) {
        return [](void* object) -> jumper_collected* { return static_cast<T*>(object); };
    } else if constexpr (MayBeDerived && std::is_polymorphic_v<T> && !std::is_final_v<T>) {
#if defined(__cpp_rtti)
        return &ask_for_collected<T>;
#else
        static_assert(never<T>, "jumper: compile this file with run-time type information, so without -fno-rtti or /GR-. The start asks this object for its whole class");
        return nullptr;
#endif
    } else {
        return nullptr;
    }
}

// ---- The rows that a module writes. They are plain data, and the code that reads them is in the library (TL-06).

struct component_row {
    type_id self;
    const need_row* needs;
    std::size_t need_count;
    void* (*make)(void* const* needs);
    void (*destroy)(void* object) noexcept;
    std::source_location at;
    const void* image;
    collected_finder collected_in;
};

struct settings_row {
    type_id self;
    const shape* fields;
    std::uint64_t mark;
    std::string_view prefix; // Copied before the call returns.
    void* (*make)();
    void (*destroy)(void* object) noexcept;
    std::source_location at;
    const void* image;
};

// A member function or a lambda without captures, kept as its bytes. `run` knows the type again.
struct kept_call {
    unsigned char bytes[32]{};
    void (*run)(void* object, const unsigned char* bytes, const void* argument) = nullptr;
};
template <class F>
inline constexpr bool can_be_kept = (std::is_member_function_pointer_v<F> || std::is_empty_v<F>) && std::is_trivially_copyable_v<F> &&
                                    std::is_default_constructible_v<F> && sizeof(F) <= sizeof(kept_call::bytes);
template <class C, class F> void call_kept(C& object, F function) {
    if constexpr (std::is_member_function_pointer_v<F>) (object.*function)();
    else function(object);
}
template <class C, class F, class E> void call_kept(C& object, F function, const E& event) {
    if constexpr (std::is_member_function_pointer_v<F>) (object.*function)(event);
    else function(object, event);
}
template <class C, class F> kept_call keep(F function) noexcept {
    kept_call kept;
    std::memcpy(kept.bytes, &function, sizeof function);
    kept.run = [](void* object, const unsigned char* bytes, const void*) {
        F again;
        std::memcpy(&again, bytes, sizeof again);
        call_kept(*static_cast<C*>(object), again);
    };
    return kept;
}
template <class C, class F, class E> kept_call keep_listener(F function) noexcept {
    kept_call kept;
    std::memcpy(kept.bytes, &function, sizeof function);
    kept.run = [](void* object, const unsigned char* bytes, const void* event) {
        F again;
        std::memcpy(&again, bytes, sizeof again);
        call_kept(*static_cast<C*>(object), again, *static_cast<const E*>(event));
    };
    return kept;
}
template <class C, class F> constexpr bool is_step() noexcept {
    if constexpr (std::is_invocable_v<F, C&>) return std::is_void_v<std::invoke_result_t<F, C&>>;
    else return false;
}
template <bool Asked, class F, class... A> constexpr bool is_callable_with() noexcept {
    if constexpr (Asked) return std::is_invocable_v<F, A...>;
    else return false;
}
// A stop function that takes the time that it has.
template <bool Asked, class C, class F> constexpr bool is_timed_step() noexcept {
    if constexpr (!Asked) return false;
    else if constexpr (std::is_invocable_v<F, C&, std::chrono::milliseconds>) return std::is_void_v<std::invoke_result_t<F, C&, std::chrono::milliseconds>>;
    else return false;
}

// A check of a starter: a function from bound settings to faults. Nothing is built when it runs.
struct check_row {
    const need_row* settings; // The structs that the function reads, in its order.
    std::size_t count;
    std::vector<Fault> (*run)(const void* const* settings);
    std::source_location at;
    const void* image;
};

struct condition_row {
    enum class asks_kind : unsigned char { property, profile, present, missing, starter };
    asks_kind asks;
    const char* text = nullptr;  // The key, the profile or the starter.
    const char* value = nullptr; // property: the wanted value. Null: anything that a `bool` field does not read as false.
    bool unset_too = false;      // property: also true when no source sets the key.
    type_id type = nullptr;      // present, missing
    bool negated = false;        // property, profile: the opposite holds.
};

struct rows; // The list itself. Only the library sees inside.

inline constexpr std::size_t no_starter = static_cast<std::size_t>(-1);
inline constexpr std::size_t whole_starter = static_cast<std::size_t>(-1);

// Fills the list. Every function is in the library, so a module file compiles no code that works on the list.
class writer {
public:
    writer(rows& list, std::size_t starter) noexcept : list_(&list), starter_(starter) {}
    std::size_t component(const component_row& row);
    std::size_t settings(const settings_row& row);
    std::size_t check(const check_row& row); // The number is one of the same kind as that of a component: `when` takes it.
    void gives(std::size_t row, type_id interface_type, void* (*cast)(void* object) noexcept);
    void tag(std::size_t row, type_id tag);
    void default_for(std::size_t row, type_id replaced_type);
    void when(std::size_t row, const condition_row& condition);
    void phase(std::size_t row, Phase phase);
    void on_start(std::size_t row, const kept_call& step);
    void on_stop(std::size_t row, const kept_call& step, std::chrono::milliseconds limit);
    void listens(std::size_t row, type_id event, const kept_call& listener);
    void order(const char* first, const char* second); // Null stands for this starter.

private:
    rows* list_;
    std::size_t starter_;
};

template <class C, bool... L, class... D, std::size_t... I> void* construct(void* const* needs, lists<L...>, deps<D...>, std::index_sequence<I...>) {
    static_cast<void>(needs);
    return new C(static_cast<handed_as<L, D>>(need<D>::pass(needs[I]))...);
}
template <class C, class F, bool... L, class... D, std::size_t... I>
void* construct_with(void* const* needs, lists<L...>, deps<D...>, std::index_sequence<I...>) {
    static_cast<void>(needs);
    using made = std::invoke_result_t<F, handed_as<L, D>...>;
    if constexpr (std::is_same_v<made, C>) return new C(F{}(static_cast<handed_as<L, D>>(need<D>::pass(needs[I]))...));
    else return static_cast<C*>(F{}(static_cast<handed_as<L, D>>(need<D>::pass(needs[I]))...).release());
}
template <class T> struct is_owner_of_a : std::false_type {};
template <class T> struct is_owner_of_a<std::unique_ptr<T>> : std::true_type {
    using type = T;
};
// A function that makes a C returns a C, or a std::unique_ptr to a C or to a class derived from it.
template <class C, class Made> constexpr bool makes_a() noexcept {
    if constexpr (std::is_same_v<Made, C>) return true;
    else if constexpr (is_owner_of_a<Made>::value) return std::is_convertible_v<typename is_owner_of_a<Made>::type*, C*>;
    else return false;
}
template <bool Asked, class C, class F, class... A> constexpr bool makes_what_is_asked() noexcept {
    if constexpr (Asked) return makes_a<C, std::invoke_result_t<F, A...>>();
    else return false;
}
// The container deletes the object as a C. When the function made a class derived from C, that needs a virtual destructor.
template <bool Asked, class C, class F, class... A> constexpr bool is_deleted_whole() noexcept {
    if constexpr (Asked) return std::is_same_v<std::invoke_result_t<F, A...>, C> || std::is_same_v<std::invoke_result_t<F, A...>, std::unique_ptr<C>> || std::has_virtual_destructor_v<C>;
    else return false;
}

} // namespace detail

// ---- Conditions (APP-05, APP-06). A condition is data, not a function: the same settings always give the same answer.

/// Asks about the application. Make one with `jumper::property`, `jumper::profile`, `jumper::present`, `jumper::missing`
/// or `jumper::starter`, and pass it to `.when(...)`. Several conditions in one `.when` must all hold.
class Condition {
public:
    constexpr explicit Condition(detail::condition_row row) noexcept : row_(row) {}
    constexpr const detail::condition_row& row() const noexcept { return row_; }

private:
    detail::condition_row row_;
};
/// A condition that asks only about settings. A user's own component may have one. See `Added::when`.
class SettingCondition : public Condition {
public:
    using Condition::Condition;
    /// The opposite. `!jumper::profile("dev")` holds when the profile `dev` is not active:
    ///
    ///     app.add<ConsoleMailer>().as<Mailer>().when(jumper::profile("dev"));       // in the profile dev
    ///     app.add<SmtpMailer>().as<Mailer>().when(!jumper::profile("dev"));         // everywhere else
    constexpr SettingCondition operator!() const noexcept {
        detail::condition_row changed = row();
        changed.negated = !changed.negated;
        return SettingCondition{changed};
    }
};
/// What `jumper::property("key")` returns.
class PropertyCondition : public SettingCondition {
public:
    using SettingCondition::SettingCondition;
    /// Holds only when the key has this value, in small or capital letters: `jumper::property("cache.kind").is("memory")`.
    constexpr PropertyCondition is(detail::text_in_quotes wanted) const noexcept {
        detail::condition_row changed = row();
        changed.value = wanted.get();
        return PropertyCondition{changed};
    }
    /// Also holds when no source sets the key: on by default, off with `key=false`.
    constexpr PropertyCondition or_unset() const noexcept {
        detail::condition_row changed = row();
        changed.unset_too = true;
        return PropertyCondition{changed};
    }
};

// Every text of a condition is a string literal. A local array does not compile, because the library keeps the pointer.

/// Holds when the key is set and is not `false`, `off`, `no` or `0`, in small or capital letters: the words that a `bool`
/// field reads as false. Spring calls this `@ConditionalOnProperty`.
/// The key counts as a known setting (CFG-04), and the schema lists it, also when a struct is bound to the same prefix.
constexpr PropertyCondition property(detail::text_in_quotes key) noexcept {
    return PropertyCondition{{detail::condition_row::asks_kind::property, key.get()}};
}
/// Holds when the profile is active. One plain name: write `!jumper::profile("dev")` for "not", and two conditions in one
/// `.when` for "and". There is no "or".
constexpr SettingCondition profile(detail::text_in_quotes name) noexcept {
    return SettingCondition{{detail::condition_row::asks_kind::profile, name.get()}};
}
/// Holds when another component gives a T. It sees every module and every starter, whatever their order (APP-05).
/// A default that stepped aside gives nothing. So it does not count, and only another component can make T present.
template <class T> constexpr Condition present() noexcept {
    static_assert(detail::plain<T>, "jumper: write the plain type in present<...>(), without &, * or const");
    return Condition{{detail::condition_row::asks_kind::present, nullptr, nullptr, false, &detail::identity<T>}};
}
/// Holds when no other component gives a T.
template <class T> constexpr Condition missing() noexcept {
    static_assert(detail::plain<T>, "jumper: write the plain type in missing<...>(), without &, * or const");
    return Condition{{detail::condition_row::asks_kind::missing, nullptr, nullptr, false, &detail::identity<T>}};
}
/// Holds when the starter with this name is in the list in `main`, and its own conditions hold.
constexpr Condition starter(detail::text_in_quotes name) noexcept {
    return Condition{{detail::condition_row::asks_kind::starter, name.get()}};
}

// ---- What `add` returns.

/// One added component. Each call says one more thing about it, and returns the same handle, so the calls chain:
///
///     app.add<SqlStore>(jumper::deps<Clock>{}).as<Store>().tag<Archive>().on_stop(&SqlStore::close);
template <class C, bool InStarter = false> class Added {
public:
    /// Also gives the component to whoever needs an I. I is a base class of the component. The cast is stored, so a class
    /// with two base classes works.
    template <class I> Added as() {
        constexpr bool is_plain = detail::plain<I>;
        constexpr bool is_base = std::is_convertible_v<C*, std::remove_cv_t<std::remove_pointer_t<std::remove_reference_t<I>>>*>;
        static_assert(is_plain, "jumper: write the plain type in .as<...>(), without &, * or const");
        static_assert(!is_plain || is_base, "jumper: this component is not an I. In .as<I>(), I is a public base class of the component");
        if constexpr (is_plain && is_base)
            to_.gives(row_, &detail::identity<I>, [](void* object) noexcept -> void* { return static_cast<I*>(static_cast<C*>(object)); });
        return *this;
    }

    /// Tells this component apart from another one of the same type. Whoever wants this one asks for
    /// `jumper::tagged<Tag, T>`. A tag is any type, and a declaration is enough: `struct Archive;`.
    template <class Tag> Added tag() {
        to_.tag(row_, &detail::identity<Tag>);
        return *this;
    }

    /// The component exists only when every condition holds. Without `.when`, it always exists.
    /// A user's component may ask about settings and profiles: `jumper::property("key")`, `jumper::profile("name")`, and
    /// `!` before either. A starter's component may ask anything, also `jumper::present<T>()`, `jumper::missing<T>()` and
    /// `jumper::starter("name")`.
    /// A component whose condition does not hold is not there at all: it replaces no default, and nothing can need it.
    template <class... X> Added when(const X&... conditions) {
        constexpr bool are_conditions = sizeof...(X) > 0 && (std::is_convertible_v<const X&, const Condition&> && ...);
        constexpr bool are_allowed = InStarter || (std::is_convertible_v<const X&, const SettingCondition&> && ...);
        static_assert(are_conditions, "jumper: .when(...) takes conditions: jumper::property(\"key\"), jumper::profile(\"name\"), "
                                      "jumper::present<T>(), jumper::missing<T>() or jumper::starter(\"name\")");
        static_assert(!are_conditions || are_allowed,
                      "jumper: a user's own component may ask about settings only: jumper::property(\"key\") or jumper::profile(\"name\"). "
                      "Every other condition must be able to rely on it. For present<T>() or missing<T>(), put the component into a jumper::Starter of your own");
        if constexpr (are_conditions && are_allowed) (to_.when(row_, static_cast<const Condition&>(conditions).row()), ...);
        return *this;
    }

    /// The phase in which the start and stop functions of this component run. Without it, they run in `Phase::application`.
    Added phase(Phase when_it_runs) {
        to_.phase(row_, when_it_runs);
        return *this;
    }

    /// Runs a member function when the application starts: after every component is built, and before the application is
    /// ready (APP-01). Use it for a startup task and for work that a constructor must not do, such as starting a thread.
    /// If it throws, the start fails, and what has started is stopped again.
    /// From two functions named `print` it chooses `void print()`. A const one is not found.
    Added on_start(void (detail::class_of<C>::*function)()) { return on_start<decltype(function)>(function); }
    template <class F> Added on_start(F function) {
        constexpr bool is_ours = detail::can_be_kept<F>;
        static_assert(is_ours, "jumper: .on_start(...) takes a member function of the component: .on_start(&T::start)");
        constexpr bool is_plain_step = is_ours && detail::is_step<C, F>();
        static_assert(!is_ours || is_plain_step,
                      "jumper: a start function takes no parameter and returns nothing: void T::start(). An awaiting function is not started here");
        if constexpr (is_plain_step) to_.on_start(row_, detail::keep<C, F>(function));
        return *this;
    }

    /// Runs a member function when the application stops, before any component is destroyed. A destructor cannot say
    /// "stop taking work, then finish what runs", and this can. It runs on a thread of the library, so that the stop can go
    /// on without it when it does not return. An exception is logged, the function counts as returned, and the stop goes on.
    ///
    /// `limit` is the longest that this one function may take: `.on_stop(&Poller::stop, std::chrono::seconds{2})`. Without
    /// it, the function may use what is left of the time of the whole stop (`jumper.stop.timeout`). When it uses all of
    /// that, the stop functions after it are not called. A function that is still running at its limit is left behind:
    /// see `jumper::Application::stop`.
    ///
    /// A stop function that lets its work finish first takes the time that it has: `void stop(std::chrono::milliseconds limit)`.
    /// That is its own limit, or what is left of the time of the whole stop when that is less, as real time. The function
    /// returns before that time is over, so it keeps a part of it for the work that it must cut off (APP-03).
    /// For a class that has both forms under one name, `.on_stop(&T::stop)` takes the one without a parameter.
    ///
    /// After a failed start it runs for a component whose own start functions have all returned, or that has none.
    Added on_stop(void (detail::class_of<C>::*function)(), std::chrono::milliseconds limit = std::chrono::milliseconds::zero()) {
        return on_stop<decltype(function)>(function, limit);
    }
    template <class F> Added on_stop(F function, std::chrono::milliseconds limit = std::chrono::milliseconds::zero()) {
        constexpr bool is_ours = detail::can_be_kept<F>;
        static_assert(is_ours, "jumper: .on_stop(...) takes a member function of the component: .on_stop(&T::stop)");
        constexpr bool is_plain_step = is_ours && detail::is_step<C, F>();
        constexpr bool is_timed_step = detail::is_timed_step<is_ours && !is_plain_step, C, F>();
        static_assert(!is_ours || is_plain_step || is_timed_step,
                      "jumper: a stop function takes no parameter, or the time that it has, and returns nothing: void T::stop() or "
                      "void T::stop(std::chrono::milliseconds). An awaiting function is not stopped here: a stop function ends its jumper::TaskScope");
        if constexpr (is_plain_step) to_.on_stop(row_, detail::keep<C, F>(function), limit);
        else if constexpr (is_timed_step) to_.on_stop(row_, detail::keep_listener<C, F, std::chrono::milliseconds>(function), limit);
        return *this;
    }

    /// Calls a member function for each published E: `.listens<OrderPlaced>(&Receipts::print)`, with
    /// `void print(const OrderPlaced&)`. The call happens inside `Events::publish`, on the publisher's thread. The component
    /// hears events from the moment it is built until the last stop function has ended: see `jumper::Events`. Listeners run
    /// in the order in which their components were built: see `jumper::All`.
    template <class E, class F> Added listens(F function) {
        constexpr bool is_plain = detail::plain<E>;
        constexpr bool is_ours = detail::can_be_kept<F>;
        constexpr bool fits = detail::is_callable_with<is_plain && is_ours, F, C&, const E&>();
        static_assert(is_plain, "jumper: write the plain type of the event in .listens<...>(), without &, * or const");
        static_assert(!is_plain || (is_ours && fits), "jumper: .listens<E>(...) takes a member function of the component that takes the event: void T::on(const E&)");
        if constexpr (fits) to_.listens(row_, &detail::identity<E>, detail::keep_listener<C, F, E>(function));
        return *this;
    }

    Added(detail::writer to, std::size_t row) noexcept : to_(to), row_(row) {} // For the registry.

private:
    detail::writer to_;
    std::size_t row_;
};

/// What `StarterRegistry::check` returns.
class AddedCheck {
public:
    /// The check runs only when every condition holds, beside the conditions of the whole starter. It may ask anything
    /// that a component of a starter may ask: `starter.check(...).when(jumper::missing<Meter>())`.
    template <class... X> AddedCheck when(const X&... conditions) {
        constexpr bool are_conditions = sizeof...(X) > 0 && (std::is_convertible_v<const X&, const Condition&> && ...);
        static_assert(are_conditions, "jumper: .when(...) takes conditions: jumper::property(\"key\"), jumper::profile(\"name\"), "
                                      "jumper::present<T>(), jumper::missing<T>() or jumper::starter(\"name\")");
        if constexpr (are_conditions) (to_.when(row_, static_cast<const Condition&>(conditions).row()), ...);
        return *this;
    }

    AddedCheck(detail::writer to, std::size_t row) noexcept : to_(to), row_(row) {} // For the registry.

private:
    detail::writer to_;
    std::size_t row_;
};

namespace detail {

// Shared by the two registries. One mistake gives one sentence, so each check waits for the ones before it.
template <class C, bool... L, class... D> std::size_t add_component(writer& to, std::source_location at, lists<L...>, deps<D...>) {
    constexpr bool are_plain = (plain<C> && ... && plain<object_of<D>>);
    constexpr bool is_real = !std::is_abstract_v<C>;
    constexpr bool are_components = !((is_all<D> && L) || ...);
    constexpr bool is_open = !hides_collected<class_of<C>>();
    constexpr bool fits = constructor_fits<are_plain && is_real && are_components, C>(lists<L...>{}, deps<D...>{});
    static_assert(are_plain, "jumper: write plain types here, without &, * or const: jumper::deps<Store, Clock>{}. The constructor still takes references");
    static_assert(!are_plain || is_real, "jumper: an abstract class cannot be built. If it should be built, it still lacks an override of a function of its base class, "
                                         "such as name() of jumper::HealthCheck. If it is an interface, add the class that implements it, and then .as<TheInterface>()");
    static_assert(!are_plain || !is_real || are_components, "jumper: All<...> collects components, not settings. Name each settings struct in jumper::deps, with its tag");
    static_assert(!are_plain || !is_real || !are_components || fits,
                  "jumper: the listed dependencies do not match a constructor of this component. Write jumper::deps<...>{} with the types that the "
                  "constructor takes by reference, in the same order. A component cannot arrive as a pointer, by value or as a converted copy. "
                  "A struct with a field list arrives as const T& or by value");
    static_assert(!are_plain || !is_real || !fits || is_open, "jumper: derive from this class of the library once, and as a public base class, such as: class Login : public jumper::Middleware");
    if constexpr (are_plain && is_real && fits && is_open) {
        static constexpr need_row needs[] = {need<D>::row(L)..., need_row{}};
        return to.component({&identity<C>, needs, sizeof...(D),
                             [](void* const* found) { return construct<C>(found, lists<L...>{}, deps<D...>{}, std::index_sequence_for<D...>{}); },
                             [](void* object) noexcept { delete static_cast<C*>(object); }, at, &image_mark, find_collected<C, false>()});
    } else {
        return 0;
    }
}
template <class C, class F, bool... L, class... D> std::size_t add_made_component(writer& to, std::source_location at, lists<L...>, deps<D...>) {
    constexpr bool are_plain = (plain<C> && ... && plain<object_of<D>>);
    constexpr bool is_free = std::is_empty_v<F> && std::is_default_constructible_v<F>;
    constexpr bool are_components = !((is_all<D> && L) || ...);
    constexpr bool is_callable = is_callable_with<are_plain && is_free && are_components, F, handed_as<L, D>...>();
    static_assert(are_plain, "jumper: write plain types here, without &, * or const: jumper::deps<Store, Clock>{}. The function still takes references");
    static_assert(!are_plain || is_free, "jumper: the function that makes a component is a lambda that captures nothing. What it needs comes from jumper::deps<...>{}");
    static_assert(!are_plain || !is_free || are_components, "jumper: All<...> collects components, not settings. Name each settings struct in jumper::deps, with its tag");
    static_assert(!are_plain || !is_free || !are_components || is_callable, "jumper: the listed dependencies do not match the parameters of the function that makes this component. "
                                                         "It takes them by reference, in the same order, and a struct with a field list as const T&");
    constexpr bool makes_it = makes_what_is_asked<is_callable, C, F, handed_as<L, D>...>();
    static_assert(!is_callable || makes_it, "jumper: the function that makes a component returns the component itself, or a std::unique_ptr to it or to a class derived from it");
    constexpr bool is_whole = is_deleted_whole<makes_it, C, F, handed_as<L, D>...>();
    static_assert(!makes_it || is_whole, "jumper: the function returns a std::unique_ptr to a derived class, and the container deletes the object as the class in "
                                         "add<...>. Give that class a virtual destructor");
    constexpr bool is_open = !hides_collected<class_of<C>>();
    static_assert(!is_whole || is_open, "jumper: derive from this class of the library once, and as a public base class, such as: class Login : public jumper::Middleware");
    if constexpr (is_whole && is_open) {
        constexpr bool may_be_derived = !std::is_same_v<std::invoke_result_t<F, handed_as<L, D>...>, C>;
        static constexpr need_row needs[] = {need<D>::row(L)..., need_row{}};
        return to.component({&identity<C>, needs, sizeof...(D),
                             [](void* const* found) { return construct_with<C, F>(found, lists<L...>{}, deps<D...>{}, std::index_sequence_for<D...>{}); },
                             [](void* object) noexcept { delete static_cast<C*>(object); }, at, &image_mark, find_collected<C, may_be_derived>()});
    } else {
        return 0;
    }
}
template <class F, class... D, std::size_t... I> std::vector<Fault> run_check(const void* const* settings, deps<D...>, std::index_sequence<I...>) {
    static_cast<void>(settings);
    return F{}(*static_cast<const object_of<D>*>(settings[I])...);
}
template <bool Asked, class F, class... A> constexpr bool gives_faults() noexcept {
    if constexpr (Asked) return std::is_same_v<std::invoke_result_t<F, A...>, std::vector<Fault>>;
    else return false;
}
template <class F, bool... L, class... D> std::size_t add_check(writer& to, std::source_location at, lists<L...>, deps<D...>) {
    constexpr bool are_plain = (plain<object_of<D>> && ...);
    constexpr bool are_settings = sizeof...(D) > 0 && ((!is_all<D> && L) && ...);
    constexpr bool is_free = std::is_empty_v<F> && std::is_default_constructible_v<F>;
    constexpr bool is_callable = is_callable_with<are_plain && are_settings && is_free, F, const object_of<D>&...>();
    constexpr bool fits = gives_faults<is_callable, F, const object_of<D>&...>();
    static_assert(are_plain, "jumper: write plain types here, without &, * or const: jumper::deps<MailSettings>{}. The function still takes const T&");
    static_assert(!are_plain || are_settings, "jumper: a check of a starter reads settings, and nothing else: name one struct or more with a field list in "
                                              "jumper::deps<...>{}. No component is built when it runs. What needs a component belongs in a start "
                                              "function: .on_start(&T::start)");
    static_assert(!are_plain || !are_settings || is_free, "jumper: the function of a check is a lambda that captures nothing. What it reads comes from jumper::deps<...>{}");
    static_assert(!are_plain || !are_settings || !is_free || fits,
                  "jumper: the function of a check takes each listed settings struct as const T&, in the same order, and returns "
                  "std::vector<jumper::Fault>: one fault for each thing that is wrong, and none when all is well");
    if constexpr (fits) {
        static constexpr need_row needs[] = {need<D>::row(true)..., need_row{}};
        return to.check({needs, sizeof...(D), [](const void* const* found) { return run_check<F>(found, deps<D...>{}, std::index_sequence_for<D...>{}); }, at,
                         &image_mark});
    } else {
        return 0;
    }
}
template <class T> std::size_t add_settings(writer& to, std::string_view prefix, std::uint64_t mark, std::source_location at) {
    constexpr bool is_plain = plain<T>;
    constexpr bool has_list = requires { describe(type<T>{}); };
    static_assert(is_plain, "jumper: write the plain type in settings<...>(), without &, * or const");
    static_assert(!is_plain || has_list, "jumper: this struct has no field list. Write constexpr auto describe(jumper::type<T>) beside it, "
                                         "and include that header in this file");
    if constexpr (is_plain && has_list)
        return to.settings({&identity<T>, &shape_of<T>(), mark, prefix, []() -> void* { return new T{}; },
                            [](void* object) noexcept { delete static_cast<T*>(object); }, at, &image_mark});
    else return 0;
}

} // namespace detail

/// What a module receives. A module is a function: `void orders(jumper::Registry& app)`.
class Registry {
public:
    /// Adds a component of class C. The container builds it once, with the listed dependencies, and destroys it when the
    /// application stops, in reverse order of construction (CTR-06). `app.add<Clock>()` is for a constructor that takes nothing.
    template <class C> Added<C> add(std::source_location at = std::source_location::current()) {
        return {to_, detail::add_component<C>(to_, at, detail::lists<>{}, deps<>{})};
    }
    template <class C, class... D, class Seen = detail::lists_of<D...>>
    Added<C> add(deps<D...> wanted, std::source_location at = std::source_location::current()) {
        return {to_, detail::add_component<C>(to_, at, Seen{}, wanted)};
    }

    /// Adds a component that a function makes, for a constructor that takes values, or for a class that is chosen while the
    /// program starts. The function is a lambda without captures. It takes the listed dependencies by reference, and it
    /// returns a C, or a `std::unique_ptr` to a C or to a class derived from C. A derived class needs a virtual destructor
    /// in C. An empty `std::unique_ptr` fails the start with JUMPER-CTR-0008, as an exception does. A `std::unique_ptr` to a
    /// C with a virtual function needs run-time type information, as `jumper::Application::provide` describes.
    ///
    ///     app.add<Greeter>(jumper::deps<GreeterSettings>{}, [](const GreeterSettings& s) { return Greeter{s.words}; });
    template <class C, class F, class... D, class Seen = detail::lists_of<D...>>
        requires(!std::is_same_v<F, std::source_location>)
    Added<C> add(deps<D...> wanted, F, std::source_location at = std::source_location::current()) {
        return {to_, detail::add_made_component<C, F>(to_, at, Seen{}, wanted)};
    }

    /// Binds a struct with a field list to the settings under `prefix`, and adds it as a component. Whoever needs it lists
    /// `T` in `jumper::deps` and takes `const T&`. Every fault in the settings is reported together, before anything is
    /// built (CFG-04, CFG-05).
    template <class T>
    Added<T> settings(std::string_view prefix, std::uint64_t mark = detail::settings_mark<T>(), std::source_location at = std::source_location::current()) {
        return {to_, detail::add_settings<T>(to_, prefix, mark, at)};
    }

    // Not offered: the dependencies as more types in the brackets. One way to write a line is enough (AG-02).
    template <class C, class First, class... Rest> Added<C> add(std::source_location = std::source_location::current()) {
        static_assert(detail::never<C, First, Rest...>, "jumper: name what the constructor takes in jumper::deps: app.add<SqlStore>(jumper::deps<Clock>{})");
        return {to_, 0};
    }

    /// Not offered: a component is never looked up by type (P-01). The constructor shows what a class needs.
    template <class T> T& get() {
        static_assert(detail::never<T>, "jumper: components are not looked up by type. Name the type in jumper::deps<...>{} and take it in the constructor");
        return detail::never_returns<T&>();
    }

    explicit Registry(detail::rows& list) noexcept : to_(list, detail::no_starter) {} // For the application.
    Registry(const Registry&) = delete;
    Registry& operator=(const Registry&) = delete;

private:
    detail::writer to_;
};

/// What a starter receives. It can do what a `Registry` can, and three things more: defaults, conditions on other
/// components, and an order between starters.
///
///     void storage_parts(jumper::StarterRegistry& starter) {
///         starter.when(jumper::property("store.url"));                              // for the whole starter
///         starter.settings<StoreSettings>("store");
///         starter.add_default<Store, SqlStore>(jumper::deps<StoreSettings>{});      // steps aside for the user's own Store
///     }
///     inline constexpr jumper::Starter storage{"storage", storage_parts};          // in the starter's header
class StarterRegistry {
public:
    template <class C> Added<C, true> add(std::source_location at = std::source_location::current()) {
        return {to_, detail::add_component<C>(to_, at, detail::lists<>{}, deps<>{})};
    }
    template <class C, class... D, class Seen = detail::lists_of<D...>>
    Added<C, true> add(deps<D...> wanted, std::source_location at = std::source_location::current()) {
        return {to_, detail::add_component<C>(to_, at, Seen{}, wanted)};
    }
    template <class C, class F, class... D, class Seen = detail::lists_of<D...>>
        requires(!std::is_same_v<F, std::source_location>)
    Added<C, true> add(deps<D...> wanted, F, std::source_location at = std::source_location::current()) {
        return {to_, detail::add_made_component<C, F>(to_, at, Seen{}, wanted)};
    }
    template <class T>
    Added<T, true> settings(std::string_view prefix, std::uint64_t mark = detail::settings_mark<T>(),
                            std::source_location at = std::source_location::current()) {
        return {to_, detail::add_settings<T>(to_, prefix, mark, at)};
    }
    // Not offered, as in `jumper::Registry`.
    template <class C, class First, class... Rest> Added<C, true> add(std::source_location = std::source_location::current()) {
        static_assert(detail::never<C, First, Rest...>, "jumper: name what the constructor takes in jumper::deps: starter.add<SqlStore>(jumper::deps<Clock>{})");
        return {to_, 0};
    }
    template <class T> T& get() {
        static_assert(detail::never<T>, "jumper: components are not looked up by type. Name the type in jumper::deps<...>{} and take it in the constructor");
        return detail::never_returns<T&>();
    }

    /// C is the default I. It steps aside, as a whole, when the user adds a component that gives an I or another C, or
    /// gives an object with `Application::provide<I>` (CTR-08). The condition report says who replaced it. Spring calls
    /// this `@ConditionalOnMissingBean`.
    /// A user's component whose own condition does not hold is not there, so the default stays. A tag plays no part:
    /// a user's component with a tag also replaces the default.
    template <class I, class C = I, class... D, class Seen = detail::lists_of<D...>>
    Added<C, true> add_default(deps<D...> wanted = {}, std::source_location at = std::source_location::current()) {
        constexpr bool is_plain = detail::plain<I>;
        static_assert(is_plain, "jumper: write the plain type in add_default<...>(), without &, * or const");
        const std::size_t row = detail::add_component<C>(to_, at, Seen{}, wanted);
        Added<C, true> added{to_, row};
        if constexpr (is_plain) to_.default_for(row, &detail::identity<I>);
        if constexpr (is_plain && !std::is_same_v<I, C>) return added.template as<I>();
        else return added;
    }

    /// Adds a check of the starter's settings: what no rule of one field can say, such as two settings that must fit
    /// together, or an address in a form that the starter does not read. The function is a lambda that captures
    /// nothing. It takes each listed settings struct as `const T&`, and returns one jumper::Fault for each thing
    /// that is wrong:
    ///
    ///     starter.check(jumper::deps<MailSettings>{}, [](const MailSettings& mail) { return mail_faults(mail); });
    ///
    ///   - It runs at the start, and in `--jumper-check` and `Application::check()`: after the settings are bound, and
    ///     before any component is built (CLI-02). So it opens no port and no connection, and changes nothing. It may
    ///     look at a file or a folder that a setting names. It does not wait.
    ///   - It runs only when the starter is on. For one struct, the faults of its field list come first (CFG-05): a
    ///     check that takes a struct whose binding gave a fault does not run, and it runs after the repair. A key under
    ///     its prefix that nothing in the program knows counts as such a fault (CFG-04). The checks that take other
    ///     structs still run, so one report can hold both kinds. No check reads a struct that is half bound.
    ///   - A struct that it lists and that nobody binds with `settings<T>(...)` is a fault of the wiring,
    ///     JUMPER-CTR-0001, as for a constructor that takes it.
    ///   - A check of settings that only a default uses takes `.when(jumper::present<C>())`, with the class C of that
    ///     default. A default that stepped aside is not present. That needs a class C that only the default gives.
    ///     Beside `add_default<C>()`, a replacement gives a C too, and the check still runs: write `add_default<I, C>`
    ///     there. So the check does not run in a test that replaces the default. The struct is still bound there, and
    ///     the rules of its field list still hold.
    ///   - Its faults stand in the same report as the faults of the wiring (CTR-05), each as the function wrote it. A
    ///     fault names the key in a detail, says what to set, and never holds the value of a secret field (CFG-07).
    ///   - An exception that leaves the function is one fault with JUMPER-CTR-0009, and the other checks still run. The
    ///     fault does not hold the text of the exception, which could hold a secret.
    ///   - A starter may have several. The checks of several starters run in the order of the names of the starters,
    ///     and those of one starter in the order of their lines. No check sees what another one found, so the order
    ///     decides only the order of the faults. `.when(...)` after it gives one a condition of its own.
    template <class F, class... D, class Seen = detail::lists_of<D...>>
    AddedCheck check(deps<D...> settings, F, std::source_location at = std::source_location::current()) {
        return {to_, detail::add_check<F>(to_, at, Seen{}, settings)};
    }

    // Not offered: a check that does not name its settings. The list tells the library which structs to bind first.
    template <class F> AddedCheck check(F, std::source_location = std::source_location::current()) {
        static_assert(detail::never<F>, "jumper: name the settings that the check reads, before the function: "
                                        "starter.check(jumper::deps<MailSettings>{}, [](const MailSettings& mail) { return mail_faults(mail); })");
        return {to_, 0};
    }

    /// The whole starter is on only when every condition holds. Without it, a starter is on when it is in the list in `main`.
    template <class... X> StarterRegistry& when(const X&... conditions) {
        constexpr bool are_conditions = sizeof...(X) > 0 && (std::is_convertible_v<const X&, const Condition&> && ...);
        static_assert(are_conditions, "jumper: .when(...) takes conditions: jumper::property(\"key\"), jumper::profile(\"name\"), "
                                      "jumper::present<T>(), jumper::missing<T>() or jumper::starter(\"name\")");
        if constexpr (are_conditions) (to_.when(detail::whole_starter, static_cast<const Condition&>(conditions).row()), ...);
        return *this;
    }

    /// Two starters have a default for one type, and somebody must say who goes first. Otherwise the application does not
    /// start. `yields_to("storage")`: when both are on, storage's default is used. The named starter need not be linked.
    StarterRegistry& yields_to(detail::text_in_quotes other_starter) {
        to_.order(other_starter.get(), nullptr);
        return *this;
    }
    /// The other way round, for a starter whose author cannot change the other one.
    StarterRegistry& wins_over(detail::text_in_quotes other_starter) {
        to_.order(nullptr, other_starter.get());
        return *this;
    }

    StarterRegistry(detail::rows& list, std::size_t starter) noexcept : to_(list, starter) {} // For the application.
    StarterRegistry(const StarterRegistry&) = delete;
    StarterRegistry& operator=(const StarterRegistry&) = delete;

private:
    detail::writer to_;
};

/// A starter: one link target that adds one capability with defaults (D-15). It is a constant in the starter's header, and
/// the application names it in `main`, so a reader sees it and the linker cannot drop it.
///
///     inline constexpr jumper::Starter storage{"storage", storage_parts};
struct Starter {
    const char* name;
    void (*parts)(StarterRegistry&);
    std::source_location at;
    constexpr Starter(detail::text_in_quotes starter_name, void (*starter_parts)(StarterRegistry&),
                      std::source_location where = std::source_location::current()) noexcept
        : name(starter_name.get()), parts(starter_parts), at(where) {}
};

/// A module: a function that lists components.
using Module = void (*)(Registry&);

namespace detail {

// One entry of the list in main: a module or a starter.
struct listed {
    listed(Module module_function) noexcept : module(module_function) {}
    listed(const Starter& from) noexcept : parts(from.parts), name(from.name), at(from.at) {}
    Module module = nullptr;
    void (*parts)(StarterRegistry&) = nullptr;
    const char* name = nullptr;
    std::source_location at{}; // Where the starter is defined. A module has no line of its own: its components have.
};
template <class... L> inline constexpr bool can_be_listed = (std::is_constructible_v<listed, const L&> && ...);

} // namespace detail

namespace codes {
/// A component needs a type that nothing gives (CTR-02). Details: `wanted` (the type), `wanted_by` (the component, with
/// its line, or the starter, with the line of its check), `related` (a replaced default, or a component that a
/// condition kept away, with its line) and `starter` (the one that gives the type, when one is known).
inline constexpr Code missing_component{"JUMPER-CTR-0001"};
/// Two components give one needed type, and no tag chooses (CTR-03). Details: `wanted`, `wanted_by` with its line, and one
/// `candidate` with its line for each.
inline constexpr Code two_candidates{"JUMPER-CTR-0002"};
/// Components need each other in a circle (CTR-04). Details: one `component` with its line for each step of the path, in
/// the order of the path.
inline constexpr Code dependency_cycle{"JUMPER-CTR-0003"};
/// Two starters have a default for one type, and neither yields to the other. Details: `wanted`, and one `starter` for each.
inline constexpr Code rival_defaults{"JUMPER-CTR-0004"};
/// Conditions wait for each other in a circle, or two starters yield to each other.
inline constexpr Code condition_cycle{"JUMPER-CTR-0005"};
/// A module or a starter is in the list twice, or two starters have one name.
inline constexpr Code listed_twice{"JUMPER-CTR-0006"};
/// A module or a starter sits in a shared library. Link it statically (D-42).
inline constexpr Code shared_library{"JUMPER-CTR-0007"};
/// A constructor, or a function that makes a component, threw or returned no object (CTR-07). Details: `component` with
/// its line.
inline constexpr Code constructor_failed{"JUMPER-CTR-0008"};
/// A check of a starter threw. Details: `starter` and `check` (the line of `starter.check`). The text of the exception
/// is not among them: it could hold a secret (CFG-07).
inline constexpr Code check_failed{"JUMPER-CTR-0009"};
} // namespace codes

} // namespace jumper

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
