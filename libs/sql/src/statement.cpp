#include "statement.hpp"

#include "base/src/fields.hpp"
#include "base/src/text.hpp"

#include <algorithm>
#include <limits>
#include <utility>

namespace jumper::detail {
namespace {

constexpr bool is_letter(char one) noexcept { return (one >= 'a' && one <= 'z') || (one >= 'A' && one <= 'Z') || one == '_'; }
constexpr bool is_in_a_word(char one) noexcept { return is_letter(one) || is_digit(one) || static_cast<unsigned char>(one) >= 0x80; }
constexpr bool is_space(char one) noexcept { return one == ' ' || (one >= '\t' && one <= '\r'); }

// Each gives the place after what begins at `at`.
std::size_t after_quotes(std::string_view text, std::size_t at, bool backslash_escapes) {
    const char quote = text[at++];
    while (at < text.size()) {
        const char one = text[at++];
        if (one == '\\' && backslash_escapes) at += at < text.size();
        else if (one == quote) {
            if (at == text.size() || text[at] != quote) return at;
            ++at; // The quote twice is the quote itself.
        }
    }
    return at;
}
std::size_t after_comment(const SqlDialect& dialect, std::string_view text, std::size_t at) {
    if (text[at] == '-') return std::min(text.find('\n', at), text.size());
    std::size_t depth = 0;
    while (at < text.size()) {
        const std::string_view two = text.substr(at, 2);
        if (two == "/*" && (depth == 0 || dialect.nested_comments)) ++depth, at += 2;
        else if (two == "*/") {
            at += 2;
            if (--depth == 0) return at;
        } else ++at;
    }
    return at;
}
bool begins_a_comment(std::string_view text, std::size_t at) { return text.substr(at, 2) == "--" || text.substr(at, 2) == "/*"; }
// `$$` or `$body$`: its length. 0: no such quote begins here.
std::size_t dollar_quote(std::string_view text, std::size_t at) {
    std::size_t end = at + 1;
    while (end < text.size() && is_in_a_word(text[end]) && !(end == at + 1 && is_digit(text[end]))) ++end;
    return end < text.size() && text[end] == '$' ? end + 1 - at : 0;
}

[[noreturn]] void cannot_be_sent(const char* what, std::string_view name, const std::string& reason, std::string fix = {}) {
    std::vector<Fault::Detail> details{{"what", what, {}}};
    if (!name.empty()) details.push_back({"name", std::string(name), {}});
    throw sql_fault(codes::statement_cannot_be_sent, reason, std::move(details), std::move(fix));
}

} // namespace

SqlFailure sql_failure(SqlFailure::Kind kind, bool answered, std::string said, std::string stage) {
    SqlFailure made;
    made.kind = kind;
    made.answered = answered;
    made.said = std::move(said);
    made.stage = std::move(stage);
    return made;
}
Error sql_fault(Code code, const std::string& reason, std::vector<Fault::Detail> details, std::string fix) {
    return Error(code, reason, {{code, reason, std::move(fix), {}, std::move(details)}});
}

std::vector<sql_piece> sql_pieces(const SqlDialect& dialect, std::string_view text) {
    std::vector<sql_piece> pieces;
    std::size_t kept = 0, at = 0; // What stands between them is SQL that goes on as it is.
    const auto found = [&](sql_piece::kind kind, std::size_t end, std::size_t skipped) {
        if (at != kept) pieces.push_back({sql_piece::kind::text, text.substr(kept, at - kept)});
        pieces.push_back({kind, text.substr(at + skipped, end - at - skipped)});
        kept = at = end;
    };
    while (at < text.size()) {
        const char one = text[at];
        if (is_in_a_word(one)) {
            const std::size_t word = at;
            while (at < text.size() && (is_in_a_word(text[at]) || text[at] == '$')) ++at; // `a$1` is one word.
            const bool is_e = at - word == 1 && (one == 'e' || one == 'E');
            if (is_e && dialect.escape_strings && at < text.size() && text[at] == '\'') at = after_quotes(text, at, true);
        } else if (one == '\'' || one == '"') at = after_quotes(text, at, false);
        else if (begins_a_comment(text, at)) at = after_comment(dialect, text, at);
        else if (one == '$') {
            if (at + 1 < text.size() && is_digit(text[at + 1])) {
                std::size_t end = at + 1;
                while (end < text.size() && is_digit(text[end])) ++end;
                found(sql_piece::kind::marker, end, 0);
            } else if (const std::size_t length = dialect.dollar_quotes ? dollar_quote(text, at) : 0; length != 0) {
                const std::size_t end = text.find(text.substr(at, length), at + length);
                at = end == std::string_view::npos ? text.size() : end + length;
            } else ++at;
        } else if (one == ':') {
            if (text.substr(at, 2) == "::") at += 2; // A cast.
            else if (at + 1 < text.size() && is_letter(text[at + 1])) {
                std::size_t end = at + 1;
                while (end < text.size() && (is_letter(text[end]) || is_digit(text[end]))) ++end;
                found(sql_piece::kind::name, end, 1);
            } else ++at;
        } else ++at;
    }
    if (at != kept) pieces.push_back({sql_piece::kind::text, text.substr(kept)});
    return pieces;
}

std::string sql_first_word(const SqlDialect& dialect, std::string_view text) {
    std::size_t at = 0;
    while (at < text.size() && !is_in_a_word(text[at])) {
        if (is_space(text[at]) || text[at] == ';') ++at;
        else if (begins_a_comment(text, at)) at = after_comment(dialect, text, at);
        else return {};
    }
    std::size_t end = at;
    while (end < text.size() && is_in_a_word(text[end])) ++end;
    return lowered(text.substr(at, end - at));
}

sql_sent sql_compose(const SqlDialect& dialect, const sql_call& call) {
    const std::string text = call.text.text();
    std::vector<bool> used(call.values.size());
    // A `param` goes before a field with the same name.
    const auto find = [&](std::string_view name) {
        std::size_t best = call.values.size();
        for (std::size_t at = 0; at < call.values.size(); ++at)
            if (call.values[at].name == name && (best == call.values.size() || !call.values[at].from_fields)) best = at;
        return best;
    };
    sql_sent sent;
    sent.text.reserve(text.size() + 16);
    std::vector<std::size_t> first_marker(call.values.size()); // From 1. 0: not in the text yet.
    for (const sql_piece& piece : sql_pieces(dialect, text)) {
        if (piece.is == sql_piece::kind::text) {
            sent.text += piece.text;
            continue;
        }
        if (piece.is == sql_piece::kind::marker)
            cannot_be_sent("text", {}, "the marker " + std::string(piece.text) + " of the database stands in the text of a statement.",
                           "write a name, such as :id, and give its value with .param(\"id\", id)");
        const std::size_t at = find(piece.text);
        if (at == call.values.size())
            cannot_be_sent("value_missing", piece.text, "the name :" + std::string(piece.text) + " in the text of a statement has no value.",
                           "give it with .param(\"" + std::string(piece.text) + "\", value)");
        const sql_named& named = call.values[at];
        used[at] = true;
        if (named.values.empty() && named.is_list)
            cannot_be_sent("empty_list", piece.text, "the list for :" + std::string(piece.text) + " is empty.", "leave the part out with jumper::Sql::when");
        if (named.values.empty())
            cannot_be_sent("value", piece.text, "the field for :" + std::string(piece.text) + " is a list, a duration or a struct, and no single value.");
        if (first_marker[at] == 0) {
            first_marker[at] = sent.values.size() + 1;
            for (const SqlValue& value : named.values) {
                if (value.kind == SqlValue::Kind::text && value.text.find('\0') != std::string::npos)
                    cannot_be_sent("value", piece.text, "the text for :" + std::string(piece.text) + " holds a zero byte.");
                sent.values.push_back(value);
            }
        }
        for (std::size_t one = 0; one < named.values.size(); ++one) {
            sent.text += one == 0 ? "$" : ", $";
            append_number(sent.text, static_cast<std::uint64_t>(first_marker[at] + one));
        }
    }
    // A name in a part that is switched off is known, and its value is not sent.
    if (const std::string absent = call.text.absent(); !absent.empty())
        for (const sql_piece& piece : sql_pieces(dialect, absent))
            if (piece.is == sql_piece::kind::name)
                if (const std::size_t at = find(piece.text); at != call.values.size()) used[at] = true;
    for (std::size_t at = 0; at < call.values.size(); ++at)
        if (!used[at] && !call.values[at].from_fields)
            cannot_be_sent("value_unused", call.values[at].name, "the text of a statement has no name :" + call.values[at].name + " for a value that was given.");
    return sent;
}

// ---- Binding.

void sql_text_too_long() { cannot_be_sent("parts", {}, "a statement is joined from more than 16 parts."); }

std::int64_t sql_whole(std::uint64_t value) {
    if (value > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) cannot_be_sent("value", {}, "a number is larger than a database holds.");
    return static_cast<std::int64_t>(value);
}

void sql_bind(sql_call& call, std::string_view name, std::vector<SqlValue> values, bool is_list) {
    for (sql_named& one : call.values)
        if (one.name == name && !one.from_fields) {
            one.values = std::move(values);
            one.is_list = is_list;
            return;
        }
    call.values.push_back({std::string(name), std::move(values), is_list, false});
}

void sql_limit(sql_call& call, std::chrono::nanoseconds limit) {
    if (limit <= std::chrono::nanoseconds::zero()) cannot_be_sent("limit", {}, "the time limit of a statement is not above zero.");
    call.limit = limit;
    call.has_limit = true;
}

void sql_bind_fields(sql_call& call, const shape& fields, list_mark mark, std::string_view type, const void* object) {
    check_mark(fields, mark, type);
    std::erase_if(call.values, [](const sql_named& one) { return one.from_fields; });
    for (const member& one : fields.members) {
        const shape* of = one.type;
        const void* place = inside_of(one, object);
        SqlValue value;
        const bool is_optional = of->kind == field_kind::optional;
        if (is_optional) {
            value.null = of->size(place) == 0;
            place = value.null ? nullptr : of->at(const_cast<void*>(place), 0);
            of = of->inner;
        } else value.null = false;
        sql_named named{std::string(one.name), {}, false, true};
        bool is_value = true;
        switch (of->kind) {
        case field_kind::boolean:
            value.kind = SqlValue::Kind::boolean;
            if (!value.null) value.integer = *static_cast<const bool*>(place) ? 1 : 0;
            break;
        case field_kind::integer:
            value.kind = SqlValue::Kind::integer;
            value.width = (of->is_signed ? of->width <= 4 : of->width < 4) ? 4 : 8;
            if (!value.null) {
                const whole number = get_whole(*of, place);
                value.integer = number.negative ? static_cast<std::int64_t>(0 - number.size) : sql_whole(number.size);
            }
            break;
        case field_kind::real:
            value.kind = SqlValue::Kind::real;
            if (!value.null) value.real = get_real(*of, place);
            break;
        case field_kind::text:
            if (!value.null) value.text = *static_cast<const std::string*>(place);
            break;
        default: is_value = false; // A moment and bytes are kinds of a value too: see the end of this function.
        }
        if (of->kind == field_kind::moment || of->kind == field_kind::bytes) not_in_the_slice("a field with a time or with bytes in param_source");
        if (is_value) named.values.push_back(std::move(value));
        call.values.push_back(std::move(named));
    }
}

} // namespace jumper::detail
