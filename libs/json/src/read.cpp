#include "parse.hpp"

#include "base/src/fields.hpp"
#include "base/src/text.hpp"


namespace jumper {
namespace detail {
namespace {

constexpr std::size_t most_faults = 100;

// Where a value sits. It lives on the stack of the walk, and becomes a text only for a fault.
struct place {
    const place* outer = nullptr;
    const member* of = nullptr; // Null: an item of a list, with its index.
    std::size_t index = 0;
};
void append_name(std::string& out, const member& of) {
    if (!of.json.empty()) {
        out += of.json;
        return;
    }
    json_speller name{of.name};
    for (int letter = name.next(); letter >= 0; letter = name.next()) out += static_cast<char>(static_cast<unsigned char>(letter));
}
void append_path(std::string& out, const place* at) {
    if (at == nullptr) return;
    append_path(out, at->outer);
    if (at->of == nullptr) {
        out += '[';
        append_number(out, std::uint64_t{at->index});
        out += ']';
        return;
    }
    if (!out.empty()) out += '.';
    append_name(out, *at->of);
}
bool same_name(const member& of, std::string_view name) {
    if (!of.json.empty()) return of.json == name;
    json_speller ours{of.name};
    for (const char letter : name)
        if (ours.next() != static_cast<int>(static_cast<unsigned char>(letter))) return false;
    return ours.next() < 0;
}

class walker {
public:
    walker(const parsed_json& from, std::vector<Fault>& faults) : from_(from), faults_(faults) {}

    // False: the value is of the wrong kind, and the field keeps what it had.
    // It calls itself for what sits inside, so its frame is small too.
    bool value(const shape& type, std::uint32_t token, void* into, const place* at) {
        const json_token& one = from_.tokens[token];
        if (type.kind == field_kind::object) {
            if (one.kind != token_kind::object) return wrong(type, at);
            object(type, token, into, at);
            return true;
        }
        if (type.kind == field_kind::list) {
            if (one.kind != token_kind::list) return wrong(type, at);
            type.clear(into);
            place here{at, nullptr, 0};
            for (std::uint32_t item = token + 1; item < one.next && !full(); item = from_.tokens[item].next, ++here.index) value(*type.inner, item, type.add(into), &here);
            return true;
        }
        if (type.kind == field_kind::optional) {
            type.clear(into);
            return one.kind == token_kind::null || value(*type.inner, token, type.add(into), at);
        }
        return scalar(type, one, into) || wrong(type, at);
    }

private:
    bool scalar(const shape& type, const json_token& one, void* into) const {
        const bool is_number = one.kind == token_kind::number;
        const bool is_bool = one.kind == token_kind::truth || one.kind == token_kind::untruth;
        switch (type.kind) {
        case field_kind::boolean:
            if (is_bool) *static_cast<bool*>(into) = one.kind == token_kind::truth;
            return is_bool;
        case field_kind::integer: {
            const auto number = is_number ? read_whole(from_.letters(one)) : std::nullopt;
            return number && set_whole(type, into, *number);
        }
        case field_kind::real: {
            const auto number = is_number ? read_real(from_.letters(one)) : std::nullopt;
            return number && set_real(type, into, *number);
        }
        case field_kind::text:
            if (one.kind == token_kind::text) *static_cast<std::string*>(into) = from_.words(one);
            else if (is_number || is_bool) *static_cast<std::string*>(into) = from_.letters(one);
            else return false;
            return true;
        case field_kind::duration: {
            const auto time = one.kind == token_kind::text ? read_duration(from_.words(one)) : std::nullopt;
            return time && type.set_nanoseconds(into, time->count());
        }
        case field_kind::moment: not_in_the_slice("a moment in time in JSON");
        case field_kind::bytes: not_in_the_slice("bytes in JSON");
        case field_kind::object:
        case field_kind::list:
        case field_kind::optional: break; // `value` has them.
        }
        return false;
    }

    bool full() const noexcept { return faults_.size() >= most_faults; }
    void add(Code code, std::string reason, const place* at, std::string rule) {
        if (full()) return;
        Fault fault{code, std::move(reason), {}, {}, {}};
        std::string path;
        append_path(path, at);
        if (!path.empty()) fault.details.push_back({"field", std::move(path), {}});
        fault.details.push_back({"rule", std::move(rule), {}});
        faults_.push_back(std::move(fault));
    }
    bool wrong(const shape& type, const place* at) {
        const std::string_view kind = kind_name(type.kind);
        add(codes::wrong_kind, "the value is no " + std::string(kind) + ".", at, std::string(kind));
        return false;
    }

    // A struct that holds itself calls this once for each level of the text, so its frame is small. What needs room is in
    // functions that have returned before the next level begins.
    void object(const shape& type, std::uint32_t token, void* into, const place* outer) {
        const std::size_t base = found_.size();
        find_members(type, token);
        for (std::size_t at = 0; at < type.members.size() && !full(); ++at) {
            const member& field = type.members[at];
            const place here{outer, &field, 0};
            const std::uint32_t found = found_[base + at];
            if (found != absent && !value(*field.type, found, field.in(into), &here)) continue; // One fault for one field.
            finish(field, found == absent, into, here);
        }
        found_.resize(base);
    }
    // Appends to `found_` the value of each field. The last one that comes counts, and `null` is as good as none.
    void find_members(const shape& type, std::uint32_t token) {
        const std::size_t base = found_.size();
        found_.resize(base + type.members.size(), absent);
        for (std::uint32_t name = token + 1; name < from_.tokens[token].next; name = from_.tokens[name + 1].next) {
            const json_token& one = from_.tokens[name];
            const std::string plain = one.escaped ? from_.words(one) : std::string{};
            const std::string_view letters = one.escaped ? std::string_view(plain) : from_.letters(one);
            for (std::size_t at = 0; at < type.members.size(); ++at) {
                if (!same_name(type.members[at], letters)) continue;
                found_[base + at] = from_.tokens[name + 1].kind == token_kind::null ? absent : name + 1;
                break;
            }
        }
    }
    void finish(const member& field, bool empty, void* into, const place& here) {
        if (empty && field.required) return add(codes::missing_member, "a value is required.", &here, "required");
        void* const target = field.in(into);
        if (empty && field.type->kind == field_kind::optional) field.type->clear(target);
        check_rules(field, target, [&](const std::string& rule) { add(codes::broken_json_rule, "the value breaks the rule " + rule + ".", &here, rule); });
    }

    static constexpr std::uint32_t absent = 0; // The first token is never a member.
    std::vector<std::uint32_t> found_;
    const parsed_json& from_;
    std::vector<Fault>& faults_;
};

} // namespace

std::unique_ptr<Error> read_json(std::string_view text, const JsonLimits& limits, const shape& fields, list_mark mark, void* object) {
    check_mark(fields, mark, fields.name);
    parsed_json parsed;
    std::vector<Fault> faults;
    if (auto fault = parse_json(text, limits, parsed)) faults.push_back(std::move(*fault));
    else walker(parsed, faults).value(fields, 0, object, nullptr);
    if (faults.empty()) return nullptr;
    return std::make_unique<Error>(codes::json_refused, "the JSON text was refused.", std::move(faults));
}

} // namespace detail
} // namespace jumper
