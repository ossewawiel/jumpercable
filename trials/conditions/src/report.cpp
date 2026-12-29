// The decision as JSON for tools, and its faults as text for people.
#include "decide.hpp"
#include <cstdlib>
#include <format>
#if __has_include(<cxxabi.h>)
#include <cxxabi.h>
#endif

namespace jumper {

std::string name_of(detail::type_id type) {  // As in trial 2: *type is jumper::type<T>, and this gives T.
    const std::type_info& id = **type;
#if __has_include(<cxxabi.h>)
    int status = 0;
    const std::unique_ptr<char, decltype(&std::free)> plain(abi::__cxa_demangle(id.name(), nullptr, nullptr, &status), &std::free);
    std::string all = status == 0 ? plain.get() : id.name();
#else
    std::string all = id.name();
    for (std::string_view word : {"struct ", "class ", "enum ", "union "})
        for (auto at = all.find(word); at != all.npos; at = all.find(word, at))
            if (at == 0 || std::string_view("<, (").contains(all[at - 1])) all.erase(at, word.size());
            else at += word.size();
#endif
    const auto from = all.find('<') + 1;
    all = all.substr(from, all.rfind('>') - from);
    while (all.ends_with(' ')) all.pop_back();
    return all;
}
std::string place_of(const Unit& u) { return std::format("{}:{}", u.at.file_name(), u.at.line()); }
std::string label_of(const Decision& d, std::size_t u) {
    const Unit& unit = d.units[u];
    if (unit.is_starter) return "the starter " + unit.name;
    return unit.name + (unit.starter == nobody ? " (yours)" : " (from " + d.units[unit.starter].name + ")");
}
std::string question_of(const Asked& a) {
    switch (a.asks) {
    case Condition::Asks::property: return "property " + a.text + (a.any_value ? "" : " is " + a.value) + (a.unset_too ? ", or not set" : "");
    case Condition::Asks::starter: return "starter " + a.text;
    case Condition::Asks::present: return "present " + name_of(a.type);
    case Condition::Asks::missing: return "missing " + name_of(a.type);
    }
    return "";
}

namespace {

std::string quoted(std::string_view text) {
    std::string out = "\"";
    for (char c : text) {
        if (c == '"' || c == '\\') (out += '\\') += c;
        else if (static_cast<unsigned char>(c) < 0x20) out += std::format("\\u{:04x}", static_cast<unsigned char>(c));
        else out += c;
    }
    return out + '"';
}
std::string word(Answer a) { return a == Answer::open ? "null" : a == Answer::yes ? "true" : "false"; }

struct Rows {  // A JSON array, one item on each line
    std::string text = "[";
    void add(const std::string& item, const char* indent) { text += (text.size() > 1 ? ",\n" : "\n") + std::string(indent) + item; }
    std::string done() const { return text + "]"; }
};

std::string conditions_of(const Decision& d, std::size_t u, const char* indent) {
    Rows rows;
    for (std::size_t c = 0; c < d.units[u].conditions.size(); ++c)
        rows.add(std::format("{{\"asks\":{},\"holds\":{},\"because\":{}}}", quoted(question_of(d.units[u].conditions[c])), word(d.reasons[u][c].holds),
                             quoted(d.reasons[u][c].because)), indent);
    return rows.done();
}
std::string component(const Decision& d, std::size_t u, const char* indent) {
    std::string as;
    for (auto t : d.units[u].gives) as += (as.empty() ? "" : ",") + quoted(name_of(t));
    return std::format("{{\"type\":{},\"used\":{},\"gives\":[{}],\"conditions\":{},\"file\":{},\"line\":{}}}", quoted(d.units[u].name), word(d.answers[u]), as,
                       conditions_of(d, u, indent), quoted(d.units[u].at.file_name()), d.units[u].at.line());
}

}  // namespace

std::string as_json(const Decision& d) {
    Rows starters, yours, orders, faults;
    for (std::size_t s = 0; s < d.units.size(); ++s) {
        if (!d.units[s].is_starter) {
            if (d.units[s].starter == nobody) yours.add(component(d, s, "   "), "  ");
            continue;
        }
        Rows parts;
        for (std::size_t u = 0; u < d.units.size(); ++u)
            if (d.units[u].starter == s) parts.add(component(d, u, "     "), "    ");
        starters.add(std::format("{{\"name\":{},\"active\":{},\"conditions\":{},\n   \"components\":{}}}", quoted(d.units[s].name), word(d.answers[s]),
                                 conditions_of(d, s, "    "), parts.done()), "  ");
    }
    for (const Order& o : d.orders) orders.add(std::format("{{\"first\":{},\"then\":{}}}", quoted(o.first), quoted(o.second)), "  ");
    for (const Fault& f : d.faults) faults.add(std::format("{{\"kind\":{},\"what\":{},\"fix\":{}}}", quoted(f.kind), quoted(f.what), quoted(f.fix)), "  ");
    return "{\"starters\":" + starters.done() + ",\n\"yours\":" + yours.done() + ",\n\"orders\":" + orders.done() + ",\n\"faults\":" + faults.done() + "}\n";
}

std::string as_text(const Decision& d) {
    if (d.faults.empty()) return "";
    std::string out = std::format("{} fault{} in the list\n", d.faults.size(), d.faults.size() == 1 ? "" : "s");
    for (std::size_t i = 0; i < d.faults.size(); ++i) {
        const Fault& f = d.faults[i];
        out += std::format("\n{}. {}: {}\n", i + 1, f.kind, f.what);
        for (auto u : f.at) out += std::format("     {}  {}\n", place_of(d.units[u]), label_of(d, u));
        out += "   " + f.fix + ".\n";
    }
    return out;
}

}  // namespace jumper
