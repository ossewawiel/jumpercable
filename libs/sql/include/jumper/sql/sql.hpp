// jumper-sql: plain SQL on a database, through one bounded pool of connections. One include for a program that uses a
// database. The author of a driver includes <jumper/sql/driver.hpp> too, and so does a test that puts a driver of its
// own in the place of the real one. The driver for PostgreSQL is <jumper/postgres/postgres.hpp>.
// Contracts: DATA-01 to DATA-05, CTX-05, the database half of CLI-02. Records: D-67 to D-71, D-74, D-86, D-87.
//
//     struct Owner { long long id = 0; std::string last_name; std::optional<std::string> city; };   // with a field list
//
//     class Owners {                                                       // plain code: the default
//     public:
//         explicit Owners(jumper::SqlClient& db) : db_(db) {}              // app.add<Owners>(jumper::deps<jumper::SqlClient>{});
//         std::optional<Owner> find(long long id) {
//             return db_.sql("select id, last_name, city from owners where id = :id").param("id", id).query<Owner>().optional();
//         }
//         long long add(const Owner& owner) {
//             return db_.sql("insert into owners (last_name, city) values (:last_name, :city) returning id").param_source(owner).query<long long>().single();
//         }
//     };
//     int main(int argc, char** argv) {
//         return jumper::run(argc, argv, jumper::starters::async, jumper::starters::sql, jumper::starters::postgres, owners);
//     }
//
// In this file, in this order: `Sql`, `SqlValue`, `SqlRow`, `SqlQuery`, `SqlStatement`, `SqlConnection`, `SqlClient`, their
// awaiting forms, the starter, the codes. Each rule stands at the call that it belongs to:
//   - The text of a statement, its names and its parts (DATA-01): `jumper::Sql`.
//   - What a value can be: `SqlStatement::param`.
//   - What a row can be, and what fits (DATA-02): `SqlStatement::query`.
//   - The kinds of failure and their details (DATA-03): the codes, at the end.
//   - The pool, its settings and its times (DATA-04, DATA-05, CTX-05): `jumper::SqlClient`.
//   - Several statements on one connection, `begin` and `commit`: `jumper::SqlConnection`.
//
// Six rules hold everywhere:
//   1. SQL is text in quotes in the code. No call of this header takes SQL from a std::string, so no value of a
//      request becomes a part of a statement. A value goes beside the text under a name, and the database receives
//      the two apart.
//   2. The library converts nothing to make it fit. A column that does not fit what reads it is a failure, and the
//      fault names the column. What a database does with a value on its way into a column is its own affair: the
//      header of the driver says where it rounds.
//   3. A moment in time is the same moment on both sides: every session of the pool counts in UTC.
//   4. Every failure is a jumper::Error, and its code is its kind. The library repeats no statement. No failure
//      becomes an answer to a client by itself: a handler that knows what a kind means for its caller catches it, and
//      throws a `jumper::Problem`.
//   5. Every statement runs on a connection of the pool. A connection serves the next caller only when the answer to
//      its last statement has arrived and no transaction is open on it.
//   6. `--jumper-check` and `Application::check()` read the settings, and the starter of the driver checks the address.
//      They open no connection (CLI-02). A fault there has JUMPER-SQL-0016. In 0.1 that holds for the driver of
//      jumper-postgres. The address of a driver from outside is checked at the start, by `SqlDriver::check`, and
//      `--jumper-check` does not see its faults.
#pragma once

#include <jumper/async/async.hpp>
#include <jumper/base/describe.hpp>
#include <jumper/base/error.hpp>
#include <jumper/container/container.hpp>

#include <array>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <ratio>
#include <string>
#include <string_view>
#include <type_traits>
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

class SqlRow;

namespace detail {
struct sql_pool;   // The pool, its driver and its settings. Only the library sees inside.
struct sql_held;   // One connection that somebody keeps.
struct sql_result; // What the database answered to one statement.
void sql_parts(StarterRegistry& starter);
[[noreturn]] void sql_text_too_long(); // Throws JUMPER-SQL-0001. While the file compiles, its name is the compiler's message.
void sql_text_is_written_in_quotes();  // Never defined. Its name is the compiler's message.
} // namespace detail

/// The text of one statement. It is made from text in quotes, and from nothing else: that is how no value becomes a
/// part of a statement (DATA-01). It is a value, and a copy allocates nothing. A constant with SQL is declared with
/// this type, and never with `auto` or as a `const char*`:
///
///     inline constexpr jumper::Sql open_orders{"select id, customer from orders where paid_by is null"};
///     db_.sql(open_orders + jumper::Sql::when(customer.has_value(), " and customer = :customer") + " order by id")
///
/// Names. A name in the text is a colon and a C++ name, with nothing between them: `:id`, `:last_name`. One name may
/// stand in the text several times. Two colons are a cast, `:payload::jsonb`, and a colon before anything but a letter
/// or an underscore is left alone: `f(a := 1)`, `list[1:2]`. Nothing inside quotes or a comment is a name. Where a
/// colon stands before a letter and is no name, put a space after it: `list[low : high]`.
///   - A name stands where a value can stand, and nowhere else. `order by :column` sorts by one constant and by no
///     column: a choice of column is a choice between texts in quotes.
///   - The marker that the database itself uses, `$1` in PostgreSQL and `?` in MariaDB, is refused outside quotes: a
///     value has a name.
///
/// Parts. One statement is joined from at most 16 parts, and a part that `when` switched off counts: one more throws
/// jumper::Error with JUMPER-SQL-0001. The text must live as long as the program, which a text in quotes does.
class Sql {
public:
    /// The empty text.
    constexpr Sql() noexcept = default;
    /// From a text in quotes. An array of characters that the program can change does not compile.
    template <std::size_t N> consteval Sql(const char (&text)[N]) : parts_{std::string_view{text, N - 1}}, count_(1) {
        // Each character is read here, while the file compiles. So an array that the program can still change is refused.
        for (std::size_t at = 0; at < N; ++at)
            if ((text[at] == '\0') != (at == N - 1)) detail::sql_text_is_written_in_quotes();
    }
    // Not offered: text that was made while the program runs, and a pointer to a text.
    template <class T>
        requires(!std::is_array_v<T>)
    Sql(const T&) {
        constexpr bool is_pointer = std::is_pointer_v<T>;
        static_assert(!is_pointer || detail::never<T>, "jumper: this is a pointer to a text, and jumper::Sql takes only the text in quotes itself. A constant "
                                                       "with SQL is declared jumper::Sql, and not auto or const char*: "
                                                       "inline constexpr jumper::Sql open_orders{\"select ...\"};");
        static_assert(is_pointer || detail::never<T>, "jumper: SQL is text in quotes, and a value never becomes a part of it. Write the value as :name in the text, "
                                                      "and give it with .param(\"name\", value). A part that is not always there is "
                                                      "jumper::Sql::when(condition, \" and city = :city\"). A constant with SQL is declared jumper::Sql");
    }

    /// The two texts as one, with nothing between them: begin the second with a space.
    friend constexpr Sql operator+(Sql left, const Sql& right) {
        for (std::size_t part = 0; part < right.count_; ++part) {
            if (left.count_ == left.parts_.size()) detail::sql_text_too_long();
            left.parts_[left.count_] = right.parts_[part];
            if (((right.off_ >> part) & 1U) != 0) left.off_ = static_cast<std::uint16_t>(left.off_ | (1U << left.count_));
            ++left.count_;
        }
        return left;
    }
    /// `part` when the condition holds, and the same part switched off otherwise: for a filter that is not always
    /// there. Give the value of the filter in every case: the value of a part that is off is not sent.
    /// The library still knows the names of a part that is off. So it tells a filter that is off from a filter that
    /// somebody forgot to write: a `param` whose name stands in no part, on or off, throws JUMPER-SQL-0001.
    static constexpr Sql when(bool condition, const Sql& part) noexcept {
        Sql made = part;
        if (!condition) made.off_ = static_cast<std::uint16_t>((1U << made.count_) - 1U);
        return made;
    }

    /// The whole text, as the database gets it: without the parts that are off.
    std::string text() const {
        std::string whole;
        for (std::size_t part = 0; part < count_; ++part)
            if (((off_ >> part) & 1U) == 0) whole += parts_[part];
        return whole;
    }
    /// For the library: the parts that are off, with a space between them. The pool reads their names, and sends
    /// nothing of them.
    std::string absent() const {
        std::string whole;
        for (std::size_t part = 0; part < count_; ++part)
            if (((off_ >> part) & 1U) != 0) (whole += parts_[part]) += ' ';
        return whole;
    }

private:
    std::array<std::string_view, 16> parts_{};
    std::size_t count_ = 0;
    std::uint16_t off_ = 0; // One bit for each part: set when `when` switched it off.
};

