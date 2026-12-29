#include "common.hpp"

#include <map>

namespace jumper::detail {
namespace {

struct binder {
    std::map<std::string, const setting*, std::less<>> settings;  // The last one of a key wins.
    std::map<std::string, const setting*, std::less<>> used;
    std::vector<fault> faults;

    bool any_below(const std::string& key) const {
        const auto next = settings.lower_bound(key);
        for (auto it = next; it != settings.end() && it->first.starts_with(key); ++it)
            if (it->first.size() == key.size() || it->first[key.size()] == '.' || it->first[key.size()] == '[') return true;
        return false;
    }

    void value(const shape& type, void* p, const std::string& key, bool hidden) {
        if (type.what == kind::object) return object(type, p, key, hidden);
        if (type.what == kind::optional) {
            if (any_below(key)) value(*type.inner, type.add(p), key, hidden);
            return;
        }
        const auto found = settings.find(key);
        if (type.what == kind::list) return list(type, p, key, hidden, found == settings.end() ? nullptr : found->second);
        if (found == settings.end()) return;
        used.insert(*found);
        single(type, p, *found->second, found->second->value, hidden);
    }

    void single(const shape& type, void* p, const setting& from, std::string_view text, bool hidden) {
        if (!parse_text(type, p, text)) faults.push_back({from.key, hidden ? "******" : std::string(text), from.source, "a value of type " + std::string(type.type)});
    }

    void list(const shape& type, void* p, const std::string& key, bool hidden, const setting* whole) {
        if (any_below(key)) type.clear(p);  // A list replaces its default. It does not add to it.
        if (whole && type.inner->what != kind::object && type.inner->what != kind::list) {
            used.emplace(key, whole);
            for (std::string_view rest = whole->value; !rest.empty();) {
                const std::size_t comma = rest.find(',');
                std::string_view one = rest.substr(0, comma);
                while (one.starts_with(' ')) one.remove_prefix(1);
                while (one.ends_with(' ')) one.remove_suffix(1);
                single(*type.inner, type.add(p), *whole, one, hidden);
                rest = comma == std::string_view::npos ? std::string_view{} : rest.substr(comma + 1);
            }
            return;
        }
        for (std::size_t i = 0;; ++i) {
            const std::string item = key + "[" + std::to_string(i) + "]";
            if (!any_below(item)) return;
            value(*type.inner, type.add(p), item, hidden);
        }
    }

    void object(const shape& type, void* p, const std::string& key, bool hidden) {  // A secret covers everything inside it
        for (const member& field : type.members) value(*field.type, field.in(p), key + "." + dashes(field.name), hidden || field.secret);
    }
};

}  // namespace

std::vector<fault> bind(const shape& type, void* object, std::string_view prefix, std::span<const setting> settings) {
    binder b;
    const std::string start = std::string(prefix) + ".";
    for (const setting& s : settings) if (s.key.starts_with(start)) b.settings[s.key] = &s;
    b.object(type, object, std::string(prefix), false);
    for (const auto& [key, s] : b.settings)
        if (!b.used.contains(key)) b.faults.push_back({key, "", s->source, "a key that exists"});  // The value may be a secret.
    std::vector<fault> broken;
    const place start_here{nullptr, prefix};
    check_rules(type, object, &start_here, dashes, "default", false, broken);
    for (fault& f : broken) {
        if (const auto from = b.settings.find(f.where); from != b.settings.end()) f.source = from->second->source;
        bool known = false;  // A value that was not read says nothing about its rules.
        for (const fault& earlier : b.faults) known |= earlier.where == f.where;
        if (!known) b.faults.push_back(std::move(f));
    }
    return std::move(b.faults);
}

}  // namespace jumper::detail
