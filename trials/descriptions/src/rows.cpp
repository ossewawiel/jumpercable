#include "common.hpp"

namespace jumper::detail {
namespace {

const column* find(std::span<const column> columns, std::string_view name) {
    for (const column& c : columns) if (c.name == name) return &c;
    return nullptr;
}

const shape& value_type(const shape& type) { return type.what == kind::optional ? *type.inner : type; }

bool can_hold(kind what, std::string_view type) {
    const bool whole = type == "int2" || type == "int4" || type == "int8";
    if (is_whole(what)) return whole;
    if (is_number(what)) return whole || type == "float4" || type == "float8" || type == "numeric";
    if (what == kind::boolean) return type == "bool";
    return what == kind::text && (type == "text" || type == "varchar" || type == "bpchar" || type == "uuid");
}

std::string column_and_field(const shape& type, const member& field) { return "column " + std::string(field.name) + ", field " + std::string(type.type) + "::" + std::string(field.name); }

}  // namespace

// Needs no row, so a wrong query fails on an empty table too.
std::vector<fault> check_columns(const shape& type, std::span<const column> columns) {
    std::vector<fault> faults;
    for (const member& field : type.members) {
        const shape& value = value_type(*field.type);
        const column* c = find(columns, field.name);
        if (!c) faults.push_back({column_and_field(type, field), "", "query", "a column with this name"});
        else if (!can_hold(value.what, c->type)) faults.push_back({column_and_field(type, field), "", c->type, "a column that fits " + std::string(value.type)});
    }
    return faults;
}

std::vector<fault> read_row(const shape& type, void* object, std::span<const column> columns, const cells& row) {
    std::vector<fault> faults = check_columns(type, columns);
    if (!faults.empty()) return faults;
    for (const member& field : type.members) {
        const column* c = find(columns, field.name);
        const auto& cell = row[static_cast<std::size_t>(c - columns.data())];
        void* p = field.in(object);
        if (!cell) {
            if (field.type->what == kind::optional) field.type->clear(p);
            else faults.push_back({column_and_field(type, field), "null", c->type, "a value. Use std::optional if the column can be null"});
            continue;
        }
        if (field.type->what == kind::optional) p = field.type->add(p);
        const shape& value = value_type(*field.type);
        if (!parse_text(value, p, *cell)) faults.push_back({column_and_field(type, field), field.secret ? "******" : std::string(*cell), c->type, "a value that fits " + std::string(value.type)});
    }
    return faults;
}

}  // namespace jumper::detail