/// One value on its way to the database or back, as a driver sees it. A program gives and takes C++ values, and meets
/// this struct in one place: `row.get<jumper::SqlValue>("column")`, for a column whose kind is not known before. A
/// driver, and a test with a driver of its own, fill it field by field, by name: a later field comes at the end.
struct SqlValue {
    enum class Kind : unsigned char {
        boolean,   ///< In `integer`: 0 or 1.
        integer,   ///< In `integer`. `width` says how wide it travels.
        real,      ///< In `real`.
        decimal,   ///< In `text`: the digits of a number with decimals, as the database writes them: `-10.50`. Only on the way back.
        text,      ///< In `text`, as UTF-8, with no zero byte.
        bytes,     ///< In `text`, byte for byte.
        timestamp, ///< In `integer`: a moment in time, in microseconds since 1970-01-01T00:00:00Z.
        other,     ///< In `text`: a value of a type that has no kind here, as the database wrote it. Only on the way back.
    };
    Kind kind = Kind::text; ///< Also for a null: a database wants to know what a null would have been.
    bool null = true;
    std::int64_t integer = 0;
    double real = 0;
    std::string text;
    /// For `integer` and `real`: 4 or 8, the bytes that hold the number. On the way to the database, a whole number of
    /// a C++ type of at most 32 bits has 4, and a real number always has 8. On the way back it is the width of the
    /// column: 4 for a column of at most 32 bits or of single precision.
    unsigned char width = 8;
};

