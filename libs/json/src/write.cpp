#include <jumper/json/json.hpp>

#include "base/src/fields.hpp"
#include "base/src/text.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace jumper::detail {
namespace {

void write(std::string& out, const shape& type, const void* value);

void write_name(std::string& out, const member& of) {
    if (!of.json.empty()) return append_json_text(out, of.json);
    out += '"'; // The name of a field needs no escape: it is an identifier.
    json_speller name{of.name};
    for (int letter = name.next(); letter >= 0; letter = name.next()) out += static_cast<char>(static_cast<unsigned char>(letter));
    out += '"';
}

// Only for a field that `omit_empty` takes: an optional, a text, a list or bytes.
bool is_empty(const shape& type, const void* value) {
    if (type.kind == field_kind::text) return static_cast<const std::string*>(value)->empty();
    if (type.kind == field_kind::bytes) return static_cast<const std::vector<std::byte>*>(value)->empty();
    return type.size(value) == 0;
}

void write_object(std::string& out, const shape& type, const void* object) {
    char before = '{';
    for (const member& field : type.members) {
        if (field.omit_empty && is_empty(*field.type, inside_of(field, object))) continue;
        out += before;
        before = ',';
        write_name(out, field);
        out += ':';
        if (field.secret) out += "\"******\"";
        else write(out, *field.type, inside_of(field, object));
    }
    if (before == '{') out += '{';
    out += '}';
}

void write(std::string& out, const shape& type, const void* value) {
    switch (type.kind) {
    case field_kind::boolean: out += *static_cast<const bool*>(value) ? "true" : "false"; return;
    case field_kind::integer: {
        const whole number = get_whole(type, value);
        if (number.negative && number.size != 0) out += '-';
        append_number(out, number.size);
        return;
    }
    case field_kind::real:
        if (!(type.width == sizeof(float) ? append_number(out, *static_cast<const float*>(value)) : append_number(out, *static_cast<const double*>(value)))) out += "null";
        return;
    case field_kind::text: append_json_text(out, *static_cast<const std::string*>(value)); return;
    case field_kind::object: write_object(out, type, value); return;
    case field_kind::list: {
        out += '[';
        const std::size_t size = type.size(value);
        for (std::size_t at = 0; at < size; ++at) {
            if (at != 0) out += ',';
            write(out, *type.inner, type.at(const_cast<void*>(value), at)); // The table has no const form.
        }
        out += ']';
        return;
    }
    case field_kind::optional:
        if (type.size(value) == 0) out += "null";
        else write(out, *type.inner, type.at(const_cast<void*>(value), 0));
        return;
    case field_kind::duration: not_in_the_slice("writing a duration as JSON");
    case field_kind::moment: not_in_the_slice("a moment in time in JSON");
    case field_kind::bytes: not_in_the_slice("bytes in JSON");
    }
}

} // namespace

std::string write_json(const shape& fields, list_mark mark, const void* object) {
    check_mark(fields, mark, fields.name);
    std::string out;
    write(out, fields, object);
    return out;
}

} // namespace jumper::detail
