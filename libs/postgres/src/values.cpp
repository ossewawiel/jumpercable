#include "values.hpp"

#include "base/src/text.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <iterator>
#include <limits>

namespace jumper::detail {
namespace {

using Kind = SqlValue::Kind;
struct known_type {
    postgres_type number;
    const char* name;
    Kind kind;
    unsigned char width = 8;
};
constexpr known_type types[] = {
    {16, "boolean", Kind::boolean},   {17, "bytea", Kind::other},      {19, "name", Kind::text},      {20, "bigint", Kind::integer},          {21, "smallint", Kind::integer, 4},
    {23, "integer", Kind::integer, 4}, {25, "text", Kind::text},        {114, "json", Kind::text},     {700, "real", Kind::real, 4},           {701, "double precision", Kind::real},
    {1042, "char", Kind::text},       {1043, "varchar", Kind::text},   {1082, "date", Kind::other},   {1083, "time", Kind::other},            {1114, "timestamp", Kind::other},
    {1184, "timestamptz", Kind::other}, {1186, "interval", Kind::other}, {1700, "numeric", Kind::decimal}, {2278, "void", Kind::other},        {2950, "uuid", Kind::text},
    {3802, "jsonb", Kind::text},
};

} // namespace

std::optional<postgres_type> postgres_type_of(const SqlValue& value) noexcept {
    switch (value.kind) {
    case Kind::boolean: return 16;
    case Kind::integer: return value.width == 4 ? 23 : 20;
    case Kind::real: return 701;
    case Kind::text: return 25;
    default: return std::nullopt; // A time and bytes are not in the thin slice, and a later kind is not known here.
    }
}
std::string postgres_text_of(const SqlValue& value) {
    if (value.kind == Kind::text) return value.text;
    if (value.kind == Kind::boolean) return value.integer != 0 ? "t" : "f";
    if (value.kind == Kind::real && std::isnan(value.real)) return "NaN";
    if (value.kind == Kind::real && std::isinf(value.real)) return value.real < 0 ? "-Infinity" : "Infinity";
    char room[40];
    const std::to_chars_result made = value.kind == Kind::real ? std::to_chars(room, std::end(room), value.real) : std::to_chars(room, std::end(room), value.integer);
    return {room, made.ptr};
}

SqlColumn postgres_column(std::string name, postgres_type type) {
    SqlColumn made;
    made.name = std::move(name);
    const auto known = std::find_if(std::begin(types), std::end(types), [type](const known_type& one) { return one.number == type; });
    if (known == std::end(types)) {
        made.type = "oid " + std::to_string(type);
        return made;
    }
    made.type = known->name;
    made.kind = known->kind;
    made.width = known->width;
    return made;
}

bool read_postgres_value(const SqlColumn& column, std::string_view text, SqlValue& value) {
    value.kind = column.kind;
    value.width = column.width;
    value.null = false;
    switch (column.kind) {
    case Kind::boolean:
        value.integer = text == "t" ? 1 : 0;
        return text == "t" || text == "f";
    case Kind::integer: {
        const auto [end, failed] = std::from_chars(text.data(), text.data() + text.size(), value.integer);
        return failed == std::errc{} && end == text.data() + text.size() &&
               (column.width == 8 || (value.integer >= std::numeric_limits<std::int32_t>::min() && value.integer <= std::numeric_limits<std::int32_t>::max()));
    }
    case Kind::real: {
        if (text == "NaN") value.real = std::numeric_limits<double>::quiet_NaN();
        else if (text == "Infinity") value.real = std::numeric_limits<double>::infinity();
        else if (text == "-Infinity") value.real = -std::numeric_limits<double>::infinity();
        else {
            const auto [end, failed] = std::from_chars(text.data(), text.data() + text.size(), value.real);
            return failed == std::errc{} && end == text.data() + text.size() && std::isfinite(value.real);
        }
        return true;
    }
    case Kind::text:
        value.text = text;
        return is_utf8(text);
    default: value.text = text; return true;
    }
}

SqlFailure::Kind postgres_failure_kind(std::string_view sqlstate) noexcept {
    using Failure = SqlFailure::Kind;
    const auto is_one_of = [sqlstate](std::initializer_list<std::string_view> all) { return std::find(all.begin(), all.end(), sqlstate) != all.end(); };
    if (sqlstate == "23505") return Failure::duplicate_key;
    if (is_one_of({"23503", "23001"})) return Failure::broken_reference;
    if (sqlstate == "40P01") return Failure::deadlock;
    if (sqlstate == "40001") return Failure::serialization_failure;
    if (is_one_of({"57014", "55P03"})) return Failure::timeout;
    if (is_one_of({"25P03", "25P04", "57P01", "57P02", "57P03", "57P05"})) return Failure::lost_connection;
    const std::string_view group = sqlstate.substr(0, 2);
    if (group == "23") return Failure::broken_constraint;
    if (group == "22") return Failure::value_refused;
    if (group == "08") return Failure::lost_connection;
    if (group == "26" || group == "28" || group == "42" || group == "0A") return Failure::statement_refused;
    return Failure::other;
}

} // namespace jumper::detail