namespace detail {

// One named value of a statement, or one list of them.
struct sql_named {
    std::string name;
    std::vector<SqlValue> values;
    bool is_list = false;
    bool from_fields = false; // From `param_source`: a `param` with the same name goes before it, and the next `param_source` replaces it.
};
// One statement before it runs: where it runs, its text and its values. Plain data that the library reads.
struct sql_call {
    sql_pool* pool = nullptr;       // Set for a statement of a client.
    std::shared_ptr<sql_held> held; // Set for a statement of a kept connection. Both null: that connection was moved from, which is JUMPER-SQL-0004.
    Sql text;
    std::vector<sql_named> values;
    std::chrono::nanoseconds limit{0}; // 0: none of its own.
    bool has_limit = false;
};
// One value of one row.
struct sql_cell {
    const sql_result* result;
    std::size_t row;
    std::size_t column;
};
// What a C++ type reads: the library checks it against the kind of a column, once for each result.
enum class sql_target : unsigned char { boolean, whole, real, small_real, text, bytes, moment, any };

// Each of these waits for the database, and throws what `jumper::SqlClient` and the codes say.
std::shared_ptr<const sql_result> sql_run(const sql_call& call);
Task<std::shared_ptr<const sql_result>> sql_run_later(sql_call call);
std::shared_ptr<sql_held> sql_take(sql_pool& pool);
void sql_give_back(sql_held& held) noexcept; // Does not wait.

std::size_t sql_rows(const sql_result& result) noexcept;
std::int64_t sql_affected(const sql_result& result) noexcept;
[[noreturn]] void sql_wrong_number_of_rows(const sql_result& result, bool none_is_fine);
// Checking: once for a result, before its rows, also when it has none. Each throws JUMPER-SQL-0002 for a column that
// is missing, that comes twice, or that is of a kind that the target does not read.
void sql_check_fields(const sql_result& result, const shape& fields, list_mark mark, std::string_view type);
void sql_check_only_column(const sql_result& result, sql_target target);
// Reading. Each throws JUMPER-SQL-0002 for what does not fit.
sql_cell sql_only_column(const sql_result& result, std::size_t row);
sql_cell sql_column(const sql_result& result, std::size_t row, std::string_view name);
void sql_read_fields(const sql_result& result, std::size_t row, const shape& fields, list_mark mark, std::string_view type, void* object);
// Checks the kind of the column first, so it throws for a column that the target does not read, also where the value is null.
bool sql_is_null(sql_cell at, sql_target target);
bool sql_boolean(sql_cell at);
std::int64_t sql_integer(sql_cell at, std::size_t bytes, bool is_signed);
double sql_real(sql_cell at, std::size_t bytes); // 4: a column of single precision, and no other.
std::string sql_text(sql_cell at);
std::vector<std::byte> sql_bytes(sql_cell at);
SqlValue sql_value(sql_cell at);
// The moment as a count of `numerator / denominator` seconds since 1970-01-01T00:00:00Z. A moment that this unit cannot
// hold exactly, or not in 64 bits, is refused: a database counts in microseconds.
std::int64_t sql_moment(sql_cell at, std::intmax_t numerator, std::intmax_t denominator);
// Binding. `sql_instant` throws JUMPER-SQL-0001 for a moment that a database cannot hold. What is below a microsecond
// is cut off toward the past, also before 1970, as `moment_parts` does: a field and a value of its own send the same moment.
std::int64_t sql_instant(std::intmax_t count, std::intmax_t numerator, std::intmax_t denominator);
std::int64_t sql_whole(std::uint64_t value); // Throws JUMPER-SQL-0001 above the largest signed number.
void sql_bind(sql_call& call, std::string_view name, std::vector<SqlValue> values, bool is_list); // Keeps the values. What is wrong with one is found when the statement runs.
void sql_bind_fields(sql_call& call, const shape& fields, list_mark mark, std::string_view type, const void* object);
void sql_limit(sql_call& call, std::chrono::nanoseconds limit);

template <class T> struct is_sys_time : std::false_type {};
template <class D>
    requires std::integral<typename D::rep>
struct is_sys_time<std::chrono::sys_time<D>> : std::true_type {};
template <class T>
inline constexpr bool sql_is_number = std::integral<T> && !std::same_as<T, bool> && !std::same_as<T, char> && !std::same_as<T, wchar_t> &&
                                      !std::same_as<T, char8_t> && !std::same_as<T, char16_t> && !std::same_as<T, char32_t>;
template <class T> inline constexpr bool sql_is_real = std::same_as<T, double> || std::same_as<T, float>;
// What one value can be, on its way in and on its way out.
template <class T>
inline constexpr bool sql_is_plain = std::same_as<T, bool> || sql_is_number<T> || sql_is_real<T> || std::same_as<T, std::string> || is_sys_time<T>::value ||
                                     std::same_as<T, std::vector<std::byte>>;
template <class T> inline constexpr bool sql_can_be_read = sql_is_plain<T> || std::same_as<T, SqlValue>;
template <class T> inline constexpr bool sql_can_be_read<std::optional<T>> = sql_is_plain<T>;
template <class T>
inline constexpr bool sql_is_text = !sql_is_plain<T> && !std::same_as<T, std::nullptr_t> && std::is_convertible_v<const T&, std::string_view>;
template <class T> inline constexpr bool sql_can_be_sent = sql_is_plain<T> || sql_is_text<T>;
template <class T> inline constexpr bool sql_can_be_sent<std::optional<T>> = sql_is_plain<T> || sql_is_text<T>;
// A std::vector of these is somebody's bytes, and never a list of numbers for `in (...)`.
template <class T> inline constexpr bool sql_is_small = std::same_as<T, unsigned char> || std::same_as<T, signed char> || std::same_as<T, char>;
template <class T> inline constexpr bool sql_is_list_of_values = false;
template <class T> inline constexpr bool sql_is_list_of_values<std::vector<T>> = sql_can_be_sent<T> && !std::same_as<T, std::byte> && !sql_is_small<T>;
template <class T> inline constexpr bool sql_is_list_of_small = false;
template <class T> inline constexpr bool sql_is_list_of_small<std::vector<T>> = sql_is_small<T>;

template <class T> constexpr SqlValue::Kind sql_kind() noexcept {
    if constexpr (std::same_as<T, bool>) return SqlValue::Kind::boolean;
    else if constexpr (sql_is_number<T>) return SqlValue::Kind::integer;
    else if constexpr (sql_is_real<T>) return SqlValue::Kind::real;
    else if constexpr (is_sys_time<T>::value) return SqlValue::Kind::timestamp;
    else if constexpr (std::same_as<T, std::vector<std::byte>>) return SqlValue::Kind::bytes;
    else return SqlValue::Kind::text;
}
// How wide a whole number travels: 4 for a C++ type whose every value fits in 32 bits with a sign, and 8 otherwise.
template <class T> constexpr unsigned char sql_width() noexcept {
    if constexpr (sql_is_number<T>) return (std::is_signed_v<T> ? sizeof(T) <= 4 : sizeof(T) < 4) ? 4 : 8;
    else return 8;
}
template <class T> constexpr sql_target sql_target_of() noexcept {
    if constexpr (is_optional<T>::value) return sql_target_of<typename T::value_type>();
    else if constexpr (std::same_as<T, SqlValue>) return sql_target::any;
    else if constexpr (std::same_as<T, bool>) return sql_target::boolean;
    else if constexpr (sql_is_number<T>) return sql_target::whole;
    else if constexpr (std::same_as<T, float>) return sql_target::small_real;
    else if constexpr (std::same_as<T, double>) return sql_target::real;
    else if constexpr (std::same_as<T, std::string>) return sql_target::text;
    else if constexpr (std::same_as<T, std::vector<std::byte>>) return sql_target::bytes;
    else return sql_target::moment;
}

template <class T> SqlValue sql_of(const T& value) {
    SqlValue made;
    made.null = false;
    if constexpr (std::same_as<T, bool>) made.kind = SqlValue::Kind::boolean, made.integer = value ? 1 : 0;
    else if constexpr (sql_is_number<T> && std::is_signed_v<T>) made.kind = SqlValue::Kind::integer, made.width = sql_width<T>(), made.integer = value;
    else if constexpr (sql_is_number<T>) made.kind = SqlValue::Kind::integer, made.width = sql_width<T>(), made.integer = sql_whole(value);
    else if constexpr (sql_is_real<T>) made.kind = SqlValue::Kind::real, made.real = value; // A float goes as the double that it is.
    else if constexpr (is_sys_time<T>::value)
        made.kind = SqlValue::Kind::timestamp,
        made.integer = sql_instant(value.time_since_epoch().count(), T::duration::period::num, T::duration::period::den);
    else if constexpr (std::same_as<T, std::vector<std::byte>>)
        made.kind = SqlValue::Kind::bytes, made.text.assign(reinterpret_cast<const char*>(value.data()), value.size());
    else if constexpr (is_optional<T>::value) {
        if (value) made = sql_of(*value);
        else made.kind = sql_kind<typename T::value_type>(), made.width = sql_width<typename T::value_type>(), made.null = true;
    } else {
        made.kind = SqlValue::Kind::text;
        if constexpr (std::is_pointer_v<std::decay_t<T>> && !std::is_array_v<T>) made.null = value == nullptr; // A null `const char*` is a null.
        if (!made.null) made.text = std::string{std::string_view{value}};
    }
    return made;
}

// One value as a list of one, and a list as it is.
template <class T> std::vector<SqlValue> sql_values(const T& value) {
    std::vector<SqlValue> all;
    if constexpr (sql_can_be_sent<T>) all.push_back(sql_of(value));
    else
        for (const typename T::value_type& one : value) all.push_back(sql_of(one));
    return all;
}

template <class T> T sql_read(sql_cell at) {
    if constexpr (is_optional<T>::value) {
        if (sql_is_null(at, sql_target_of<T>())) return std::nullopt;
        return sql_read<typename T::value_type>(at);
    } else if constexpr (std::same_as<T, SqlValue>) return sql_value(at);
    else if constexpr (std::same_as<T, bool>) return sql_boolean(at);
    else if constexpr (sql_is_number<T>) return static_cast<T>(sql_integer(at, sizeof(T), std::is_signed_v<T>));
    else if constexpr (sql_is_real<T>) return static_cast<T>(sql_real(at, sizeof(T)));
    else if constexpr (std::same_as<T, std::string>) return sql_text(at);
    else if constexpr (std::same_as<T, std::vector<std::byte>>) return sql_bytes(at);
    else {
        using duration = typename T::duration;
        return T{duration{static_cast<typename duration::rep>(sql_moment(at, duration::period::num, duration::period::den))}};
    }
}

// How a result becomes values of T: one check of its columns, and one read for each row.
template <class T> struct sql_reader {
    std::function<void(const sql_result&)> check; // Empty for a row function: only a row can tell what it reads.
    std::function<T(const sql_result&, std::size_t)> read;
};

template <class T> std::vector<T> sql_list(const sql_result& result, const sql_reader<T>& reader) {
    if (reader.check) reader.check(result);
    std::vector<T> all;
    const std::size_t rows = sql_rows(result);
    all.reserve(rows);
    for (std::size_t row = 0; row < rows; ++row) all.push_back(reader.read(result, row));
    return all;
}
template <class T> T sql_single(const sql_result& result, const sql_reader<T>& reader) {
    if (reader.check) reader.check(result);
    if (sql_rows(result) != 1) sql_wrong_number_of_rows(result, false);
    return reader.read(result, 0);
}
template <class T> std::optional<T> sql_optional(const sql_result& result, const sql_reader<T>& reader) {
    if (reader.check) reader.check(result);
    if (sql_rows(result) > 1) sql_wrong_number_of_rows(result, true);
    if (sql_rows(result) == 0) return std::nullopt;
    return reader.read(result, 0);
}
template <class T> Task<std::vector<T>> sql_list_later(sql_call call, sql_reader<T> reader) {
    const std::shared_ptr<const sql_result> result = co_await sql_run_later(std::move(call));
    co_return sql_list<T>(*result, reader);
}
template <class T> Task<T> sql_single_later(sql_call call, sql_reader<T> reader) {
    const std::shared_ptr<const sql_result> result = co_await sql_run_later(std::move(call));
    co_return sql_single<T>(*result, reader);
}
template <class T> Task<std::optional<T>> sql_optional_later(sql_call call, sql_reader<T> reader) {
    const std::shared_ptr<const sql_result> result = co_await sql_run_later(std::move(call));
    co_return sql_optional<T>(*result, reader);
}
inline Task<std::int64_t> sql_update_later(sql_call call) {
    const std::shared_ptr<const sql_result> result = co_await sql_run_later(std::move(call));
    co_return sql_affected(*result);
}

template <class T> sql_reader<T> sql_reader_of(list_mark mark) {
    if constexpr (described<T>) {
        return sql_reader<T>{[mark](const sql_result& result) { sql_check_fields(result, shape_of<T>(), mark, type_name<T>()); },
                             [mark](const sql_result& result, std::size_t row) {
                                 T value{};
                                 sql_read_fields(result, row, shape_of<T>(), mark, type_name<T>(), &value);
                                 return value;
                             }};
    } else {
        return sql_reader<T>{[](const sql_result& result) { sql_check_only_column(result, sql_target_of<T>()); },
                             [](const sql_result& result, std::size_t row) { return sql_read<T>(sql_only_column(result, row)); }};
    }
}
template <class F> using sql_row_of = std::remove_cvref_t<std::invoke_result_t<F&, const SqlRow&>>;

// The sentences that the calls below share.
template <class T> constexpr bool sql_value_checked() {
    constexpr bool typed = !std::same_as<T, std::nullopt_t> && !std::same_as<T, std::nullptr_t>;
    constexpr bool narrow = sql_is_list_of_small<T>;
    constexpr bool fits = sql_can_be_sent<T> || sql_is_list_of_values<T>;
    static_assert(typed, "jumper: a null needs a type, because the database asks what it would have been. Give the std::optional that holds the value, "
                         "or an empty one: std::optional<long long>{}");
    static_assert(!narrow, "jumper: bytes are a std::vector<std::byte>. A std::vector of numbers is a list for `in (:name)`, and a std::vector of char "
                           "or of unsigned char is neither");
    static_assert(!typed || narrow || fits,
                  "jumper: a value for a statement is a bool, a whole number, a double, a text, a std::chrono::system_clock::time_point, a "
                  "std::vector<std::byte>, a std::optional of those, or a std::vector of those for `in (:name)`. Write an enum as its word, give "
                  "a number that must stay exact as a text with a cast in the statement, and give the fields of a struct with .param_source(object)");
    return fits;
}
template <class S> constexpr bool sql_source_checked() {
    constexpr bool has_list = described<S>;
    static_assert(has_list, "jumper: param_source takes a struct with a field list. The struct needs constexpr auto describe(jumper::type<T>) in its own "
                            "namespace, in a header that this file includes. One value is .param(\"name\", value)");
    return has_list;
}
// A row gives a field one column. No column fills a list, a duration or a struct, so a struct with one of them fits no row.
template <class V> inline constexpr bool sql_no_column = is_duration<V>::value || described<V> || (is_list<V>::value && !is_bytes<V>);
template <class V> inline constexpr bool sql_no_column<std::optional<V>> = sql_no_column<V>;
template <class L> inline constexpr bool sql_fills_each = false;
template <class S, class... E> inline constexpr bool sql_fills_each<list_of<S, E...>> = ((E::skipped || !sql_no_column<typename E::value>) && ...);
template <class T> inline constexpr bool sql_fits_a_row = true;
template <class T>
    requires described<T>
inline constexpr bool sql_fits_a_row<T> = sql_fills_each<std::remove_cvref_t<decltype(describe(type<T>{}))>>;
template <class T> constexpr bool sql_row_checked() {
    constexpr bool fits = (described<T> && std::is_default_constructible_v<T>) || sql_can_be_read<T>;
    static_assert(fits, "jumper: query<T>() reads a struct with a field list, or one value: a bool, a whole number, a double, a std::string, a "
                        "std::chrono::system_clock::time_point, a std::vector<std::byte>, or a std::optional of those. A struct needs constexpr auto "
                        "describe(jumper::type<T>) in its own namespace, in a header that this file includes. A row that no field list can hold is "
                        "read by a function: .query([](const jumper::SqlRow& row) { return Owner{row.get<long long>(\"id\")}; })");
    static_assert(!fits || sql_fits_a_row<T>,
                  "jumper: a field of this struct is a std::vector, a duration or another struct, and no column of a row fills one. Give query<T>() a "
                  "struct with only the fields that have a column, or make the value in a function: .query([](const jumper::SqlRow& row) { return "
                  "Owner{row.get<long long>(\"id\")}; }). A std::vector<std::byte> is bytes, and a column fills it");
    return fits && sql_fits_a_row<T>;
}
template <class F, class = void> inline constexpr bool sql_makes_a_value = false;
template <class F>
inline constexpr bool sql_makes_a_value<F, std::void_t<std::invoke_result_t<F&, const SqlRow&>>> =
    std::is_object_v<sql_row_of<F>> && !std::is_base_of_v<task_mark, sql_row_of<F>>;
template <class F> constexpr bool sql_function_checked() {
    constexpr bool fits = std::is_invocable_v<F&, const SqlRow&> && std::copy_constructible<F>;
    constexpr bool gives = sql_makes_a_value<F>;
    static_assert(fits, "jumper: query(function) takes a function that makes one value from one row: [](const jumper::SqlRow& row) { return "
                        "Owner{row.get<long long>(\"id\")}; }. For a struct with a field list, write query<Owner>()");
    static_assert(!fits || gives, "jumper: the function of query(function) is a plain function that returns one value for each row, and .list() gives "
                                  "the values. It returns nothing, a reference to nothing of its own, or a task. It does not wait: await what it needs "
                                  "before the statement, or after it");
    return fits && gives;
}
// What Spring's JdbcTemplate has, and a guess at a transaction. Each call fails with a sentence that says what to write.
class sql_not_offered {
public:
    template <class... A> void query(A&&...) const {
        static_assert(never<A...>, "jumper: a statement begins with sql(...): db.sql(\"select ... where id = :id\").param(\"id\", id).query<Owner>().list(), "
                                   "or .single(), or .optional()");
    }
    template <class... A> void update(A&&...) const {
        static_assert(never<A...>, "jumper: a statement begins with sql(...): db.sql(\"update ... where id = :id\").param(\"id\", id).update()");
    }
    template <class... A> void execute(A&&...) const {
        static_assert(never<A...>, "jumper: a statement begins with sql(...): db.sql(\"...\").update() runs a statement, and tells how many rows it wrote");
    }
    template <class... A> void begin(A&&...) const {
        static_assert(never<A...>, "jumper: a transaction handle comes with jumper-tx, after 0.1. Today, keep one connection and send the words yourself: "
                                   "auto one = db.connection(); one.sql(\"begin\").update(); ... one.sql(\"commit\").update();");
    }
    template <class... A> void transaction(A&&... a) const { begin(std::forward<A>(a)...); }
};

} // namespace detail

