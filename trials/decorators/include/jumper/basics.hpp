// Trial 5, throwaway code. What the three decorators share: failures, the request, and the signature of a callable.
#pragma once

#include <chrono>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>

namespace jumper {

using Duration = std::chrono::nanoseconds;
using Moment = std::chrono::steady_clock::time_point;

enum class Kind {
    other,
    serialization,
    deadlock,
    lost_connection,
    timeout,
    duplicate,
    cancelled,
    rolled_back,          // the work asked for a commit, and the transaction could only be undone
    outcome_unknown,      // the commit got no answer: nobody knows whether it happened
    retry_in_transaction, // RES-04
    second_transaction,   // a transaction was started while the same request has one open
    other_database,       // a function took part in a transaction of another database
};
char const* name(Kind kind) noexcept;

class Failure : public std::runtime_error {
public:
    enum class From { elsewhere, database };
    Failure(Kind kind, std::string const& what, From from = From::elsewhere) : std::runtime_error(what), kind_(kind), from_(from) {}
    Kind kind() const noexcept { return kind_; }
    bool answered() const noexcept { return from_ == From::database; } // the driver says so when the database itself refused the statement

private:
    Kind kind_;
    From from_;
};

// A returned failure, for an outcome that the caller decides about (D-06).
template <class T> class [[nodiscard]] Result {
public:
    Result(T value) : held_(std::in_place_index<0>, std::move(value)) {}
    Result(Failure failure) : held_(std::in_place_index<1>, std::move(failure)) {}
    explicit operator bool() const noexcept { return held_.index() == 0; }
    T const& value() const { return failure() ? throw *failure() : std::get<0>(held_); }
    Failure const* failure() const noexcept { return std::get_if<1>(&held_); }

private:
    std::variant<T, Failure> held_;
};

// Time is a component, so a test never waits.
class Clock {
public:
    virtual ~Clock() = default;
    virtual Moment now();
    virtual void sleep(Duration);
    virtual double random(); // from 0 to 1
    static Clock& real();
};

class Transaction;

// Stands in for the context of trial 4. The decorators read three things from it.
struct Request {
    Transaction const* open = nullptr; // the transaction that this request has open
    std::optional<Moment> deadline = {};
    Clock* clock = &Clock::real();
};
Request const& here() noexcept;

namespace detail {

Request const* enter(Request const*) noexcept; // gives the one before

class Inside {
public:
    explicit Inside(Request request) : now_(request), before_(enter(&now_)) {}
    ~Inside() { enter(before_); }
    Inside(Inside const&) = delete;
    Inside& operator=(Inside const&) = delete;

private:
    Request now_;
    Request const* before_;
};

[[noreturn]] void refuse_retry();
[[noreturn]] void refuse_transaction();
[[noreturn]] void refuse_database();

template <class T> Failure const* failure_of(T const&) noexcept { return nullptr; }
template <class T> Failure const* failure_of(Result<T> const& result) noexcept { return result.failure(); }

// ---- The signature of a callable. Every decorator needs exactly one, so that it can keep it.

struct Unknown {};
template <class> struct member_signature { using type = Unknown; };
template <class C, class R, class... A> struct member_signature<R (C::*)(A...)> { using type = R(A...); };
#define JUMPER_MEMBER(qualifiers)                                                                                                \
    template <class C, class R, class... A> struct member_signature<R (C::*)(A...) qualifiers> { using type = R(A...); };
JUMPER_MEMBER(const)
JUMPER_MEMBER(noexcept)
JUMPER_MEMBER(const noexcept)
#undef JUMPER_MEMBER

template <class F> struct signature_of { using type = Unknown; };
template <class R, class... A> struct signature_of<R (*)(A...)> { using type = R(A...); };
template <class R, class... A> struct signature_of<R (*)(A...) noexcept> { using type = R(A...); };
template <class F>
    requires requires { typename F::signature; }
struct signature_of<F> {
    using type = typename F::signature;
};
template <class F>
    requires(!requires { typename F::signature; } && requires { &F::operator(); })
struct signature_of<F> {
    using type = typename member_signature<decltype(&F::operator())>::type;
};
template <class F> using signature_t = typename signature_of<F>::type;

template <class A>
inline constexpr bool is_transaction = std::is_base_of_v<Transaction, std::remove_cv_t<std::remove_pointer_t<std::remove_cvref_t<A>>>> ||
                                       std::is_same_v<std::remove_cvref_t<A>, std::reference_wrapper<Transaction>>;

template <class S> struct parts;
template <> struct parts<Unknown> {
    static constexpr bool known = false;
};
template <class R, class... A> struct parts<R(A...)> {
    static constexpr bool known = true;
    static constexpr bool has_transaction = (is_transaction<A> || ...);
    // An rvalue reference or a move-only value is gone after the first call.
    static constexpr bool can_repeat = ((std::is_lvalue_reference_v<A> || (!std::is_reference_v<A> && std::is_copy_constructible_v<A>)) && ...);
    template <class F> static constexpr bool callable_when_const = std::is_invocable_v<F const&, A...>;
    using result = R;
};

// Stands in for a decorator that was refused, so that one mistake gives one error.
struct Refused {
    template <class... A> Refused operator()(A&&...) const { return {}; }
    template <class T> operator T() const;
};
template <class F> inline constexpr bool refused = std::is_same_v<F, Refused>;
template <class> inline constexpr bool never = false;

// True when a call inside an open transaction can never work, whatever the arguments are.
template <class F> constexpr bool refused_inside() {
    if constexpr (requires { F::refused_inside_transaction; }) return F::refused_inside_transaction;
    else return false;
}

} // namespace detail
} // namespace jumper
