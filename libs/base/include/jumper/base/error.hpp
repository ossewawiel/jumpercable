// What the framework throws, and what it reports. Contracts: ERR-01, ERR-03, APP-04, CFG-05, CTR-05.
#pragma once

#include <cstddef>
#include <exception>
#include <memory>
#include <string>
#include <string_view>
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

namespace detail {
void a_code_is_written_as_capitals_digits_and_dashes(); // Never defined. Its name is the compiler's message.
} // namespace detail

/// The stable name of one kind of fault, such as `JUMPER-CFG-0001` (ERR-01). `jumper doctor` explains each code.
///
///     inline constexpr jumper::Code order_missing{"SHOP-ORD-0001"};   // your own: any prefix but JUMPER
///
/// A code is made from a string literal and compared with `==`.
class Code {
public:
    template <std::size_t N> consteval explicit Code(const char (&text)[N]) : text_(text, N - 1) {
        if (text_.empty()) detail::a_code_is_written_as_capitals_digits_and_dashes();
        for (const char letter : text_) {
            const bool fits = (letter >= 'A' && letter <= 'Z') || (letter >= '0' && letter <= '9') || letter == '-';
            if (!fits) detail::a_code_is_written_as_capitals_digits_and_dashes();
        }
    }
    constexpr std::string_view text() const noexcept { return text_; }
    friend constexpr bool operator==(Code left, Code right) noexcept { return left.text_ == right.text_; }

private:
    std::string_view text_;
};

/// One thing that is wrong, with what to do about it (APP-04).
///
/// The texts are for people. A test and a tool read `code` and `details`, and never take a text apart.
struct Fault {
    /// One fact of a fault, as data. The comment of each code in `jumper::codes` lists the names that its faults carry.
    struct Detail {
        std::string name;  ///< `key`, `value`, `source`, `rule`, `wanted`, `wanted_by`, `candidate`, `related`, `starter`, ...
        std::string value; ///< `orders.max-lines`, `shop::SqlStore`. A secret value is `******` here too (CFG-07).
        std::string where; ///< `orders.cpp:14` or `application.yaml:7`. Empty when this fact has no place.
    };

    Code code;
    std::string reason;          ///< One line that says what is wrong (ERR-03). A secret value is never in it (CFG-07).
    std::string fix;             ///< What to write or to set instead. Empty when the framework does not know.
    std::string where;           ///< The first place to look: `orders.cpp:14` or `application.yaml:7`. Empty when there is none.
    std::vector<Detail> details; ///< Every fact of the fault, in a fixed order. A name can come more than once: two candidates.

    /// The first detail with this name, or null.
    const Detail* detail(std::string_view name) const noexcept {
        for (const Detail& one : details)
            if (one.name == name) return &one;
        return nullptr;
    }
};

/// Every failure that the framework throws. A cancellation is no failure: see `jumper::Cancelled` in `context.hpp`.
/// It holds at least one fault, and it holds all of them when a check finds several (P-04).
///
///     try { app.start(); }
///     catch (const jumper::Error& error) { std::cerr << error.report(); }
///
/// An Error is also the value of a failed `jumper::Result`. A class that derives from it adds a name to catch and no data,
/// so a copy as a plain Error loses nothing.
class Error : public std::exception {
public:
    Error(Code code, std::string reason);
    /// `code` and `reason` say what failed as a whole, such as "the application did not start". `faults` says why.
    Error(Code code, std::string reason, std::vector<Fault> faults);

    Code code() const noexcept;
    const std::string& reason() const& noexcept;
    /// In a fixed order: the same faults give the same list.
    const std::vector<Fault>& faults() const& noexcept;
    // On a temporary Error these return a copy, so `for (const jumper::Fault& fault : find(7).error().faults())` is safe.
    std::string reason() &&;
    std::vector<Fault> faults() &&;
    /// For people and logs: the first line with code and reason, then one line for each fault, code first, with its place
    /// and its fix.
    std::string report() const;
    /// The first line of `report()`: the code and the reason (ERR-03).
    const char* what() const noexcept override;

private:
    struct State;
    std::shared_ptr<const State> state_; // A copy never throws.
};

namespace codes {
/// `value()` was called on a `Result<T, E>` that holds an E, and E is no exception.
inline constexpr Code result_without_value{"JUMPER-BASE-0001"};
/// `error()` was called on a `Result` that holds a value.
inline constexpr Code result_without_error{"JUMPER-BASE-0002"};
/// Two files of one program do not agree about the field list of a struct: they give different lists, or one of them
/// takes the struct in a constructor and did not include its list. Details: `type` (the struct), and `seen_at` (the line
/// of the `settings` or `add` call whose file differs; `Config::bind` has no line). The fix says which file must
/// include the list.
inline constexpr Code two_field_lists{"JUMPER-BASE-0003"};
} // namespace codes

} // namespace jumper

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