/// One row, for the function of `query(function)`. It lives only during that call: keep what `get` returns, and never
/// the row.
class SqlRow {
public:
    /// The value of the column with this name, in small or capital letters. T is a bool, a whole number, a double, a
    /// std::string, a std::chrono::system_clock::time_point (or another std::chrono::sys_time that counts in whole
    /// numbers), a std::vector<std::byte>, or a std::optional of those: what fits is at `SqlStatement::query`. For a
    /// column whose kind is not known before, T is jumper::SqlValue, which reads every column and every null.
    /// It throws jumper::Error with JUMPER-SQL-0002 for a column that is not there, that two columns share, that is of
    /// another kind, or that is null for a T that is no std::optional. The kind is checked before the value: a column
    /// of text that is read as a std::optional<long long> throws, also in a row where it is null.
    ///
    ///     row.get<std::optional<std::string>>("site_id")
    template <class T> T get(std::string_view column) const {
        constexpr bool fits = detail::sql_can_be_read<T>;
        static_assert(fits, "jumper: get<T> reads a bool, a whole number, a double, a std::string, a std::chrono::system_clock::time_point, a "
                            "std::vector<std::byte>, or a std::optional of those. Read an enum as its word, and compare the word");
        if constexpr (fits) return detail::sql_read<T>(detail::sql_column(*result_, row_, column));
        else return detail::never_returns<T>();
    }

    // Not offered: a column by its number.
    template <class T> T get(std::nullptr_t) const {
        static_assert(detail::never<T>, "jumper: a column is read by its name: row.get<long long>(\"id\")");
        return detail::never_returns<T>();
    }

    SqlRow(const detail::sql_result& result, std::size_t row) noexcept : result_(&result), row_(row) {} // For the library.
    SqlRow(const SqlRow&) = delete; // A row does not outlive the call that got it.
    SqlRow& operator=(const SqlRow&) = delete;

private:
    const detail::sql_result* result_;
    std::size_t row_;
};

namespace detail {
// The reader of `query(function)`: no check of the columns, and the function for each row.
template <class T, class F> sql_reader<T> sql_reader_with(F function) {
    return sql_reader<T>{{}, [function](const sql_result& result, std::size_t row) mutable { return function(SqlRow{result, row}); }};
}
} // namespace detail

/// The rows of a statement, as values of T. Each call runs the statement and waits for the whole answer on this thread.
/// When a call throws JUMPER-SQL-0002 or JUMPER-SQL-0003, the statement has run: what an `insert ... returning` wrote
/// stays, unless a transaction undoes it.
template <class T> class [[nodiscard("jumper: query(...) runs nothing yet. End it with .list(), .single() or .optional()")]] SqlQuery {
public:
    /// Every row, in the order of the database. No row gives an empty list.
    [[nodiscard]] std::vector<T> list() const { return detail::sql_list<T>(*detail::sql_run(call_), reader_); }
    /// The one row. No row, and more than one, throw jumper::Error with JUMPER-SQL-0003.
    [[nodiscard]] T single() const { return detail::sql_single<T>(*detail::sql_run(call_), reader_); }
    /// The one row, or nothing when there is none. More than one throws jumper::Error with JUMPER-SQL-0003.
    [[nodiscard]] std::optional<T> optional() const { return detail::sql_optional<T>(*detail::sql_run(call_), reader_); }

    SqlQuery(detail::sql_call call, detail::sql_reader<T> reader) : call_(std::move(call)), reader_(std::move(reader)) {} // For the library.

private:
    detail::sql_call call_;
    detail::sql_reader<T> reader_;
};

