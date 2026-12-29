// jumper-sql: plain SQL on a database, through one bounded pool of connections. One include for a user of the module.
// The author of a driver includes <jumper/sql/driver.hpp>. The driver for PostgreSQL is <jumper/postgres/postgres.hpp>.
// Contracts: DATA-01 to DATA-05, CTX-05, the database half of CLI-02. Records: D-67 to D-71, D-74.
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
// awaiting forms, the starter, the codes.
//
// The text and its values (DATA-01):
//   - The SQL is text in quotes in the code. No call takes SQL from a std::string, so no value of a request can become
//     a part of a statement. A value goes beside the text under a name, and the database receives the two apart.
//   - A name in the text is a colon and a C++ name, with nothing between them: `:id`, `:last_name`. One name may stand
//     in the text several times. Two colons are a cast, `:payload::jsonb`, and a colon before anything but a letter or
//     an underscore is left alone: `f(a := 1)`, `list[1:2]`. Nothing inside quotes or a comment is a name. Where a
//     colon stands before a letter and is no name, put a space after it: `list[low : high]`.
//   - Every name in the text needs a value: `param("id", id)`, or a field of the struct given to `param_source`.
//     A value whose name the text does not hold is not sent. A second `param` with one name replaces the first, and a
//     `param` goes before a field of `param_source`.
//   - A value is a bool, a whole number, a double, a text, a std::chrono::system_clock::time_point (or another
//     std::chrono::sys_time), or a std::vector<std::byte>. A std::optional of those is a null when it is empty. A
//     std::vector of those becomes a list, for `where id in (:ids)`, and an empty one is refused. There is no value
//     for an enum: write its word. A `const char*` that is null is a null.
//   - In a value for `like`, `%` and `_` keep their meaning. The library escapes nothing.
//   - A text that is put together is put together from texts in quotes: `jumper::Sql{"..."} + " order by id"`, and
//     `jumper::Sql::when(condition, " and city = :city")` for a part that is not always there.
//
// A row (DATA-02):
//   - `query<T>()` with a struct that has a field list reads each field from the column with the field's name, as SQL
//     spells it: `last_name`. Small and capital letters count as the same. The order of the columns does not matter,
//     and a column that no field asks for is dropped.
//   - `query<T>()` with one value, such as `long long` or `std::string`, reads a result of exactly one column.
//   - `query(function)` makes one value from each row with a function of your own, which reads a column by its name
//     with `jumper::SqlRow::get<T>`.
//   - What fits: a bool reads a boolean. A whole number reads a whole number that fits in it. A double reads a real
//     number, and a whole number that it holds exactly. A float is read through a double. A std::string reads text, and a number with decimals as the digits that the database
//     wrote: "10.50". A time point reads a moment in time: `timestamptz`. A std::vector<std::byte> reads bytes. A
//     std::optional reads a null as empty. A field list holds no time point and no bytes yet: such a row is read with
//     a function.
//   - What does not fit throws jumper::Error with JUMPER-SQL-0002, and the fault names the column, and the field when
//     there is one: a missing column, a column of another kind, a null for something that is no std::optional, a number
//     that is too large, a name that two columns have, and a struct with a field that is a duration, a list or
//     another struct.
//     Nothing is converted to make it fit. To read a column of a kind that is not in this list, cast it in the
//     statement: `birth_date::text`.
//
// A failure (DATA-03): every failure is a jumper::Error, and its code is its kind: see the codes at the end. The first
// fault carries what the database said: `sqlstate`, `vendor_code`, `constraint`, `said`, and `answered`. A detail that the database did not
// give is absent. The library repeats no statement. No failure becomes an answer to a client by itself: a handler that
// knows what a kind means for its caller catches it, and throws a `jumper::Problem`.
//
// The pool (DATA-04, DATA-05, CTX-05). The settings keep the names that Spring Boot gives them:
//   - `jumper.datasource.url`: where the database is, as the driver reads it: `postgresql://localhost:5432/shop`. The
//     same address with `jdbc:` before it is read too. It has no default, and it holds no password.
//     `jumper.datasource.username` and `jumper.datasource.password`. The password is a secret: no fault, no log line and
//     no dump of the settings shows it.
//   - `jumper.datasource.hikari.maximum-pool-size`, 10: the most connections that are open at one time. No statement
//     runs on a connection outside the pool. The pool opens its first connection at the start, and the start fails
//     with JUMPER-SQL-0015 when it cannot. It opens the others when they are needed, and closes one that nobody used
//     for 10 minutes. A driver may open one more for a moment, to ask the database to give a statement up. No
//     statement runs on that one.
//   - `jumper.datasource.hikari.connection-timeout`, 30s, and at least 250ms: how long a call waits for a connection
//     when all are in use. Past it, the call throws JUMPER-SQL-0012, and the fault states the size of the pool and how
//     many connections are in use.
//   - A statement takes a connection, runs, and gives the connection back. `connection()` keeps one for several
//     statements.
//   - A statement has no time limit of its own, unless `timeout(...)` gives it one. Past that limit the library asks
//     the database to give the statement up, and the call throws JUMPER-SQL-0010 when the database has answered. The
//     limit counts from the call, so the wait for a connection is inside it. When the database does not answer within
//     5 seconds, the call throws JUMPER-SQL-0010 too, with `answered` as `no`, and the connection is closed.
//   - The work that makes the call can have a time limit too: a request has `server.request-timeout`. The wait for a
//     connection and the statement take no longer than what is left of it. When that limit ends the call, or the work
//     is asked to end, the call ends as every wait does: with jumper::Cancelled. The library asks the database to give
//     the statement up then too. A call for work that has no time left sends nothing.
//   - A connection goes back into the pool only when it is clean: the answer to its last statement has arrived, and a
//     transaction that was left open is undone. A connection that is not clean after 5 seconds is closed. So is one
//     that broke.
//   - At the stop, the pool stops after every component that uses it. It lets the statements that still run end
//     within what is left of `jumper.stop.timeout`, less one second. Then it asks the database to give them up, and
//     closes every connection.
//   - `--jumper-check` and `Application::check()` read these settings and let the driver read the address. They open
//     no connection (CLI-02). A fault there has JUMPER-SQL-0016.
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
/// part of a statement (DATA-01). It is a value, a copy allocates nothing, and it can be a named constant:
///
///     inline constexpr jumper::Sql open_orders{"select id, customer from orders where paid_by is null"};
///     db_.sql(open_orders + jumper::Sql::when(customer.has_value(), " and customer = :customer") + " order by id")
///
/// The text must live as long as the program, which a text in quotes does. One statement is joined from at most 16
/// parts: one more throws jumper::Error with JUMPER-SQL-0001.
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
    // Not offered: text that was made while the program runs.
    template <class T>
        requires(!std::is_array_v<T>)
    Sql(const T&) {
        static_assert(detail::never<T>, "jumper: SQL is text in quotes, and a value never becomes a part of it. Write the value as :name in the text, "
                                        "and give it with .param(\"name\", value). A part that is not always there is "
                                        "jumper::Sql::when(condition, \" and city = :city\")");
    }

    /// The two texts as one, with nothing between them: begin the second with a space.
    friend constexpr Sql operator+(Sql left, const Sql& right) {
        for (std::size_t part = 0; part < right.count_; ++part) {
            if (left.count_ == left.parts_.size()) detail::sql_text_too_long();
            left.parts_[left.count_++] = right.parts_[part];
        }
        return left;
    }
    /// `part` when the condition holds, and the empty text otherwise: for a filter that is not always there. The value
    /// of that filter is given in every case: a value whose name the text does not hold is not sent.
    static constexpr Sql when(bool condition, const Sql& part) noexcept { return condition ? part : Sql{}; }

    /// The whole text, as the library reads it.
    std::string text() const {
        std::string whole;
        for (std::size_t part = 0; part < count_; ++part) whole += parts_[part];
        return whole;
    }

