#include "settings.hpp"

#include "base/src/fields.hpp"
#include "base/src/text.hpp"

#include <algorithm>
#include <limits>

namespace jumper::detail {
namespace {

std::string spelled(std::string_view name) { // `time_to_pay` is `time-to-pay`.
    std::string out(name);
    std::replace(out.begin(), out.end(), '_', '-');
    return out;
}
std::string below(std::string_view prefix, std::string_view name) {
    return prefix.empty() ? spelled(name) : std::string(prefix) + "." + spelled(name);
}
std::string item(const std::string& key, std::size_t place) { return key + "[" + std::to_string(place) + "]"; }

// Whether a source has this key, or a key below it.
bool has_any(const settings_source& source, const std::string& key) {
    std::string plain = plain_key(key);
    if (source.is_environment) {
        std::string name;
        for (const char letter : plain)
            if (letter != ']') name += letter == '.' || letter == '[' ? '_' : letter >= 'a' && letter <= 'z' ? static_cast<char>(letter - 'a' + 'A') : letter;
        if (source.values.contains(name)) return true;
        name += '_';
        const auto next = source.values.lower_bound(name);
        return next != source.values.end() && next->first.starts_with(name);
    }
    if (source.values.contains(plain)) return true;
    for (const char sign : {'.', '['}) {
        const std::string start = plain + sign;
        const auto next = source.values.lower_bound(start);
        if (next != source.values.end() && next->first.starts_with(start)) return true;
    }
    return false;
}
const settings_source* highest_with(const config_state& config, const std::string& key) {
    for (auto source = config.sources.rbegin(); source != config.sources.rend(); ++source)
        if (has_any(*source, key)) return &*source;
    return nullptr;
}

class binder {
public:
    binder(const config_state& config, std::vector<Fault>& faults) : config_(config), faults_(faults) {}

    void object(const shape& fields, void* object, std::string_view prefix, bool is_secret) {
        for (const member& one : fields.members) field(one, one.in(object), below(prefix, one.name), is_secret || one.secret);
    }

private:
    void field(const member& of, void* field, const std::string& key, bool is_secret) {
        const std::size_t before = faults_.size();
        const bool given = value(*of.type, of.bytes, field, key, is_secret);
        if (faults_.size() != before) return; // What is wrong already has no rule to break.
        if (!given && of.required) {
            add(codes::missing_value, "the setting " + key + " is required, and no source gives it.", "set " + key + ".", {}, {{"key", key, {}}});
            return;
        }
        if (of.rules.begin() == of.rules.end()) return;
        const setting* const from = config_.find(plain_key(key));
        const std::string source = from != nullptr ? from->source : given ? std::string("several keys") : std::string("the default in the code");
        const std::string shown = is_secret ? "******" : from != nullptr ? from->value : std::string{};
        check_rules(of, field, [&](std::string rule) {
            add(codes::broken_rule, "the setting " + key + " breaks the rule " + rule + ".", {}, from != nullptr ? from->source : std::string{},
                {{"key", key, {}}, {"value", shown, {}}, {"source", source, {}}, {"rule", std::move(rule), {}}});
        });
    }

    // True when a source gave the value.
    bool value(const shape& type, bool counts_bytes, void* field, const std::string& key, bool is_secret) {
        switch (type.kind) {
        case field_kind::object:
            object(type, field, key, is_secret);
            return highest_with(config_, key) != nullptr;
        case field_kind::optional: {
            if (highest_with(config_, key) == nullptr) return false;
            return value(*type.inner, counts_bytes, type.add(field), key, is_secret);
        }
        case field_kind::list: return list(type, counts_bytes, field, key, is_secret);
        case field_kind::boolean:
        case field_kind::integer:
        case field_kind::real:
        case field_kind::text:
        case field_kind::duration:
        case field_kind::moment:
        case field_kind::bytes: break;
        }
        const setting* const from = config_.find(plain_key(key));
        if (from == nullptr) return false;
        text(type, counts_bytes, field, key, from->value, from->source, is_secret);
        return true;
    }
    void text(const shape& type, bool counts_bytes, void* field, const std::string& key, std::string_view given, const std::string& source, bool is_secret) {
        if (read_value(type, counts_bytes, given, field)) return;
        const std::string wanted = counts_bytes ? "number of bytes" : std::string(kind_name(type.kind));
        const std::string shown = is_secret ? "******" : std::string(given);
        add(codes::unreadable_value, "the setting " + key + " is `" + shown + "`, and that is no " + wanted + " that its field can hold.", {}, source,
            {{"key", key, {}}, {"value", shown, {}}, {"source", source, {}}, {"type", wanted, {}}});
    }
    // One source gives the whole list: the lists of two sources are never mixed.
    bool list(const shape& type, bool counts_bytes, void* field, const std::string& key, bool is_secret) {
        const settings_source* const from = highest_with(config_, key);
        if (from == nullptr) return false;
        type.clear(field);
        if (has_any(*from, item(key, 0))) {
            for (std::size_t place = 0; has_any(*from, item(key, place)); ++place) value(*type.inner, counts_bytes, type.add(field), item(key, place), is_secret);
            return true;
        }
        const setting* const whole = config_.find(plain_key(key));
        if (whole == nullptr) return true; // Keys such as `tags[1]` without `tags[0]`: the unknown keys tell.
        for (std::string_view rest = whole->value; !rest.empty();) {
            const std::size_t comma = std::min(rest.find(','), rest.size());
            std::string_view part = rest.substr(0, comma);
            while (part.starts_with(' ')) part.remove_prefix(1);
            while (part.ends_with(' ')) part.remove_suffix(1);
            text(*type.inner, counts_bytes, type.add(field), key, part, whole->source, is_secret);
            rest.remove_prefix(std::min(comma + 1, rest.size()));
        }
        return true;
    }
    void add(Code code, std::string reason, std::string fix, std::string where, std::vector<Fault::Detail> details) {
        faults_.push_back({code, std::move(reason), std::move(fix), std::move(where), std::move(details)});
    }