/// One statement with its values, in plain code. `param`, `param_source` and `timeout` change it, and `query` and
/// `update` run it. It is a value: a copy has values of its own, and it may run more than once. It is for one thread
/// at a time.
class [[nodiscard("jumper: sql(...) runs nothing yet. End it with .update(), or with .query<T>() and .list(), .single() or .optional()")]] SqlStatement {
public:
    /// The value for `:name` in the text. It is copied now. In a chain, each of these calls hands the statement on. On
    /// a statement that has a name, it changes that statement: `statement.param("id", id);`.
    ///
    /// A value is a bool, a whole number, a double or a float, a text, a std::chrono::system_clock::time_point (or
    /// another std::chrono::sys_time that counts in whole numbers), or a std::vector<std::byte>. A std::optional of
    /// those is a null when it is empty, and a `const char*` that is null is a null. There is no value for an enum:
    /// write its word. A number with decimals that must stay exact, such as money, is a text with a cast in the
    /// statement: `:amount::numeric`.
    ///   - The C++ type of a whole number decides how wide it travels: a type of at most 32 bits as a number of 32
    ///     bits, and a wider one as a number of 64 bits. An unsigned type of 32 bits travels as 64. To a database these
    ///     are two types, and the header of the driver says where that shows. `long` has 32 bits on Windows and 64
    ///     elsewhere: write `int` or `long long`.
    ///   - A std::vector of values is a list: it becomes one value for each element, with commas between them. Its
    ///     place is inside the brackets of `in (:ids)`. An empty list throws JUMPER-SQL-0001 when the statement runs,
    ///     and only when the text that is sent holds its name. So `Sql::when(!ids.empty(), " and id in (:ids)")` with
    ///     `.param("ids", ids)` is right for an empty list too.
    ///   - In a value for `like`, `%` and `_` keep their meaning: the library escapes nothing. To find one of them as
    ///     itself, name an escape character in the statement, `like :start escape '!'`, and put it before each in the
    ///     value.
    ///   - A text holds no zero byte: such a value throws JUMPER-SQL-0001, when the statement runs and the text that
    ///     is sent holds its name. An array of characters is read up to its first zero, as C reads it.
    ///   - A text for a column of another type is cast in the statement: `:id::uuid`, `:born::date`. A text that does
    ///     not fit its cast, such as `abc` for a UUID, fails in the database: see `jumper::codes::value_refused`.
    ///
    /// Which value counts. Every name in the text needs a value: a name without one throws JUMPER-SQL-0001 when the
    /// statement runs. So does a `param` whose name stands in no part of the text, on or off (`Sql::when`): a filter
    /// that somebody forgot to write does not pass in silence. A second `param` with one name replaces the first. A
    /// `param` goes before a field of `param_source` with the same name, whichever of the two calls came first.
    template <class V> SqlStatement& param(std::string_view name, const V& value) & {
        if constexpr (detail::sql_value_checked<V>()) detail::sql_bind(call_, name, detail::sql_values(value), !detail::sql_can_be_sent<V>);
        return *this;
    }
    template <class V> SqlStatement param(std::string_view name, const V& value) && {
        if constexpr (detail::sql_value_checked<V>()) detail::sql_bind(call_, name, detail::sql_values(value), !detail::sql_can_be_sent<V>);
        return std::move(*this);
    }
    // Not offered: a value without a name, for a `?` in the text, and a name that is no text.
    template <class V> SqlStatement& param(const V&) {
        static_assert(detail::never<V>, "jumper: a value has a name. Write :id in the text, and .param(\"id\", id)");
        return *this;
    }
    template <class V> SqlStatement& param(std::nullptr_t, const V&) {
        static_assert(detail::never<V>, "jumper: a value has a name. Write :id in the text, and .param(\"id\", id)");
        return *this;
    }
    template <class... A> SqlStatement& params(A&&...) {
        static_assert(detail::never<A...>, "jumper: give each value with .param(\"name\", value), or the fields of a struct with .param_source(object)");
        return *this;
    }
    /// A value for each field of a struct with a field list, under the name of the field as SQL spells it: `:last_name`.
    /// The fields are copied now. A field whose name the text does not hold is not sent: a struct may have more fields
    /// than the statement uses. A second `param_source` takes the place of the first, so one statement runs for one
    /// struct after the other:
    ///
    ///     for (const Line& line : lines) insert.param_source(line).update();
    ///
    /// A field that is a duration, a list or another struct throws jumper::Error with JUMPER-SQL-0001 when the text
    /// holds its name, and is left alone otherwise.
    template <class S> SqlStatement& param_source(const S& object, detail::list_mark mark = detail::mark_of<S>()) & {
        if constexpr (detail::sql_source_checked<S>()) detail::sql_bind_fields(call_, detail::shape_of<S>(), mark, detail::type_name<S>(), &object);
        return *this;
    }
    template <class S> SqlStatement param_source(const S& object, detail::list_mark mark = detail::mark_of<S>()) && {
        if constexpr (detail::sql_source_checked<S>()) detail::sql_bind_fields(call_, detail::shape_of<S>(), mark, detail::type_name<S>(), &object);
        return std::move(*this);
    }
    /// A time limit for this statement, on the clock of the application. It counts from the call that runs the
    /// statement, so the wait for a connection is inside it. When it ends during that wait, no statement was sent,
    /// and the call throws as every call that found no connection: see "Which code" at `jumper::SqlClient`.
    /// When it ends while the statement runs, the library asks the database to give the statement up, and the call
    /// ends when the database has answered: with JUMPER-SQL-0010, or with the result when the statement had finished
    /// all the same. The database has 5 seconds of real time for that answer. After those
    /// the call throws JUMPER-SQL-0010 with `answered` as `no`, and the connection is closed.
    /// A limit that is not above zero throws jumper::Error with JUMPER-SQL-0001. `jumper::with_timeout` around an
    /// awaited statement works too. It ends the wait at once, with jumper::DeadlineExceeded and without the code of
    /// the database, and the database is asked to give the statement up all the same.
    SqlStatement& timeout(std::chrono::nanoseconds limit) & {
        detail::sql_limit(call_, limit);
        return *this;
    }
    SqlStatement timeout(std::chrono::nanoseconds limit) && {
        detail::sql_limit(call_, limit);
        return std::move(*this);
    }

    /// The rows as T. End with `.list()`, `.single()` or `.optional()`.
    ///   - T is a struct with a field list: each field is read from the column with the field's name, as SQL spells
    ///     it: `last_name`. Small and capital letters count as the same. The order of the columns does not matter, a
    ///     column that no field asks for is dropped, and every field needs its column. No column fills a list, a
    ///     duration or another struct, so a struct with such a field does not compile here. Bytes are no list.
    ///   - T is one value, such as `long long` or `std::string`: the result has exactly one column.
    ///
    /// What fits (DATA-02). A bool reads a boolean. A whole number reads a whole number that fits in it. A double reads
    /// a real number, and a whole number that it holds exactly. A float reads a real number of single precision, and
    /// no other. A std::string reads text, and a number with decimals as the digits that the database wrote: "10.50".
    /// No double reads a number with decimals: read the text, or cast the column in the statement. A time point reads
    /// a moment in time. A std::vector<std::byte> reads bytes. A std::optional reads a null as empty. A field of a
    /// struct reads what a value of its type reads.
    /// Nothing is converted to make it fit. A column of a kind that is not in this list, such as a date, is cast in the
    /// statement: `birth_date::text`. The header of the driver says which type of the database is which kind.
    ///
    /// What does not fit throws jumper::Error with JUMPER-SQL-0002, and the fault names the column, and the field when
    /// there is one. The columns are checked once for each result, before its rows, also when it has no row: a column
    /// that is missing, a name that two columns have, and a column of another kind. A null for something that is no
    /// std::optional, and a number that is too large, are found at the row that has them.
    template <class T> SqlQuery<T> query(detail::list_mark mark = detail::mark_of<T>()) const {
        if constexpr (detail::sql_row_checked<T>()) return SqlQuery<T>{call_, detail::sql_reader_of<T>(mark)};
        else return detail::never_returns<SqlQuery<T>>();
    }
    /// The rows as what the function makes of each: it reads a column by its name with `jumper::SqlRow::get<T>`. The
    /// function runs on this thread, after the whole answer has arrived.
    /// It runs only for a row. So a column that it names wrongly is found by the first row, and a result without rows
    /// passes: test such a function with a row.
    template <class F> auto query(F function) const {
        if constexpr (detail::sql_function_checked<F>()) {
            using T = detail::sql_row_of<F>;
            return SqlQuery<T>{call_, detail::sql_reader_with<T, F>(std::move(function))};
        }
    }
    // Not offered: a type and a function together.
    template <class T, class F> void query(F&&) const {
        static_assert(detail::never<F>, "jumper: query<T>() reads a row by the field list of T, and takes no function. With a function of your own, "
                                        "leave the type out: .query([](const jumper::SqlRow& row) { return Owner{row.get<long long>(\"id\")}; })");
    }
    /// Runs the statement, and returns how many rows it wrote: for an `insert`, an `update` and a `delete`, the rows
    /// that it added, matched or removed. A row that an `update` matched counts, also when its values stayed as they
    /// were. For every other statement it returns 0.
    /// It runs a statement of any kind, and drops rows that come back: `begin`, `call`, and a `select` that is run for
    /// what it does. One kind is refused, with JUMPER-SQL-0013: a statement that wants data from the program or sends
    /// a stream, such as PostgreSQL's `copy ... from stdin`. Through the client, `set` is refused and `begin` throws, as
    /// `SqlClient::sql` says.
    std::int64_t update() const { return detail::sql_affected(*detail::sql_run(call_)); }

    explicit SqlStatement(detail::sql_call call) : call_(std::move(call)) {} // For the library.

private:
    detail::sql_call call_;
};

