// Inside the library only.
#pragma once
#include <jumper/registry.hpp>
#include <string>
#include <vector>

namespace jumper {

struct Provided { detail::type_ref what; void* (*cast)(void*); };
struct Node {
    detail::component made;
    std::vector<detail::type_ref> needs;
    std::vector<Provided> as;  // The component itself comes first
    detail::type_id tag = nullptr;
    std::string name;
};
struct Registry::Nodes { std::vector<Node> all; };

inline constexpr std::size_t nobody = static_cast<std::size_t>(-1);

struct Source { std::size_t node = nobody, as = 0; };  // Who supplies a need, and as which of its types
struct Fault { const char* kind; std::string what; std::vector<std::size_t> at; std::string fix; };

struct Graph {
    std::vector<const Node*> nodes;            // Sorted by name, so the order of registration is gone
    std::vector<std::vector<Source>> sources;  // One for each need of each node
    std::vector<std::size_t> replaced_by;      // nobody, unless a user component replaced this default
    std::vector<Fault> faults;
    std::vector<std::size_t> order;            // Of construction
};

Graph analyse(const Registry::Nodes&);
std::string name_of(detail::type_id);
std::string name_of(const detail::type_ref&);
std::string place_of(const Node&);
std::string as_json(const Graph&);
std::string as_text(const Graph&);

}  // namespace jumper
