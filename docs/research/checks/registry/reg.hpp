// Prototype for a compile-time measurement. Not framework code.
// A registry that erases each component's type. No template knows every component.
#pragma once
#include <algorithm>
#include <cstdio>
#include <functional>
#include <memory>
#include <source_location>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeindex>
#include <unordered_map>
#include <vector>
namespace rg {
template <class T> constexpr std::string_view type_name() {
#if defined(__clang__) || defined(__GNUC__)
    std::string_view s = __PRETTY_FUNCTION__;
    auto b = s.find("T = ") + 4;
    return s.substr(b, s.find_first_of(";]", b) - b);
#else
    std::string_view s = __FUNCSIG__;
    auto b = s.find("type_name<") + 10;
    return s.substr(b, s.rfind(">(") - b);
#endif
}
struct key { std::type_index id; std::string_view name; };
template <class T> key key_of() { return {typeid(T), type_name<T>()}; }
template <class... D> struct deps {};
struct node {
    key self;
    std::vector<key> provides, needs;
    std::source_location at;
    bool fallback = false;                       // a starter's default: loses to a user component
    void* (*make)(void* const*) = nullptr;
    void (*destroy)(void*) = nullptr;
    void* object = nullptr;
};
class registry {
    std::vector<node> nodes_;
    std::vector<std::size_t> order_;
    template <class C, class... D, std::size_t... I>
    static void* make(void* const* a, std::index_sequence<I...>) { (void)a; return new C(*static_cast<D*>(a[I])...); }
public:
    template <class C, class... D>
    registry& add(deps<D...> = {}, bool fallback = false, std::source_location at = std::source_location::current()) {
        static_assert(std::is_constructible_v<C, D&...>, "the listed dependencies do not match a constructor of this component");
        nodes_.push_back({key_of<C>(), {key_of<C>()}, {key_of<D>()...}, at, fallback,
            [](void* const* a) { return make<C, D...>(a, std::index_sequence_for<D...>{}); },
            [](void* p) { delete static_cast<C*>(p); }});
        return *this;
    }
    // Returns every fault in one pass.
    std::vector<std::string> check() {
        std::vector<std::string> out;
        std::unordered_map<std::type_index, std::vector<std::size_t>> by;
        for (std::size_t i = 0; i < nodes_.size(); ++i) for (auto& p : nodes_[i].provides) by[p.id].push_back(i);
        for (auto& [id, v] : by) {
            bool user = std::ranges::any_of(v, [&](auto i) { return !nodes_[i].fallback; });
            if (user) std::erase_if(v, [&](auto i) { return nodes_[i].fallback; });
        }
        auto where = [](node const& n) { std::string f = n.at.file_name(); return f + ":" + std::to_string(n.at.line()); };
        std::vector<std::vector<std::size_t>> edges(nodes_.size());
        for (std::size_t i = 0; i < nodes_.size(); ++i) for (auto& d : nodes_[i].needs) {
            auto it = by.find(d.id);
            if (it == by.end()) out.push_back("missing: " + std::string(nodes_[i].self.name) + " needs " + std::string(d.name) + " (" + where(nodes_[i]) + ")");
            else if (it->second.size() > 1) {
                std::string s = "ambiguous: " + std::string(nodes_[i].self.name) + " needs " + std::string(d.name) + ", candidates";
                for (auto c : it->second) s += " " + where(nodes_[c]);
                out.push_back(s);
            } else edges[i].push_back(it->second[0]);
        }
        std::vector<int> st(nodes_.size()); std::vector<std::size_t> path; order_.clear();
        std::function<void(std::size_t)> go = [&](std::size_t i) {
            if (st[i] == 2) return;
            if (st[i] == 1) { std::string s = "cycle:"; for (auto p = std::ranges::find(path, i); p != path.end(); ++p) s += " " + std::string(nodes_[*p].self.name) + " ->"; out.push_back(s + " " + std::string(nodes_[i].self.name)); return; }
            st[i] = 1; path.push_back(i); for (auto e : edges[i]) go(e); path.pop_back(); st[i] = 2; order_.push_back(i);
        };
        for (std::size_t i = 0; i < nodes_.size(); ++i) {
            auto& v = by[nodes_[i].self.id];
            if (std::ranges::find(v, i) != v.end()) go(i);
        }
        return out;
    }
    void build() {
        std::unordered_map<std::type_index, void*> have;
        for (auto i : order_) { std::vector<void*> a; for (auto& d : nodes_[i].needs) a.push_back(have.at(d.id));
            nodes_[i].object = nodes_[i].make(a.data()); for (auto& p : nodes_[i].provides) have[p.id] = nodes_[i].object; }
    }
    template <class T> T& get() { for (auto i : order_) for (auto& p : nodes_[i].provides) if (p.id == typeid(T)) return *static_cast<T*>(nodes_[i].object); std::abort(); }
    ~registry() { for (auto it = order_.rbegin(); it != order_.rend(); ++it) if (nodes_[*it].object) nodes_[*it].destroy(nodes_[*it].object); }
};
}