/// One connection of the pool, kept for several statements: for statements that must see each other's work, for
/// `begin` and `commit`, and for whatever changes the session, such as `set` or a temporary table.
///
///     jumper::SqlConnection one = db_.connection();
///     one.sql("begin").update();                               // or "begin isolation level serializable"
///     one.sql("update account set balance = balance - :amount where id = :from").param("amount", amount).param("from", from).update();
///     one.sql("update account set balance = balance + :amount where id = :to").param("amount", amount).param("to", to).update();
///     one.sql("commit").update();
///
/// Giving it back. The destructor gives the connection back, and does not wait. Before anybody else gets it, the pool
/// undoes a transaction that is still open, and puts the session back as it was after the login: its settings, its
/// locks and its temporary tables are gone. A statement that the caller prepared with `prepare` in SQL of his own is
/// gone too, but in the case that the header of the driver names. A connection that cannot be put back is closed. So a
/// function that ends early, with an exception or without, commits nothing. There is one exception: a `commit` that did
/// not come to its end may have saved the work, or not. When its connection was lost, the fault has `answered` as `no`.
/// When its work was cancelled, the call ends with jumper::Cancelled, which tells nothing about it.
///
/// A transaction that failed. When a statement fails inside a transaction, and the database has ended the transaction
/// or takes nothing more in it, the connection takes one kind of statement only: one that begins with the word
/// `rollback`. Every other one throws jumper::Error with JUMPER-SQL-0004 (`why` is `failed_transaction`), and is not
/// sent. `commit` is among them: PostgreSQL answers a `commit` after a failure without an error and saves nothing, so
/// a failure that the code swallowed would pass in silence.
///   - The pool reads the first word of the statement for this. White space and comments before the word do not
///     count, and neither do capital letters.
///   - `rollback to savepoint` passes, and can make the transaction whole again: the database says so in its answer.
///   - `abort`, which PostgreSQL takes for `rollback`, and `end`, which it takes for `commit`, are refused like every
///     other statement. Write `rollback`.
///   - The rule also holds after a `commit` that failed by itself, as a rule that the database checks at the end can
///     make it. The database has ended the transaction then, and the connection still wants its `rollback` before the
///     next `begin`.
///
/// A connection that broke. After JUMPER-SQL-0011, after JUMPER-SQL-0018, and after JUMPER-SQL-0010 with `answered` as
/// `no`, a kept connection is of no more use. Every later statement on it throws JUMPER-SQL-0004 (`why` is `lost`), and
/// nothing is sent: take a new connection. A transaction that was open on it is not committed: the database undoes it
/// when the connection closes. The one exception is the `commit` of "Giving it back".
///
/// Use. It is for one thread at a time, and one statement at a time: a second statement while the first has not ended
/// throws JUMPER-SQL-0004. So does a statement that is kept longer than its connection.
///   - While it is kept, the connection counts as in use. A piece of work that keeps one and asks for a second can
///     wait for itself: when every connection is kept by such callers, each waits the whole `connection-timeout`, and
///     fails with JUMPER-SQL-0012.
///   - A statement that goes through the client meanwhile runs on another connection, outside the transaction. It
///     does not see what this connection has not committed. When it waits for a row that this connection has locked,
///     it waits with no limit of its own, and the database sees no deadlock. Send every statement of one piece of
///     work over the kept connection.
/// This is no transaction handle: nothing checks that `commit` was reached. The handle comes with jumper-tx (D-71).
class [[nodiscard("jumper: a connection that is not kept goes back at once. Write jumper::SqlConnection one = db.connection();")]] SqlConnection final {
public:
    /// A statement that runs on this connection.
    SqlStatement sql(Sql text) const& { return SqlStatement{detail::sql_call{nullptr, held_, text, {}}}; }
    // Not offered: a statement on a connection that nobody keeps.
    template <class T = void> SqlStatement sql(Sql text) && {
        static_assert(detail::never<T>, "jumper: this connection goes back before its statement runs. Keep it first: jumper::SqlConnection one = "
                                        "db.connection(); one.sql(\"...\")");
        return SqlStatement{detail::sql_call{nullptr, held_, text, {}}};
    }

    explicit SqlConnection(std::shared_ptr<detail::sql_held> held) noexcept : held_(std::move(held)) {} // For the library.
    SqlConnection(SqlConnection&& other) noexcept : held_(std::move(other.held_)) {}
    SqlConnection& operator=(SqlConnection&& other) noexcept {
        if (this != &other) {
            if (held_) detail::sql_give_back(*held_);
            held_ = std::move(other.held_);
        }
        return *this;
    }
    ~SqlConnection() {
        if (held_) detail::sql_give_back(*held_);
    }

private:
    std::shared_ptr<detail::sql_held> held_;
};

/// A component of the starter `sql`: runs statements from plain code.
/// Every call is safe from any thread, with two exceptions, which are those of every plain wait for an event loop.
/// On an event loop it throws jumper::Error with JUMPER-ASYNC-0001: an awaiting function takes a
/// `jumper::AwaitingSqlClient&`. Inside `jumper::blocking` it throws JUMPER-ASYNC-0002: await the awaiting client
/// before or after that call.
///
/// The pool. Its settings keep the names that Spring Boot gives them:
///   - `jumper.datasource.url`: where the database is, as the driver reads it: `postgresql://localhost:5432/shop`. The
///     same address with `jdbc:` before it is read too. It has no default. It holds no user and no password: an
///     address with one is a fault, and the report of that fault does not repeat the address. `--jumper-config` prints
///     this setting as it was written.
///   - `jumper.datasource.username` and `jumper.datasource.password`. The password is a secret: no fault, no log line and
///     no dump of the settings shows it. Keep it out of a file: the variable `JUMPER_DATASOURCE_PASSWORD` of the
///     environment sets it.
///   - `jumper.datasource.hikari.maximum-pool-size`, 10, and at least 1: the most connections that are open at one
///     time. The pool opens its first connection at the start, and the start fails with JUMPER-SQL-0015 when it
///     cannot. It opens the others when they are needed. A driver may open one more for a moment, to ask the database
///     to give a statement up. No statement runs on that one.
///   - `jumper.datasource.hikari.connection-timeout`, 30s, and at least 250ms: how long a call waits for a connection.
///     Past it, the call throws, as a rule with JUMPER-SQL-0012, and the fault states the size of the pool and how
///     many connections are in use (DATA-04).
///   - `jumper.datasource.max-answer-size`, 10MB, and at least 1KB: the most that the answer to one statement may
///     hold, as the driver counts it: its header says how. 0.1 reads an answer whole, so without a limit one
///     statement can take the memory of the process. A larger answer throws JUMPER-SQL-0018, and the pool drops that
///     connection. The limit is for each statement: every connection of the pool can hold one such answer at the
///     same moment, and the rows that a call builds from it come on top. Spring Boot has no such setting. Write
///     `limit` in a statement whose answer grows with the table.
///
/// Its times. Two are counted on the clock of the application (`jumper::Clock`), as every limit of work is, so a test
/// with a clock of its own moves them: `connection-timeout` as the wait of a caller, and `timeout(...)` of a statement.
/// Three are real time, because a database does not follow the clock of a test:
///   - Opening one connection, with its login, takes at most `connection-timeout`. Past it, the attempt is given up.
///   - A database that was asked to give a statement up has 5 seconds to answer. So has one that is asked to put a
///     kept connection back.
///   - A connection that nobody used for 10 minutes is closed.
///
/// Which code a call gets that found no connection. The state of the pool at that moment decides, whichever limit
/// ended the wait: `connection-timeout`, or `timeout(...)` of the statement.
///   - The pool has a connection open: JUMPER-SQL-0012. Every connection was in use, or still being opened.
///   - The pool has none open: JUMPER-SQL-0015, with what the last attempt to open one said. When no attempt has
///     ended yet, `said` is absent: a short `timeout(...)` can end while a healthy database still logs in. An attempt
///     that fails while none is open ends the calls that wait at once, with the same code: the library does not try
///     again for them.
///
/// A statement, and the work that runs it (DATA-05, CTX-05):
///   - A statement takes a connection, runs, and gives the connection back. It has no time limit of its own, unless
///     `timeout(...)` gives it one.
///   - The work that makes the call can have a time limit: a request has `server.request-timeout`. The wait for a
///     connection and the statement take no longer than what is left of it. When that limit ends the call, or the
///     work is asked to end, the call ends as every wait does: with jumper::Cancelled. A call for work that has no
///     time left sends nothing.
///   - A statement that must end early is given up at the database: the library asks the database to stop it, and
///     waits for the answer after the caller has gone. The connection serves nobody else until the statement has
///     ended there and the database has taken the request to give it up. A connection that is not clean after 5
///     seconds is closed. So is one that broke, and one that was idle when the other side closed it.
///   - Before the pool has started, so in a constructor, and after it has stopped, a statement throws jumper::Error
///     with JUMPER-SQL-0004 (`why` is `not_running`).
///   - At the stop, the pool stops after every component that uses it. It lets the statements that still run end
///     within what is left of `jumper.stop.timeout`, less one second. Then it asks the database to give them up, and
///     closes every connection.
class SqlClient final : public detail::sql_not_offered {
public:
    /// A statement that runs on any connection of the pool: it takes one, runs, and gives it back.
    ///
    ///     db_.sql("select id, last_name, city from owners where last_name like :start").param("start", start + "%").query<Owner>().list()
    ///
    /// Such a statement must leave nothing on its connection for the next caller. Two things are checked:
    ///   - A statement whose first word is `set` is refused, with JUMPER-SQL-0004 (`why` is `session_setting`), and is
    ///     not sent: `set role`, `set search_path`, a setting for a tenant. It would change a session that the next
    ///     caller gets, and the next statement of this caller can run on another one. White space, comments and
    ///     capital letters before the word do not count.
    ///   - A statement that leaves a transaction open, such as `begin`, throws JUMPER-SQL-0004 (`why` is
    ///     `transaction_left_open`), and the pool undoes that transaction.
    /// The library cannot see the rest: `select set_config(...)`, a `prepare`, a lock of the session and a temporary
    /// table stay where they were made. All of these belong on a kept connection, which is put back as it was when it
    /// is given back: `jumper::SqlConnection one = db.connection();`.
    SqlStatement sql(Sql text) const { return SqlStatement{detail::sql_call{state_, nullptr, text, {}}}; }
    /// Takes one connection out of the pool, and waits for one as a statement does.
    SqlConnection connection() const { return SqlConnection{detail::sql_take(*state_)}; }

