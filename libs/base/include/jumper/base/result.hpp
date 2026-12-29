// A returned outcome, for the cases where the caller decides (D-06, AG-09). Everything else throws.
#pragma once

#include <jumper/base/error.hpp>

#include <exception>
#include <optional>
#include <type_traits>
#include <utility>
#include <variant>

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
[[noreturn]] void throw_result_without_value(); // jumper::Error with JUMPER-BASE-0001
[[noreturn]] void throw_result_without_error(); // jumper::Error with JUMPER-BASE-0002
template <class E> [[noreturn]] void throw_held(const E& error) {
    if constexpr (std::is_base_of_v<std::exception, E>) throw error;
    else throw_result_without_value();
}
} // namespace detail

/// A value, or the reason why there is none. Return it only when the caller is expected to decide, such as "not found" or
/// "already exists" (D-06). Throw in every other case.
///
///     jumper::Result<Order> find(long long id);         // E is jumper::Error
///     auto order = find(7);
///     if (!order) return order.error();                 // decide ...
///     use(order->customer);
///     use(find(7).value());                             // ... or let value() throw the Error
///
/// The names follow `std::expected`, which C++20 does not have (D-11). Two differences keep mistakes loud:
///   - `*result` and `result->` on a failed Result throw, as `value()` does. They are never undefined.
///   - On a temporary, `value()`, `*` and `error()` return the object itself and no reference, so `auto& x = find(7).value();`
///     does not compile instead of dangling. A temporary has no `->`: write `find(7).value().customer`.
template <class T, class E = Error>
class [[nodiscard("jumper: a Result says whether the call worked. Test it, or call .value() to throw when it failed")]] Result {
    static_assert(!std::is_reference_v<T> && !std::is_reference_v<E>, "jumper: a Result holds values. Write Result<Order>, not Result<Order&>");
    static_assert(!std::is_same_v<std::remove_cv_t<T>, std::remove_cv_t<E>>,
                  "jumper: the value and the error of a Result must be different types, or nobody can tell them apart");

public:
    Result(T value) : held_(std::in_place_index<0>, std::move(value)) {}
    Result(E error) : held_(std::in_place_index<1>, std::move(error)) {}

    explicit operator bool() const noexcept { return held_.index() == 0; }
    bool has_value() const noexcept { return held_.index() == 0; }

    /// The value. Throws when there is none: the held error itself when E is an exception, and JUMPER-BASE-0001 otherwise.
    T& value() & { return held(); }
    const T& value() const& { return held(); }
    T value() && { return std::move(held()); }
    T& operator*() & { return held(); }
    const T& operator*() const& { return held(); }
    T operator*() && { return std::move(held()); }
    T* operator->() & { return &held(); }
    const T* operator->() const& { return &held(); }
    const T* operator->() const&& = delete; // The pointer would outlive the temporary. Write find(7).value().customer.

    /// The value, or `fallback` when there is none.
    template <class U> T value_or(U&& fallback) const& { return has_value() ? std::get<0>(held_) : static_cast<T>(std::forward<U>(fallback)); }

    /// Why there is no value. Throws JUMPER-BASE-0002 when there is one. On a temporary it returns the error itself and no
    /// reference, as `value()` does.
    const E& error() const& {
        if (has_value()) detail::throw_result_without_error();
        return std::get<1>(held_);
    }
    E error() && {
        if (has_value()) detail::throw_result_without_error();
        return std::move(std::get<1>(held_));
    }

private:
    T& held() {
        if (!has_value()) detail::throw_held(std::get<1>(held_));
        return std::get<0>(held_);
    }
    const T& held() const {
        if (!has_value()) detail::throw_held(std::get<1>(held_));
        return std::get<0>(held_);
    }
    std::variant<T, E> held_;
};

/// A command that returns nothing when it works: `return {};` for success, `return jumper::Error{...};` for the failure.
template <class E>
class [[nodiscard("jumper: a Result says whether the call worked. Test it, or call .value() to throw when it failed")]] Result<void, E> {
    static_assert(!std::is_reference_v<E>, "jumper: a Result holds values. Write Result<void, Refused>, not Result<void, Refused&>");

public:
    Result() = default;
    Result(E error) : error_(std::move(error)) {}

    explicit operator bool() const noexcept { return !error_.has_value(); }
    bool has_value() const noexcept { return !error_.has_value(); }

    /// Returns when the command worked, and throws as `Result<T>::value()` does when it did not.
    void value() const {
        if (error_) detail::throw_held(*error_);
    }
    const E& error() const& {
        if (!error_) detail::throw_result_without_error();
        return *error_;
    }
    E error() && {
        if (!error_) detail::throw_result_without_error();
        return std::move(*error_);
    }

private:
    std::optional<E> error_;
};

} // namespace jumper

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