private:
    std::array<std::string_view, 16> parts_{};
    std::size_t count_ = 0;
};

/// One value on its way to the database or back, as a driver sees it. A user gives and takes C++ values, and meets
/// this struct only as `row.get<jumper::SqlValue>("column")`, for a column whose kind is not known before.
struct SqlValue {
    enum class Kind : unsigned char {
        boolean,   ///< In `integer`: 0 or 1.
        integer,   ///< In `integer`.
        real,      ///< In `real`.
        decimal,   ///< In `text`: the digits of a number with decimals, as the database writes them: `-10.50`.
        text,      ///< In `text`, as UTF-8.
        bytes,     ///< In `text`, byte for byte.
        timestamp, ///< In `integer`: a moment in time, in microseconds since 1970-01-01T00:00:00Z.
    };
    Kind kind = Kind::text; ///< Also for a null: a database wants to know what a null would have been.
    bool null = true;
    std::int64_t integer = 0;
    double real = 0;
    std::string text;
};

namespace detail {

// One named value of a statement, or one list of them.
struct sql_named {
    std::string name;
    std::vector<SqlValue> values;
    bool is_list = false;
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

// Each of these waits for the database, and throws what the top of this file says.
std::shared_ptr<const sql_result> sql_run(const sql_call& call);
Task<std::shared_ptr<const sql_result>> sql_run_later(sql_call call);
std::shared_ptr<sql_held> sql_take(sql_pool& pool);
void sql_give_back(sql_held& held) noexcept; // Does not wait.

std::size_t sql_rows(const sql_result& result) noexcept;
std::int64_t sql_affected(const sql_result& result) noexcept;
[[noreturn]] void sql_wrong_number_of_rows(const sql_result& result, bool none_is_fine);
// Reading. Each throws JUMPER-SQL-0002 for what does not fit.
sql_cell sql_only_column(const sql_result& result, std::size_t row);
sql_cell sql_column(const sql_result& result, std::size_t row, std::string_view name);
void sql_read_fields(const sql_result& result, std::size_t row, const shape& fields, list_mark mark, std::string_view type, void* object);
bool sql_is_null(sql_cell at);
bool sql_boolean(sql_cell at);
std::int64_t sql_integer(sql_cell at, std::size_t bytes, bool is_signed);
double sql_real(sql_cell at);
std::string sql_text(sql_cell at);
std::vector<std::byte> sql_bytes(sql_cell at);
SqlValue sql_value(sql_cell at);
// The moment as a count of `numerator / denominator` seconds since 1970-01-01T00:00:00Z. A moment that this unit cannot
// hold exactly, or not in 64 bits, is refused: a database counts in microseconds.
std::int64_t sql_moment(sql_cell at, std::intmax_t numerator, std::intmax_t denominator);
// Binding. `sql_instant` throws JUMPER-SQL-0001 for a moment that a database cannot hold.
std::int64_t sql_instant(std::intmax_t count, std::intmax_t numerator, std::intmax_t denominator);
std::int64_t sql_whole(std::uint64_t value); // Throws JUMPER-SQL-0001 above the largest signed number.
void sql_bind(sql_call& call, std::string_view name, std::vector<SqlValue> values, bool is_list);
void sql_bind_fields(sql_call& call, const shape& fields, list_mark mark, std::string_view type, const void* object);
void sql_limit(sql_call& call, std::chrono::nanoseconds limit);

template <class T> struct is_sys_time : std::false_type {};
template <class D> struct is_sys_time<std::chrono::sys_time<D>> : std::true_type {};
template <class T>
inline constexpr bool sql_is_number = std::integral<T> && !std::same_as<T, bool> && !std::same_as<T, char> && !std::same_as<T, wchar_t> &&
                                      !std::same_as<T, char8_t> && !std::same_as<T, char16_t> && !std::same_as<T, char32_t>;
// What one value can be, on its way in and on its way out.
template <class T>
inline constexpr bool sql_is_scalar = std::same_as<T, bool> || sql_is_number<T> || std::floating_point<T> || std::same_as<T, std::string> ||
                                      is_sys_time<T>::value || std::same_as<T, std::vector<std::byte>> || std::same_as<T, SqlValue>;
template <class T> inline constexpr bool sql_can_be_read = sql_is_scalar<T>;
template <class T> inline constexpr bool sql_can_be_read<std::optional<T>> = sql_is_scalar<T>;
template <class T>
inline constexpr bool sql_is_text = !sql_is_scalar<T> && !std::same_as<T, std::nullptr_t> && std::is_convertible_v<const T&, std::string_view>;
template <class T> inline constexpr bool sql_can_be_sent = sql_is_scalar<T> || sql_is_text<T>;
template <class T> inline constexpr bool sql_can_be_sent<std::optional<T>> = (sql_is_scalar<T> || sql_is_text<T>) && !std::same_as<T, SqlValue>;
template <class T> inline constexpr bool sql_is_list_of_values = false;
template <class T> inline constexpr bool sql_is_list_of_values<std::vector<T>> = sql_can_be_sent<T> && !std::same_as<T, std::byte>;

template <class T> constexpr SqlValue::Kind sql_kind() noexcept {
    if constexpr (std::same_as<T, bool>) return SqlValue::Kind::boolean;
    else if constexpr (sql_is_number<T>) return SqlValue::Kind::integer;
    else if constexpr (std::floating_point<T>) return SqlValue::Kind::real;
    else if constexpr (is_sys_time<T>::value) return SqlValue::Kind::timestamp;
    else if constexpr (std::same_as<T, std::vector<std::byte>>) return SqlValue::Kind::bytes;
    else return SqlValue::Kind::text;
}

template <class T> SqlValue sql_of(const T& value) {
    SqlValue made;
    made.null = false;
    if constexpr (std::same_as<T, SqlValue>) made = value;
    else if constexpr (std::same_as<T, bool>) made.kind = SqlValue::Kind::boolean, made.integer = value ? 1 : 0;
    else if constexpr (sql_is_number<T> && std::is_signed_v<T>) made.kind = SqlValue::Kind::integer, made.integer = value;
    else if constexpr (sql_is_number<T>) made.kind = SqlValue::Kind::integer, made.integer = sql_whole(value);
    else if constexpr (std::floating_point<T>) made.kind = SqlValue::Kind::real, made.real = static_cast<double>(value);
    else if constexpr (is_sys_time<T>::value)
        made.kind = SqlValue::Kind::timestamp,
        made.integer = sql_instant(value.time_since_epoch().count(), T::duration::period::num, T::duration::period::den);
    else if constexpr (std::same_as<T, std::vector<std::byte>>)
        made.kind = SqlValue::Kind::bytes, made.text.assign(reinterpret_cast<const char*>(value.data()), value.size());
    else if constexpr (is_optional<T>::value) {
        if (value) made = sql_of(*value);
        else made.kind = sql_kind<typename T::value_type>(), made.null = true;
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
        if (sql_is_null(at)) return std::nullopt;
        return sql_read<typename T::value_type>(at);
    } else if constexpr (std::same_as<T, SqlValue>) return sql_value(at);
    else if constexpr (std::same_as<T, bool>) return sql_boolean(at);
    else if constexpr (sql_is_number<T>) return static_cast<T>(sql_integer(at, sizeof(T), std::is_signed_v<T>));
    else if constexpr (std::floating_point<T>) return static_cast<T>(sql_real(at));
    else if constexpr (std::same_as<T, std::string>) return sql_text(at);
    else if constexpr (std::same_as<T, std::vector<std::byte>>) return sql_bytes(at);
    else {
        using duration = typename T::duration;
        return T{duration{static_cast<typename duration::rep>(sql_moment(at, duration::period::num, duration::period::den))}};
    }
}

// How one row becomes a T.
template <class T> using sql_reader = std::function<T(const sql_result&, std::size_t)>;

template <class T> std::vector<T> sql_list(const sql_result& result, const sql_reader<T>& read) {
    std::vector<T> all;
    const std::size_t rows = sql_rows(result);
    all.reserve(rows);
    for (std::size_t row = 0; row < rows; ++row) all.push_back(read(result, row));
    return all;
}
template <class T> T sql_single(const sql_result& result, const sql_reader<T>& read) {
    if (sql_rows(result) != 1) sql_wrong_number_of_rows(result, false);
    return read(result, 0);
}
template <class T> std::optional<T> sql_optional(const sql_result& result, const sql_reader<T>& read) {
    if (sql_rows(result) > 1) sql_wrong_number_of_rows(result, true);
    if (sql_rows(result) == 0) return std::nullopt;
    return read(result, 0);
}
template <class T> Task<std::vector<T>> sql_list_later(sql_call call, sql_reader<T> read) {
    const std::shared_ptr<const sql_result> result = co_await sql_run_later(std::move(call));
    co_return sql_list<T>(*result, read);
}
template <class T> Task<T> sql_single_later(sql_call call, sql_reader<T> read) {
    const std::shared_ptr<const sql_result> result = co_await sql_run_later(std::move(call));
    co_return sql_single<T>(*result, read);
}
template <class T> Task<std::optional<T>> sql_optional_later(sql_call call, sql_reader<T> read) {
    const std::shared_ptr<const sql_result> result = co_await sql_run_later(std::move(call));
    co_return sql_optional<T>(*result, read);
}
inline Task<std::int64_t> sql_update_later(sql_call call) {
    const std::shared_ptr<const sql_result> result = co_await sql_run_later(std::move(call));
    co_return sql_affected(*result);
}

template <class T> sql_reader<T> sql_reader_of(list_mark mark) {
    if constexpr (described<T>) {
        return [mark](const sql_result& result, std::size_t row) {
            T value{};
            sql_read_fields(result, row, shape_of<T>(), mark, type_name<T>(), &value);
            return value;
        };
    } else {
        return [](const sql_result& result, std::size_t row) { return sql_read<T>(sql_only_column(result, row)); };
    }
}
template <class F> using sql_row_of = std::remove_cvref_t<std::invoke_result_t<F&, const SqlRow&>>;

// The sentences that the calls below share.
template <class T> constexpr bool sql_value_checked() {
    constexpr bool typed = !std::same_as<T, std::nullopt_t> && !std::same_as<T, std::nullptr_t>;
    constexpr bool fits = sql_can_be_sent<T> || sql_is_list_of_values<T>;
    static_assert(typed, "jumper: a null needs a type, because the database asks what it would have been. Give the std::optional that holds the value, "
                         "or an empty one: std::optional<long long>{}");
    static_assert(!typed || fits, "jumper: a value for a statement is a bool, a whole number, a double, a text, a std::chrono::system_clock::time_point, a "
                        "std::vector<std::byte>, a std::optional of those, or a std::vector of those for `in (:name)`. Write an enum as its word, and "
                        "give the fields of a struct with .param_source(object)");
    return fits;
}
template <class S> constexpr bool sql_source_checked() {
    constexpr bool has_list = described<S>;
    static_assert(has_list, "jumper: param_source takes a struct with a field list. The struct needs constexpr auto describe(jumper::type<T>) in its own "
                            "namespace, in a header that this file includes. One value is .param(\"name\", value)");
    return has_list;
}
template <class T> constexpr bool sql_row_checked() {
    constexpr bool fits = (described<T> && std::is_default_constructible_v<T>) || sql_can_be_read<T>;
    static_assert(fits, "jumper: query<T>() reads a struct with a field list, or one value: a bool, a number, a std::string, a "
                        "std::chrono::system_clock::time_point, a std::vector<std::byte>, or a std::optional of those. A struct needs constexpr auto "
                        "describe(jumper::type<T>) in its own namespace, in a header that this file includes. A row that no field list can hold is "
                        "read by a function: .query([](const jumper::SqlRow& row) { return Owner{row.get<long long>(\"id\")}; })");
    return fits;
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
        static_assert(never<A...>, "jumper: a statement begins with sql(...): db.sql(\"...\").update() runs any statement, and tells how many rows changed");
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
    /// std::string, a std::chrono::system_clock::time_point, a std::vector<std::byte>, or a std::optional of those. For
    /// a column whose kind is not known before, T is jumper::SqlValue.
    /// What fits is at the top of this file. It throws jumper::Error with JUMPER-SQL-0002 for a column that is not
    /// there, that two columns share, that is of another kind, or that is null for a T that is no std::optional.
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

/// The rows of a statement, as values of T. Each call runs the statement and waits for the whole answer on this thread.
template <class T> class [[nodiscard("jumper: query(...) runs nothing yet. End it with .list(), .single() or .optional()")]] SqlQuery {
public:
    /// Every row, in the order of the database. No row gives an empty list.
    [[nodiscard]] std::vector<T> list() const { return detail::sql_list<T>(*detail::sql_run(call_), read_); }
    /// The one row. No row, and more than one, throw jumper::Error with JUMPER-SQL-0003.
    [[nodiscard]] T single() const { return detail::sql_single<T>(*detail::sql_run(call_), read_); }
    /// The one row, or nothing when there is none. More than one throws jumper::Error with JUMPER-SQL-0003.
    [[nodiscard]] std::optional<T> optional() const { return detail::sql_optional<T>(*detail::sql_run(call_), read_); }

    SqlQuery(detail::sql_call call, detail::sql_reader<T> read) : call_(std::move(call)), read_(std::move(read)) {} // For the library.

private:
    detail::sql_call call_;
    detail::sql_reader<T> read_;
};

/// One statement with its values, in plain code. `param`, `param_source` and `timeout` change it, and `query` and
/// `update` run it. It is a value: a copy has values of its own, and it may run more than once. It is for one thread
/// at a time.
class [[nodiscard("jumper: sql(...) runs nothing yet. End it with .update(), or with .query<T>() and .list(), .single() or .optional()")]] SqlStatement {
public:
    /// The value for `:name` in the text. The kinds of value are at the top of this file. It is copied now.
    /// In a chain, as above, each of these calls hands the statement on. On a statement that has a name, it changes
    /// that statement: `statement.param("id", id);`.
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
    /// The fields are copied now. A field that is a duration, a list or another struct throws jumper::Error with
    /// JUMPER-SQL-0001 when the text holds its name, and is left alone otherwise.
    template <class S> SqlStatement& param_source(const S& object, detail::list_mark mark = detail::mark_of<S>()) & {
        if constexpr (detail::sql_source_checked<S>()) detail::sql_bind_fields(call_, detail::shape_of<S>(), mark, detail::type_name<S>(), &object);
        return *this;
    }
    template <class S> SqlStatement param_source(const S& object, detail::list_mark mark = detail::mark_of<S>()) && {
        if constexpr (detail::sql_source_checked<S>()) detail::sql_bind_fields(call_, detail::shape_of<S>(), mark, detail::type_name<S>(), &object);
        return std::move(*this);
    }
    /// A time limit for this statement, on the clock of the application. It counts from the call that runs the
    /// statement, so the wait for a connection is inside it: see the top of this file. A limit that is not above zero
    /// throws jumper::Error with JUMPER-SQL-0001. `jumper::with_timeout` around an awaited statement works too: it
    /// throws jumper::DeadlineExceeded, without the code of the database.
    SqlStatement& timeout(std::chrono::nanoseconds limit) & {
        detail::sql_limit(call_, limit);
        return *this;
    }
    SqlStatement timeout(std::chrono::nanoseconds limit) && {
        detail::sql_limit(call_, limit);
        return std::move(*this);
    }

    /// The rows as T: a struct with a field list, read by the names of its fields, or one value from a result of one
    /// column. End with `.list()`, `.single()` or `.optional()`.
    template <class T> SqlQuery<T> query(detail::list_mark mark = detail::mark_of<T>()) const {
        if constexpr (detail::sql_row_checked<T>()) return SqlQuery<T>{call_, detail::sql_reader_of<T>(mark)};
        else return detail::never_returns<SqlQuery<T>>();
    }
    /// The rows as what the function makes of each. The function runs on this thread, after the answer has arrived.
    template <class F> auto query(F function) const {
        if constexpr (detail::sql_function_checked<F>()) {
            using T = detail::sql_row_of<F>;
            return SqlQuery<T>{call_, [function](const detail::sql_result& result, std::size_t row) mutable { return function(SqlRow{result, row}); }};
        }
    }
    /// Runs the statement, and returns how many rows it changed, as the database counts them. Rows that come back are
    /// dropped: `select pg_advisory_lock(7)` is run this way too.
    std::int64_t update() const { return detail::sql_affected(*detail::sql_run(call_)); }

    explicit SqlStatement(detail::sql_call call) : call_(std::move(call)) {} // For the library.

private:
    detail::sql_call call_;
};

/// One connection of the pool, kept for several statements: for statements that must see each other's work, and for
/// `begin` and `commit`.
///
///     jumper::SqlConnection one = db_.connection();
///     one.sql("begin").update();
///     one.sql("update account set balance = balance - :amount where id = :from").param("amount", amount).param("from", from).update();
///     one.sql("update account set balance = balance + :amount where id = :to").param("amount", amount).param("to", to).update();
///     one.sql("commit").update();
///
/// The destructor gives the connection back, and does not wait. A transaction that is still open then is undone
/// before anybody else gets the connection: so a function that ends early, with an exception or without, commits
/// nothing. While it is kept, the connection counts as in use.
/// It is for one thread at a time, and one statement at a time: a second statement while the first has not ended
/// throws jumper::Error with JUMPER-SQL-0004. So does a statement that is kept longer than its connection.
/// This is no transaction handle. Nothing checks that `commit` was reached, and a statement that goes through the
/// client meanwhile runs on another connection, outside the transaction. The handle comes with jumper-tx (D-71).
class [[nodiscard("jumper: a connection that is not kept goes back at once. Write jumper::SqlConnection one = db.connection();")]] SqlConnection final {
public:
    /// A statement that runs on this connection.
    SqlStatement sql(Sql text) const& { return SqlStatement{detail::sql_call{nullptr, held_, text, {}}}; }
    // Not offered: a statement on a connection that nobody keeps.
    template <class T = void> SqlStatement sql(Sql text) && {
        static_assert(detail::never<T>, "jumper: this connection goes back before its statement runs. Keep it first: auto one = db.connection(); "
                                        "one.sql(\"...\")");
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

/// A component of the starter `sql`: runs statements from plain code. The rules are at the top of this file.
/// Every call is safe from any thread, with two exceptions, which are those of every plain wait for an event loop.
/// On an event loop it throws jumper::Error with JUMPER-ASYNC-0001: an awaiting function takes a
/// `jumper::AwaitingSqlClient&`. Inside `jumper::blocking` it throws JUMPER-ASYNC-0002: await the awaiting client
/// before or after that call.
class SqlClient final : public detail::sql_not_offered {
public:
    /// A statement that runs on any connection of the pool: it takes one, runs, and gives it back.
    ///
    ///     db_.sql("select id, last_name, city from owners where last_name like :start").param("start", start + "%").query<Owner>().list()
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
/// the statement and its values, so it may be returned and awaited later.
template <class T> class [[nodiscard("jumper: query(...) runs nothing yet. End it with co_await and .list(), .single() or .optional()")]] AwaitingSqlQuery {
public:
    Task<std::vector<T>> list() const { return detail::sql_list_later<T>(call_, read_); }
    Task<T> single() const { return detail::sql_single_later<T>(call_, read_); }
    Task<std::optional<T>> optional() const { return detail::sql_optional_later<T>(call_, read_); }

    AwaitingSqlQuery(detail::sql_call call, detail::sql_reader<T> read) : call_(std::move(call)), read_(std::move(read)) {} // For the library.

private:
    detail::sql_call call_;
    detail::sql_reader<T> read_;
};

/// One statement with its values, in awaiting code: the calls of `jumper::SqlStatement`. `update` gives a task, and
/// so does each call that ends a `query`. The function of `query(function)` is a plain function: it runs on the
/// event loop, after the answer has arrived, and it does not wait.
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
            return AwaitingSqlQuery<T>{call_, [function](const detail::sql_result& result, std::size_t row) mutable { return function(SqlRow{result, row}); }};
        }
    }
    Task<std::int64_t> update() const { return detail::sql_update_later(call_); }

    explicit AwaitingSqlStatement(detail::sql_call call) : call_(std::move(call)) {} // For the library.

private:
    detail::sql_call call_;
};

/// One connection of the pool, kept for several statements, in awaiting code: see `jumper::SqlConnection`. It is for
/// one task at a time. The destructor gives the connection back, and does not wait: a task that is cancelled between
/// `begin` and `commit` commits nothing.
class [[nodiscard("jumper: a connection that is not kept goes back at once. Write jumper::AwaitingSqlConnection one = co_await db.connection();")]]
AwaitingSqlConnection final {
public:
    AwaitingSqlStatement sql(Sql text) const& { return AwaitingSqlStatement{detail::sql_call{nullptr, held_, text, {}}}; }
    // Not offered: a statement on a connection that nobody keeps.
    template <class T = void> AwaitingSqlStatement sql(Sql text) && {
        static_assert(detail::never<T>, "jumper: this connection goes back before its statement runs. Keep it first: auto one = db.connection(); "
                                        "one.sql(\"...\")");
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

/// The same client for awaiting functions: the same calls, and each call that goes to the database gives a task.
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
inline constexpr Starter sql{"sql", detail::sql_parts};
} // namespace starters

namespace codes {
/// A statement that cannot be sent as it is written. Details: `what`, and `name` where there is one. `what` is
/// `value_missing` (the text holds a name that got no value), `empty_list`, `value` (a number or a time that no
/// database holds, or a field that is no single value), `limit` (a time limit that is not above zero) or `parts` (a
/// text of more than 16 parts). Never a value.
inline constexpr Code statement_cannot_be_sent{"JUMPER-SQL-0001"};
/// A row does not fit what reads it (DATA-02). Details: `column`, `field` and `type` (the struct) when a field list
/// reads it, `column_type` (as the database names it), and `why`: `missing`, `kind`, `null`, `range`, `twice`,
/// `columns` (one value was asked from a result of several columns) or `field` (the field is a duration, a list or a
/// struct).
inline constexpr Code row_does_not_fit{"JUMPER-SQL-0002"};
/// `single()` found no row or several, or `optional()` found several. Details: `found` (`0` or `several`).
inline constexpr Code wrong_number_of_rows{"JUMPER-SQL-0003"};
/// A connection that is kept was used in a way that it cannot serve: by two at once, or after it was given back.
/// Details: `why` (`busy` or `given_back`).
inline constexpr Code connection_misused{"JUMPER-SQL-0004"};

// What the database refused, or what happened on the way (DATA-03). Each fault of these has the details `sqlstate`
// (five characters, or absent when no database answered), `vendor_code` (the database's own number, where it has
// one), `constraint` (the name of the broken rule, where the database tells it), `said` (the first line of what the
// database said), and `answered`: `yes` when the database itself refused the statement, so that nothing of it was
// done, and `no` when nobody knows whether it was done. `said` can hold a value of the statement, so it belongs in a
// log and never in an answer to a client.
/// A value that must be the only one is there already.
inline constexpr Code duplicate_key{"JUMPER-SQL-0005"};
/// A row points to a row that is not there, or a row is removed that others point to.
inline constexpr Code broken_reference{"JUMPER-SQL-0006"};
/// Another rule of the table is broken: a null where none may be, or a check.
inline constexpr Code broken_constraint{"JUMPER-SQL-0007"};
/// Two pieces of work waited for each other, and the database ended this one.
inline constexpr Code deadlock{"JUMPER-SQL-0008"};
/// The database could not run this work as if it ran alone, and ended it. The work can be tried again from its start.
inline constexpr Code serialization_failure{"JUMPER-SQL-0009"};
/// The statement was given up because a time limit ended: its own, from `timeout(...)`, or one that the database
/// keeps. The database reports a statement that somebody cancelled there in the same way. Details: also `limit`, for
/// its own.
inline constexpr Code statement_timeout{"JUMPER-SQL-0010"};
/// The connection broke before the answer was there. The pool drops that connection.
inline constexpr Code lost_connection{"JUMPER-SQL-0011"};
/// Every connection of the pool was in use, and none came free in time (DATA-04). Details: `size` (the connections
/// that are open), `in_use`, `waiting` (the calls that wait for one), `waited`, and `limit`
/// (`jumper.datasource.hikari.maximum-pool-size`). The reason states the first two in words.
inline constexpr Code no_free_connection{"JUMPER-SQL-0012"};
/// The database does not take the statement: its grammar, a table or a column that is not there, a value that it
/// cannot read, a right that is missing.
inline constexpr Code statement_refused{"JUMPER-SQL-0013"};
/// Any other failure that the database reports.
inline constexpr Code database_failed{"JUMPER-SQL-0014"};
/// No connection could be opened. Details: `host`, `port`, `database`, `stage` (`address`, `connect` or `login`),
/// and those of a failure of the database when it answered. Never the password.
inline constexpr Code cannot_connect{"JUMPER-SQL-0015"};
/// A setting under `jumper.datasource` that no connection can be made from: an address that the driver does not
/// read, or a password inside the address. It is found without a connection. Details: `key`, `driver`, and `why`:
/// `form` (the driver does not read this kind of address), `part` (a part is missing), `password` (a user or a password
/// stands inside the address) or `parameter` (one that the driver does not know).
inline constexpr Code datasource_refused{"JUMPER-SQL-0016"};
} // namespace codes

} // namespace jumper

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