    explicit SqlClient(detail::sql_pool& state) noexcept : state_(&state) {} // For the library.
    SqlClient(const SqlClient&) = delete;
    SqlClient& operator=(const SqlClient&) = delete;

private:
    detail::sql_pool* state_;
};

/// The rows of a statement, in awaiting code: the calls of `jumper::SqlQuery`, and each gives a task. The task holds
/// the statement and its values, so it may be returned and awaited later. It holds a copy of the function of
/// `query(function)` too: what that function took by reference must live until the task has ended.
template <class T> class [[nodiscard("jumper: query(...) runs nothing yet. End it with co_await and .list(), .single() or .optional()")]] AwaitingSqlQuery {
public:
    Task<std::vector<T>> list() const { return detail::sql_list_later<T>(call_, reader_); }
    Task<T> single() const { return detail::sql_single_later<T>(call_, reader_); }
    Task<std::optional<T>> optional() const { return detail::sql_optional_later<T>(call_, reader_); }

    AwaitingSqlQuery(detail::sql_call call, detail::sql_reader<T> reader) : call_(std::move(call)), reader_(std::move(reader)) {} // For the library.

private:
    detail::sql_call call_;
    detail::sql_reader<T> reader_;
};

/// One statement with its values, in awaiting code: the calls of `jumper::SqlStatement`, with the same rules. `update`
/// gives a task, and so does each call that ends a `query`. The function of `query(function)` is a plain function: it
/// runs on the event loop, after the answer has arrived, and it does not wait.
///
///     const std::vector<Owner> found = co_await db_.sql("select id, last_name, city from owners").query<Owner>().list();
class [[nodiscard("jumper: sql(...) runs nothing yet. End it with co_await and .update(), or with .query<T>() and .list(), .single() or .optional()")]]
AwaitingSqlStatement {
public:
    template <class V> AwaitingSqlStatement& param(std::string_view name, const V& value) & {
        if constexpr (detail::sql_value_checked<V>()) detail::sql_bind(call_, name, detail::sql_values(value), !detail::sql_can_be_sent<V>);
        return *this;
    }
    template <class V> AwaitingSqlStatement param(std::string_view name, const V& value) && {
        if constexpr (detail::sql_value_checked<V>()) detail::sql_bind(call_, name, detail::sql_values(value), !detail::sql_can_be_sent<V>);
        return std::move(*this);
    }
    template <class V> AwaitingSqlStatement& param(const V&) {
        static_assert(detail::never<V>, "jumper: a value has a name. Write :id in the text, and .param(\"id\", id)");
        return *this;
    }
    template <class V> AwaitingSqlStatement& param(std::nullptr_t, const V&) {
        static_assert(detail::never<V>, "jumper: a value has a name. Write :id in the text, and .param(\"id\", id)");
        return *this;
    }
    template <class... A> AwaitingSqlStatement& params(A&&...) {
        static_assert(detail::never<A...>, "jumper: give each value with .param(\"name\", value), or the fields of a struct with .param_source(object)");
        return *this;
    }
    template <class S> AwaitingSqlStatement& param_source(const S& object, detail::list_mark mark = detail::mark_of<S>()) & {
        if constexpr (detail::sql_source_checked<S>()) detail::sql_bind_fields(call_, detail::shape_of<S>(), mark, detail::type_name<S>(), &object);
        return *this;
    }
    template <class S> AwaitingSqlStatement param_source(const S& object, detail::list_mark mark = detail::mark_of<S>()) && {
        if constexpr (detail::sql_source_checked<S>()) detail::sql_bind_fields(call_, detail::shape_of<S>(), mark, detail::type_name<S>(), &object);
        return std::move(*this);
    }
    AwaitingSqlStatement& timeout(std::chrono::nanoseconds limit) & {
        detail::sql_limit(call_, limit);
        return *this;
    }
    AwaitingSqlStatement timeout(std::chrono::nanoseconds limit) && {
        detail::sql_limit(call_, limit);
        return std::move(*this);
    }

    template <class T> AwaitingSqlQuery<T> query(detail::list_mark mark = detail::mark_of<T>()) const {
        if constexpr (detail::sql_row_checked<T>()) return AwaitingSqlQuery<T>{call_, detail::sql_reader_of<T>(mark)};
        else return detail::never_returns<AwaitingSqlQuery<T>>();
    }
    template <class F> auto query(F function) const {
        if constexpr (detail::sql_function_checked<F>()) {
            using T = detail::sql_row_of<F>;
            return AwaitingSqlQuery<T>{call_, detail::sql_reader_with<T, F>(std::move(function))};
        }
    }
    template <class T, class F> void query(F&&) const {
        static_assert(detail::never<F>, "jumper: query<T>() reads a row by the field list of T, and takes no function. With a function of your own, "
                                        "leave the type out: .query([](const jumper::SqlRow& row) { return Owner{row.get<long long>(\"id\")}; })");
    }
    Task<std::int64_t> update() const { return detail::sql_update_later(call_); }

    explicit AwaitingSqlStatement(detail::sql_call call) : call_(std::move(call)) {} // For the library.

private:
    detail::sql_call call_;
};

/// One connection of the pool, kept for several statements, in awaiting code: see `jumper::SqlConnection`, whose rules
/// hold here. It is for one task at a time. The destructor gives the connection back, and does not wait: a task that
/// is cancelled between `begin` and `commit` commits nothing.
class [[nodiscard("jumper: a connection that is not kept goes back at once. Write jumper::AwaitingSqlConnection one = co_await db.connection();")]]
AwaitingSqlConnection final {
public:
    AwaitingSqlStatement sql(Sql text) const& { return AwaitingSqlStatement{detail::sql_call{nullptr, held_, text, {}}}; }
    // Not offered: a statement on a connection that nobody keeps.
    template <class T = void> AwaitingSqlStatement sql(Sql text) && {
        static_assert(detail::never<T>, "jumper: this connection goes back before its statement runs. Keep it first: jumper::AwaitingSqlConnection one = "
                                        "co_await db.connection(); co_await one.sql(\"...\")");
        return AwaitingSqlStatement{detail::sql_call{nullptr, held_, text, {}}};
    }

    explicit AwaitingSqlConnection(std::shared_ptr<detail::sql_held> held) noexcept : held_(std::move(held)) {} // For the library.
    AwaitingSqlConnection(AwaitingSqlConnection&& other) noexcept : held_(std::move(other.held_)) {}
    AwaitingSqlConnection& operator=(AwaitingSqlConnection&& other) noexcept {
        if (this != &other) {
            if (held_) detail::sql_give_back(*held_);
            held_ = std::move(other.held_);
        }
        return *this;
    }
    ~AwaitingSqlConnection() {
        if (held_) detail::sql_give_back(*held_);
    }

private:
    std::shared_ptr<detail::sql_held> held_;
};

