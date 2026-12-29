// The graph and its faults, as JSON for tools and as text for people.
#include "graph.hpp"
#include <format>

namespace jumper {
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

template <class List, class Write> std::string array(const List& list, Write write) {
    std::string out = "[";
    for (const auto& item : list) out += (out.size() > 1 ? "," : "") + write(item);
    return out + "]";
}

}  // namespace

std::string as_json(const Graph& g) {
    const auto id = [](std::size_t i) { return i == nobody ? std::string("null") : std::to_string(i); };
    std::vector<std::size_t> all;
    for (std::size_t i = 0; i < g.nodes.size(); ++i) all.push_back(i);
    std::string out = "{\"components\":" + array(all, [&](std::size_t i) {
        const Node& n = *g.nodes[i];
        std::size_t next = 0;
        return "\n {\"id\":" + id(i) + ",\"type\":" + quoted(n.name)
            + ",\"tag\":" + (n.tag ? quoted(name_of(n.tag)) : "null")
            + ",\"as\":" + array(n.as, [](const Provided& p) { return quoted(name_of(p.what.id)); })
            + ",\"needs\":" + array(n.needs, [&](const detail::type_ref& t) {
                  const auto from = g.sources[i].empty() ? nobody : g.sources[i][next++].node;
                  return "{\"type\":" + quoted(name_of(t)) + ",\"from\":" + id(from) + "}"; })
            + ",\"default_for\":" + (n.made.default_for ? quoted(name_of(n.made.default_for)) : "null") + ",\"replaced_by\":" + id(g.replaced_by[i])
            + ",\"file\":" + quoted(n.made.at.file_name()) + ",\"line\":" + std::to_string(n.made.at.line()) + "}";
    });
    out += ",\n\"order\":" + (g.faults.empty() ? array(g.order, id) : "null");
    out += ",\n\"faults\":" + array(g.faults, [&](const Fault& f) {
        return "\n {\"kind\":" + quoted(f.kind) + ",\"what\":" + quoted(f.what) + ",\"components\":" + array(f.at, id) + ",\"fix\":" + quoted(f.fix) + "}";
    });
    return out + "}\n";
}

std::string as_text(const Graph& g) {
    if (g.faults.empty()) return "";
    std::string out = std::format("{} fault{} in the list of components\n", g.faults.size(), g.faults.size() == 1 ? "" : "s");
    for (std::size_t i = 0; i < g.faults.size(); ++i) {
        const Fault& f = g.faults[i];
        out += std::format("\n{}. {}: {}\n", i + 1, f.kind, f.what);
        for (auto n : f.at) out += std::format("     {}  {}\n", place_of(*g.nodes[n]), g.nodes[n]->name);
        out += "   " + f.fix + ".\n";
    }
    return out;
}

}  // namespace jumper
