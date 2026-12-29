// Finds every fault in the list, and the order of construction. Knows components only as rows.
#include "graph.hpp"
#include "known_starters.hpp"
#include <algorithm>
#include <cstdlib>
#include <memory>
#include <ranges>
#include <unordered_map>
#if __has_include(<cxxabi.h>)
#include <cxxabi.h>
#endif

namespace jumper {

std::string name_of(detail::type_id type) {  // *type is jumper::type<T>, and this gives T
    const std::type_info& id = **type;
#if __has_include(<cxxabi.h>)
    int status = 0;
    const std::unique_ptr<char, decltype(&std::free)> plain(abi::__cxa_demangle(id.name(), nullptr, nullptr, &status), &std::free);
    std::string all = status == 0 ? plain.get() : id.name();
#else
    std::string all = id.name();
    const std::string_view unnamed = "`anonymous namespace'";
    for (auto at = all.find(unnamed); at != all.npos; at = all.find(unnamed, at)) all.replace(at, unnamed.size(), "(anonymous namespace)");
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

std::string name_of(const detail::type_ref& t) {
    return t.tag ? "tagged<" + name_of(t.tag) + ", " + name_of(t.id) + ">" : name_of(t.id);
}

std::string place_of(const Node& n) { return std::string(n.made.at.file_name()) + ":" + std::to_string(n.made.at.line()); }

namespace {

struct Finder {
    Graph g;
    std::unordered_map<detail::type_id, std::vector<Source>> by_type;

    bool here(std::size_t i) const { return g.replaced_by[i] == nobody; }
    std::string named(std::size_t i) const { return g.nodes[i]->name; }

    // A default steps aside for a user component of its own class, or of the type that it stands in for. Its further types do not count: many
    // components may give the same small interface.
    void replace_defaults() {
        for (std::size_t i = 0; i < g.nodes.size(); ++i) {
            if (!g.nodes[i]->made.default_for) continue;
            for (auto id : {g.nodes[i]->made.self.id, g.nodes[i]->made.default_for})
                for (const Source& s : by_type[id])
                    if (!g.nodes[s.node]->made.default_for) g.replaced_by[i] = std::min(g.replaced_by[i], s.node);
        }
    }

    void missing(std::size_t wanting, const detail::type_ref& need) {
        const std::string type = name_of(need.id);
        Fault f{"missing", named(wanting) + " needs " + name_of(need) + ", and no component provides it", {wanting}, ""};
        const auto show = [&](std::size_t n) { if (!std::ranges::contains(f.at, n)) f.at.push_back(n); };
        for (const Source& s : by_type[need.id]) {  // Only a tag can keep these out.
            if (!here(s.node)) continue;
            show(s.node);
            f.fix = "Add .tag<" + name_of(need.tag) + ">() to the component that this one means";
        }
        for (const Source& s : by_type[need.id]) {
            if (here(s.node) || !f.fix.empty()) continue;
            const auto by = g.replaced_by[s.node];
            show(s.node);
            show(by);
            f.fix = named(by) + " replaced the default " + named(s.node) + ", which provided it. If " + named(by) + " is a " + type + " too, add .as<" + type
                  + ">() to it. If not, add a component that is";
        }
        const auto starter = starter_for(type);
        if (f.fix.empty()) f.fix = !starter.empty() ? "The starter " + std::string(starter) + " provides it. Add that to the list in main"
                                                    : "Add " + type + ", or add .as<" + type + ">() to the component that implements it";
        g.faults.push_back(std::move(f));
    }

    void connect(std::size_t wanting) {
        for (const auto& need : g.nodes[wanting]->needs) {
            std::vector<Source> found;
            if (const auto it = by_type.find(need.id); it != by_type.end())
                std::ranges::copy_if(it->second, std::back_inserter(found), [&](const Source& s) {
                    return here(s.node) && (!need.tag || g.nodes[s.node]->tag == need.tag);
                });
            g.sources[wanting].push_back(found.size() == 1 ? found[0] : Source{});
            if (found.empty()) missing(wanting, need);
            if (found.size() < 2) continue;
            const std::string type = name_of(need.id);
            Fault f{"ambiguous", named(wanting) + " needs " + name_of(need) + ", and " + std::to_string(found.size()) + " components provide it", {wanting},
                    "Remove one, or add .tag<Name>() to one and ask for jumper::tagged<Name, " + type + ">"};
            for (const Source& s : found) f.at.push_back(s.node);
            g.faults.push_back(std::move(f));
        }
    }

    enum class mark : unsigned char { fresh, open, done };
    std::vector<mark> marks;
    std::vector<std::size_t> path;

    void visit(std::size_t i) {
        if (marks[i] == mark::done) return;
        if (marks[i] == mark::open) {
            Fault f{"cycle", "", {std::ranges::find(path, i), path.end()}, "Take what both sides need out into a third component"};
            for (auto n : f.at) f.what += named(n) + " -> ";
            f.what += named(i);
            g.faults.push_back(std::move(f));
            return;
        }
        marks[i] = mark::open;
        path.push_back(i);
        for (const Source& s : g.sources[i])
            if (s.node != nobody) visit(s.node);
        path.pop_back();
        marks[i] = mark::done;
        g.order.push_back(i);
    }
};

}  // namespace

Graph analyse(const Registry::Nodes& list) {
    Finder f;
    for (const Node& n : list.all) f.g.nodes.push_back(&n);
    // Everything that a row shows takes part, so two rows that tie look the same in the graph.
    std::unordered_map<const Node*, std::string> rank;
    for (const Node& n : list.all) {
        auto& key = rank[&n] = n.name + '\n' + (n.tag ? name_of(n.tag) : "") + '\n' + place_of(n) + ':' + std::to_string(n.made.at.column());
        if (n.made.default_for) key += "\ndefault " + name_of(n.made.default_for);
        for (const auto& need : n.needs) key += '\n' + name_of(need);
        for (const Provided& p : n.as) key += '\n' + name_of(p.what.id);
    }
    std::ranges::stable_sort(f.g.nodes, {}, [&](const Node* n) -> const std::string& { return rank[n]; });
    const auto count = f.g.nodes.size();
    f.g.replaced_by.assign(count, nobody);
    f.g.sources.resize(count);
    f.marks.resize(count);
    for (std::size_t i = 0; i < count; ++i)
        for (std::size_t a = 0; a < f.g.nodes[i]->as.size(); ++a) f.by_type[f.g.nodes[i]->as[a].what.id].push_back({i, a});
    f.replace_defaults();
    for (std::size_t i = 0; i < count; ++i)
        if (f.here(i)) f.connect(i);
    for (std::size_t i = 0; i < count; ++i)
        if (f.here(i)) f.visit(i);
    return std::move(f.g);
}

}  // namespace jumper
