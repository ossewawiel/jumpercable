#include "result.hpp"
#include "statement.hpp"

#include "base/src/fields.hpp"
#include "base/src/text.hpp"

#include <algorithm>
#include <utility>

namespace jumper::detail {
namespace {

using Kind = SqlValue::Kind;
constexpr std::size_t nowhere = static_cast<std::size_t>(-1);

// Who reads a column, for a fault. Without a field list, both are empty.
struct reader_of_a_column {
    std::string_view field, type;
};
[[noreturn]] void does_not_fit(std::string_view column, std::string_view column_type, const char* why, const std::string& reason, reader_of_a_column who = {},
                               std::string fix = {}) {
    std::vector<Fault::Detail> details;
    if (!column.empty()) details.push_back({"column", std::string(column), {}});
    if (!who.field.empty()) details.push_back({"field", std::string(who.field), {}});
    if (!who.type.empty()) details.push_back({"type", std::string(who.type), {}});
    if (!column_type.empty()) details.push_back({"column_type", std::string(column_type), {}});
    details.push_back({"why", why, {}});
    throw sql_fault(codes::row_does_not_fit, reason, std::move(details), std::move(fix));
}

const char* name_of(sql_target target) {
    switch (target) {
    case sql_target::boolean: return "a bool";
    case sql_target::whole: return "a whole number";
    case sql_target::real: return "a double";
    case sql_target::small_real: return "a float";
    case sql_target::text: return "a std::string";
    case sql_target::bytes: return "bytes";
    case sql_target::moment: return "a time point";
    case sql_target::any: break;
    }
    return "a jumper::SqlValue";
}
bool reads(sql_target target, const SqlColumn& column) {
    switch (target) {
    case sql_target::boolean: return column.kind == Kind::boolean;
    case sql_target::whole: return column.kind == Kind::integer;
    case sql_target::real: return column.kind == Kind::real || column.kind == Kind::integer;
    case sql_target::small_real: return column.kind == Kind::real && column.width == 4;
    case sql_target::text: return column.kind == Kind::text || column.kind == Kind::decimal;
    case sql_target::bytes: return column.kind == Kind::bytes;
    case sql_target::moment: return column.kind == Kind::timestamp;
    case sql_target::any: break;
    }
    return true;
}
void check_kind(const SqlColumn& column, sql_target target, reader_of_a_column who = {}) {
    if (!reads(target, column))
        does_not_fit(column.name, column.type, "kind", "the column " + column.name + " is of the type " + column.type + ", which " + name_of(target) + " does not read.", who,
                     "cast the column in the statement, or read it as what it is");
}

std::size_t find_column(const sql_result& result, std::string_view name, reader_of_a_column who = {}) {
    std::size_t found = nowhere;
    for (std::size_t at = 0; at < result.answer.columns.size(); ++at)
        if (same_but_for_case(result.answer.columns[at].name, name)) {
            if (found != nowhere) does_not_fit(name, {}, "twice", "two columns of a result have the name " + std::string(name) + ".", who, "give one of them another name with `as`");
            found = at;
        }
    if (found == nowhere) does_not_fit(name, {}, "missing", "a result has no column " + std::string(name) + ".", who, "name it in the statement");
    return found;
}

const SqlColumn& column_at(sql_cell at) { return at.result->answer.columns[at.column]; }
const SqlValue& value_at(sql_cell at) { return at.result->answer.rows[at.row][at.column]; }

[[noreturn]] void out_of_range(const SqlColumn& column, reader_of_a_column who = {}) {
    does_not_fit(column.name, column.type, "range", "a value of the column " + column.name + " is too large for what reads it.", who);
}
// The value, when it is there and of the kind of its column.
const SqlValue& take(const SqlColumn& column, const SqlValue& value, reader_of_a_column who = {}) {
    if (value.null)
        does_not_fit(column.name, column.type, "null", "the column " + column.name + " is null in a row, and what reads it is no std::optional.", who, "read it as a std::optional");
    if (value.kind != column.kind) does_not_fit(column.name, column.type, "kind", "the column " + column.name + " has a value that its type cannot hold in this program.", who);
    return value;
}

sql_target target_of(const shape& of) {
    switch (of.kind) {
    case field_kind::boolean: return sql_target::boolean;
    case field_kind::integer: return sql_target::whole;
    case field_kind::real: return of.width == 4 ? sql_target::small_real : sql_target::real;
    case field_kind::text: return sql_target::text;
    case field_kind::bytes: return sql_target::bytes;
    case field_kind::moment: return sql_target::moment;
    default: return sql_target::any; // Such a field does not compile in a row.
    }
}
double real_of(const SqlColumn& column, const SqlValue& value, reader_of_a_column who = {}) {
    if (value.kind == Kind::real) return value.real;
    constexpr std::int64_t exact = std::int64_t{1} << 53;
    const auto made = static_cast<double>(value.integer);
    if (value.integer > exact || value.integer < -exact)
        if (made >= 9223372036854775808.0 || static_cast<std::int64_t>(made) != value.integer) out_of_range(column, who);
    return made;
}

} // namespace

std::size_t sql_rows(const sql_result& result) noexcept { return result.answer.rows.size(); }
std::int64_t sql_affected(const sql_result& result) noexcept { return result.answer.affected; }

void sql_wrong_number_of_rows(const sql_result& result, bool none_is_fine) {
    const bool none = result.answer.rows.empty();
    const std::string reason = std::string("a statement gave ") + (none ? "no row" : "several rows") + ", where " + (none_is_fine ? "at most one" : "exactly one") + " was asked for.";
    throw sql_fault(codes::wrong_number_of_rows, reason, {{"found", none ? "0" : "several", {}}});
}

void sql_check_fields(const sql_result& result, const shape& fields, list_mark mark, std::string_view type) {
    check_mark(fields, mark, type);
    result.column_of.clear();
    result.column_of.reserve(fields.members.size());
    for (const member& one : fields.members) {
        const reader_of_a_column who{one.name, type};
        const std::size_t column = find_column(result, one.name, who);
        check_kind(result.answer.columns[column], target_of(one.type->kind == field_kind::optional ? *one.type->inner : *one.type), who);
        result.column_of.push_back(column);
    }
    result.fields = &fields;
}
void sql_check_only_column(const sql_result& result, sql_target target) {
    if (result.answer.columns.size() != 1)
        does_not_fit({}, {}, "columns", "one value was asked from a result with " + std::to_string(result.answer.columns.size()) + " columns.");
    check_kind(result.answer.columns.front(), target);
}

sql_cell sql_only_column(const sql_result& result, std::size_t row) { return {&result, row, 0}; }
sql_cell sql_column(const sql_result& result, std::size_t row, std::string_view name) { return {&result, row, find_column(result, name)}; }

void sql_read_fields(const sql_result& result, std::size_t row, const shape& fields, list_mark mark, std::string_view type, void* object) {
    if (result.fields != &fields) sql_check_fields(result, fields, mark, type);
    const std::vector<SqlValue>& values = result.answer.rows[row];
    for (std::size_t at = 0; at < fields.members.size(); ++at) {
        const member& one = fields.members[at];
        const reader_of_a_column who{one.name, type};
        const SqlColumn& column = result.answer.columns[result.column_of[at]];
        const SqlValue& given = values[result.column_of[at]];
        void* place = one.in(object);
        const shape* of = one.type;
        if (of->kind == field_kind::optional) {
            if (given.null) {
                of->clear(place);
                continue;
            }
            place = of->add(place);
            of = of->inner;
        }
        const SqlValue& value = take(column, given, who);
        switch (of->kind) {
        case field_kind::boolean: *static_cast<bool*>(place) = value.integer != 0; break;
        case field_kind::integer: {
            const bool negative = value.integer < 0;
            const auto size = static_cast<std::uint64_t>(value.integer);
            if (!set_whole(*of, place, {negative, negative ? 0 - size : size})) out_of_range(column, who);
            break;
        }
        case field_kind::real:
            if (!set_real(*of, place, real_of(column, value, who))) out_of_range(column, who);
            break;
        case field_kind::text: *static_cast<std::string*>(place) = value.text; break;
        default: not_in_the_slice("a field with a time or with bytes in a row of a database");
        }
    }
}

bool sql_is_null(sql_cell at, sql_target target) {
    check_kind(column_at(at), target);
    return value_at(at).null;
}
bool sql_boolean(sql_cell at) {
    check_kind(column_at(at), sql_target::boolean);
    return take(column_at(at), value_at(at)).integer != 0;
}
std::int64_t sql_integer(sql_cell at, std::size_t width, bool is_signed) {
    check_kind(column_at(at), sql_target::whole);
    const std::int64_t value = take(column_at(at), value_at(at)).integer;
    // The bits above the type: all as its sign, or all zero for a type without one.
    const std::size_t bits = width * 8 - (is_signed ? 1 : 0);
    if (bits < 64 && (value >> bits) != (is_signed && value < 0 ? -1 : 0)) out_of_range(column_at(at));
    if (!is_signed && value < 0) out_of_range(column_at(at));
    return value;
}
double sql_real(sql_cell at, std::size_t width) {
    check_kind(column_at(at), width == 4 ? sql_target::small_real : sql_target::real);
    return real_of(column_at(at), take(column_at(at), value_at(at)));
}
std::string sql_text(sql_cell at) {
    check_kind(column_at(at), sql_target::text);
    return take(column_at(at), value_at(at)).text;
}
SqlValue sql_value(sql_cell at) { return value_at(at); }

} // namespace jumper::detail