/// The same client for awaiting functions: the same calls and the same pool, and each call that goes to the database
/// gives a task.
///
///     const std::optional<Owner> owner = co_await db_.sql("select id, last_name, city from owners where id = :id").param("id", id).query<Owner>().optional();
class AwaitingSqlClient final : public detail::sql_not_offered {
public:
    AwaitingSqlStatement sql(Sql text) const { return AwaitingSqlStatement{detail::sql_call{state_, nullptr, text, {}}}; }
    Task<AwaitingSqlConnection> connection() const;

    explicit AwaitingSqlClient(detail::sql_pool& state) noexcept : state_(&state) {} // For the library.
    AwaitingSqlClient(const AwaitingSqlClient&) = delete;
    AwaitingSqlClient& operator=(const AwaitingSqlClient&) = delete;

private:
    detail::sql_pool* state_;
};

namespace starters {
/// The pool, `jumper::SqlClient` and `jumper::AwaitingSqlClient`. It needs `jumper::starters::async`, and the starter of
/// one driver, such as `jumper::starters::postgres`: without a driver the start fails, and the fault says that nothing
/// gives a `jumper::SqlDriver`.
/// With `jumper::starters::ops` in the list, this starter also adds the health check `db`: one round trip to the
/// database over a connection of the pool, with no details. `management.health.db.enabled` as `false` leaves it out.
inline constexpr Starter sql{"sql", detail::sql_parts};
} // namespace starters

namespace codes {
/// A statement that cannot be sent as it is written. It is found before anything is sent. A number or a time that no
/// database holds throws at `param`, and a text of more than 16 parts throws where the parts are joined. Every other
/// case throws when the statement runs, and only for the text and the values that would be sent. Details: `what`, and
/// `name` where there is one. `what` is `value_missing` (the text holds a name that got no value), `value_unused` (a `param`
/// whose name stands in no part of the text), `empty_list`, `value` (a number or a time that no database holds, a
/// text with a zero byte, or a field that is no single value), `text` (the database's own marker outside quotes, or a
/// comment that the database would run as code), `limit` (a time limit that is not above zero) or `parts` (a text of
/// more than 16 parts). Never a value.
inline constexpr Code statement_cannot_be_sent{"JUMPER-SQL-0001"};
/// A row does not fit what reads it (DATA-02). Details: `column`, `field` and `type` (the struct) when a field list
/// reads it, `column_type` (as the database names it), and `why`. Found once for a result, before its rows: `missing`,
/// `kind`, `twice` and `columns` (one value was asked from a result of several columns). Found at a row: `null`,
/// `range`, and `kind` for a value that its kind cannot hold, such as `infinity` in a time, also for a std::optional:
/// it is never read as empty. The statement has run by then.
inline constexpr Code row_does_not_fit{"JUMPER-SQL-0002"};
/// `single()` found no row or several, or `optional()` found several. Details: `found` (`0` or `several`). The
/// statement has run by then.
inline constexpr Code wrong_number_of_rows{"JUMPER-SQL-0003"};
/// The pool or a kept connection was used in a way that it cannot serve. Nothing was sent, with one exception.
/// Details: `why`. `busy`: a second statement on a kept connection while the first has not ended. `given_back`: a
/// statement that outlived its connection. `not_running`: a statement before the pool started, or after it stopped.
/// `failed_transaction`: the transaction of this connection has failed, and only `rollback` is taken. `lost`: the kept
/// connection broke earlier. `session_setting`: a statement through the client began with `set`, and the fix says to
/// keep a connection. The exception is `transaction_left_open`: a statement through the client opened a transaction.
/// It ran, and the pool undid it.
inline constexpr Code connection_misused{"JUMPER-SQL-0004"};

// What the database refused, or what happened on the way (DATA-03). Each fault of these has the details `sqlstate`
// (five characters, or absent when the database gave none), `vendor_code` (the database's own number, where it has
// one), `constraint` (the name of the broken rule, where the database tells it), `said` (what the database said), and
// `answered`.
//   - `answered` is `yes` when the database itself reported the failure. The statement has ended there, and the
//     database has undone what it did, except what the statement made final by itself: a procedure that commits.
//   - `answered` is `no` when no report came. Nobody knows whether the statement was done, and a `commit` may have
//     saved the work or not. A caller must not repeat such a statement blindly.
//   - `said` can hold a value of the statement, so it belongs in a log and never in an answer to a client.
/// A value that must be the only one is there already.
inline constexpr Code duplicate_key{"JUMPER-SQL-0005"};
/// A row points to a row that is not there, or a row is removed that others point to.
inline constexpr Code broken_reference{"JUMPER-SQL-0006"};
/// Another rule of the table is broken: a null where none may be, or a check.
inline constexpr Code broken_constraint{"JUMPER-SQL-0007"};
/// Two pieces of work waited for each other, and the database ended this one. Its transaction is lost. The work can
/// be tried again from its start.
inline constexpr Code deadlock{"JUMPER-SQL-0008"};
/// The database could not run this work as if it ran alone, and ended it. Its transaction is lost. The work can be
/// tried again from its start.
inline constexpr Code serialization_failure{"JUMPER-SQL-0009"};
/// The database gave the statement up: for the limit of `timeout(...)`, for a limit that the database keeps, or
/// because somebody cancelled it there. It also stands for a lock that the statement did not get in the time that it
/// allowed, which is no time at all with `nowait`. Details: also `limit`, for the limit of `timeout(...)`.
inline constexpr Code statement_timeout{"JUMPER-SQL-0010"};
/// The connection broke before the answer was there. The pool drops that connection.
inline constexpr Code lost_connection{"JUMPER-SQL-0011"};
/// No connection of the pool came free in time (DATA-04), and the pool had one open: with none open the code is
/// JUMPER-SQL-0015. Details: `size` (the connections that are open), `in_use`,
/// `opening` (those that the pool is opening), `waiting` (the calls that wait for one), `waited`, and `limit`
/// (`jumper.datasource.hikari.maximum-pool-size`). The reason states the size and the use in words.
inline constexpr Code no_free_connection{"JUMPER-SQL-0012"};
/// The database does not take the statement: its grammar, a table or a column that is not there, a right that is
/// missing, or a kind of statement that the driver does not send.
inline constexpr Code statement_refused{"JUMPER-SQL-0013"};
/// Any other failure that the database reports.
inline constexpr Code database_failed{"JUMPER-SQL-0014"};
/// No connection could be opened, or not in time: at the start, and later for a call that found the pool with no
/// connection open. Details: `url` (the address as the settings give it, which holds no
/// password), `stage` (`address`, `connect` or `login`), `said`, and `sqlstate` where the database gave one: for a
/// login that it refused it often gives none. Never the password.
inline constexpr Code cannot_connect{"JUMPER-SQL-0015"};
/// A setting under `jumper.datasource` that no connection can be made from. It is found without a connection.
/// Details: `key`, `driver`, and `why`: `form` (the driver does not read this kind of address), `part` (a part is
/// missing, in the address or beside it), `password` (a user or a password stands inside the address), `parameter`
/// (one that the driver does not know, or two that do not go together) or `environment` (a variable of the
/// environment that the driver cannot overrule is set: the detail `variable` names it).
inline constexpr Code datasource_refused{"JUMPER-SQL-0016"};
/// The database cannot take a value as what the statement makes of it: a text that is no date, no number or no UUID
/// where the statement casts it to one, a text that is too long for its column, a number that is out of range, a
/// division by zero.
/// It can be a value of the caller, and it can be a fault of the program: a division by zero, a sum that outgrew its
/// type, a sequence at its end. So a handler answers 400 only where it knows which value the failure is about, and
/// lets every other case pass as the fault that it is. `sqlstate` tells the case. With PostgreSQL: `22007`, `22008` and
/// `22009` for a text that is no date, `22P02` for a text that is no number or no UUID, `22001` for a text that is too long,
/// `22003` for a number out of range, `22012` for a division by zero. The details are those of the failures above.
inline constexpr Code value_refused{"JUMPER-SQL-0017"};
/// The answer to a statement is larger than `jumper.datasource.max-answer-size`. The driver read no further, and the
/// pool drops that connection. `answered` is `no`: a statement that also changes rows, such as an `insert` with
/// `returning`, may have done so or not. Details: also `limit`, in bytes. It is a fault of the program, and not of
/// a caller: the statement needs a `limit`, or the setting a larger value.
inline constexpr Code answer_too_large{"JUMPER-SQL-0018"};
} // namespace codes

} // namespace jumper

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