    const config_state& config_;
    std::vector<Fault>& faults_;
};

std::string without_indexes(std::string_view key) { // `lines[12].sku` is `lines[].sku`.
    std::string out;
    bool inside = false;
    for (const char letter : key) {
        if (letter == ']') inside = false;
        if (!inside) out += letter;
        if (letter == '[') inside = true;
    }
    return out;
}

} // namespace

void bind_fields(const config_state& config, const shape& fields, void* object, std::string_view prefix, std::vector<Fault>& faults) {
    binder(config, faults).object(fields, object, prefix, false);
}

void known_keys::walk(const shape& type, const std::string& key) {
    switch (type.kind) {
    case field_kind::object:
        for (const member& one : type.members) walk(*one.type, below(key, one.name));
        return;
    case field_kind::optional: walk(*type.inner, key); return;
    case field_kind::list:
        if (type.inner->kind != field_kind::object) keys_.try_emplace(plain_key(key), key);
        walk(*type.inner, key + "[]");
        return;
    case field_kind::boolean:
    case field_kind::integer:
    case field_kind::real:
    case field_kind::text:
    case field_kind::duration:
    case field_kind::moment:
    case field_kind::bytes: keys_.try_emplace(plain_key(key), key);
    }
}
void known_keys::add(const shape& fields, std::string_view prefix) {
    prefixes_.insert(plain_key(prefix));
    walk(fields, std::string(prefix));
}
void known_keys::add(std::string_view key) { keys_.try_emplace(plain_key(key), key); }

void known_keys::find_unknown(const config_state& config, std::vector<Fault>& faults) const {
    for (const settings_source& source : config.sources) {
        if (source.is_environment) continue; // A platform sets variables of its own.
        for (const auto& [plain, from] : source.values) {
            const bool is_ours = std::any_of(prefixes_.begin(), prefixes_.end(),
                                             [&key = plain](const std::string& prefix) { return prefix.empty() || key == prefix || key.starts_with(prefix + "."); });
            if (!is_ours || keys_.contains(without_indexes(plain))) continue;
            std::string closest;
            std::size_t least = std::numeric_limits<std::size_t>::max();
            for (const auto& [known, shown] : keys_) {
                const std::size_t apart = letters_apart(plain, known);
                if (apart < least) least = apart, closest = shown;
            }
            faults.push_back({codes::unknown_key, "nothing knows the setting " + from.key + ".", closest.empty() ? std::string{} : "did you mean " + closest + "?", from.source,
                              {{"key", from.key, {}}, Fault::Detail{"source", from.source, from.source}, {"closest", closest, {}}}});
        }
    }
}

void bind(const Config& config, const shape& fields, list_mark mark, std::string_view type_name, void* object, std::string_view prefix) {
    check_mark(fields, mark, type_name);
    std::vector<Fault> faults;
    bind_fields(state_of(config), fields, object, prefix, faults);
    known_keys known;
    known.add(fields, prefix);
    known.find_unknown(state_of(config), faults);
    if (faults.empty()) return;
    throw Error(codes::settings_refused, "the settings under `" + std::string(prefix) + "` cannot be used.", std::move(faults));
}

} // namespace jumper::detail
