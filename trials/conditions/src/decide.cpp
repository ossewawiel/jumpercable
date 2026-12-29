// Pass two: decides about every starter and every component of a starter.
//
// Each answer starts as open, and it becomes yes or no only when nothing that is still open can change it. An answer never changes again. So
// the order of the work cannot change the result, and what stays open at the end is a circle.
#include "decide.hpp"
#include <algorithm>
#include <cctype>
#include <deque>
#include <functional>
#include <iterator>
#include <set>
#include <unordered_map>

namespace jumper {
namespace {

using Asks = Condition::Asks;

bool same_text(std::string_view a, std::string_view b) {  // Upper and lower case count as equal, as in Spring.
    return std::ranges::equal(a, b, {}, [](unsigned char c) { return std::tolower(c); }, [](unsigned char c) { return std::tolower(c); });
}
Answer flip(Answer a) { return a == Answer::open ? a : a == Answer::yes ? Answer::no : Answer::yes; }

struct Decider {
    Decision d;
    std::unordered_map<detail::type_id, std::vector<std::size_t>> givers;
    std::set<std::pair<std::size_t, std::size_t>> yields;  // {the starter that steps aside, the starter that goes first}

    bool gives(std::size_t u, detail::type_id type) const { return std::ranges::contains(d.units[u].gives, type); }
    bool steps_aside(std::size_t u, detail::type_id type) const {  // u gives the type, and only when no other component does
        return gives(u, type) && std::ranges::any_of(d.units[u].conditions, [&](const Asked& a) { return a.asks == Asks::missing && a.type == type; });
    }
    std::size_t find_starter(std::string_view name) const {
        const auto it = std::ranges::find_if(d.units, [&](const Unit& u) { return u.is_starter && u.name == name; });
        return it == d.units.end() ? nobody : static_cast<std::size_t>(it - d.units.begin());
    }

    // Who can answer this question for u. A component does not count itself, and a starter does not count its own components.
    std::vector<std::size_t> witnesses(std::size_t u, const Asked& a) const {
        std::vector<std::size_t> found;
        if (a.asks == Asks::starter) {
            if (const auto s = find_starter(a.text); s != nobody) found.push_back(s);
        } else if (a.asks != Asks::property) {
            if (const auto it = givers.find(a.type); it != givers.end())
                std::ranges::copy_if(it->second, std::back_inserter(found), [&](std::size_t g) {
                    return g != u && !(d.units[u].is_starter && d.units[g].starter == u);
                });
        }
        return found;
    }
    // Two defaults for one type wait for each other. If g's starter yields to u's, then u need not wait for g: when u is used, g steps aside.
    bool need_not_wait(std::size_t u, const Asked& a, std::size_t g) const {
        return a.asks == Asks::missing && steps_aside(u, a.type) && steps_aside(g, a.type)
            && d.units[g].starter != nobody && yields.contains({d.units[g].starter, d.units[u].starter});
    }

    Answer ask_property(const Asked& a) const {
        const auto it = d.properties.find(a.text);
        if (it == d.properties.end()) return a.unset_too ? Answer::yes : Answer::no;
        return (a.any_value ? !same_text(it->second, "false") : same_text(it->second, a.value)) ? Answer::yes : Answer::no;
    }
    Answer ask(std::size_t u, const Asked& a, bool last_look = false) const {
        if (a.asks == Asks::property) return ask_property(a);
        Answer any = Answer::no;
        for (auto w : witnesses(u, a)) {
            if (!last_look && need_not_wait(u, a, w)) continue;
            if (d.answers[w] == Answer::yes) { any = Answer::yes; break; }
            if (d.answers[w] == Answer::open) any = Answer::open;
        }
        return a.asks == Asks::missing ? flip(any) : any;
    }
    Answer answer(std::size_t u) const {
        const Unit& unit = d.units[u];
        Answer all = unit.starter == nobody ? Answer::yes : d.answers[unit.starter];
        for (const Asked& a : unit.conditions) {
            if (all == Answer::no) break;
            const auto now = ask(u, a);
            if (now != Answer::yes) all = now == Answer::no ? now : Answer::open;
        }
        return all;
    }
    void settle() {
        d.answers.assign(d.units.size(), Answer::open);
        for (bool moved = true; moved;) {
            moved = false;
            for (std::size_t u = 0; u < d.units.size(); ++u)
                if (d.answers[u] == Answer::open && (d.answers[u] = answer(u)) != Answer::open) moved = true;
        }
    }

    // --- Faults ---

    void same_name_twice() {
        for (std::size_t u = 1; u < d.units.size() && d.units[u].is_starter; ++u) {
            if (d.units[u].name != d.units[u - 1].name) continue;
            const bool same = d.units[u].describe == d.units[u - 1].describe;
            d.faults.push_back({"twice", same ? "the starter " + d.units[u].name + " is in the list twice" : "two starters are called " + d.units[u].name, {u - 1, u},
                                same ? "Remove one from the list in main" : "Remove one from the list in main, or give it another name"});
        }
    }
    void order_of_starters() {
        for (const Order& o : d.orders) {
            const auto first = find_starter(o.first), second = find_starter(o.second);
            if (first != nobody && second != nobody) yields.insert({second, first});
        }
        for (bool more = true; more;) {  // Yielding goes on: files yields to storage, and storage to cloud, so files yields to cloud.
            more = false;
            const auto now = yields;
            for (const auto& [a, b] : now)
                for (auto it = now.lower_bound({b, 0}); it != now.end() && it->first == b; ++it) more |= yields.insert({a, it->second}).second;
        }
        std::set<std::size_t> told;
        for (std::size_t u = 0; u < d.units.size(); ++u) {
            if (!yields.contains({u, u}) || told.contains(u)) continue;
            Fault f{"circle", "these starters all yield to each other: ", {}, "Remove one yields_to() or wins_over()"};
            for (std::size_t v = 0; v < d.units.size(); ++v)
                if (yields.contains({u, v}) && yields.contains({v, u})) {
                    f.what += (f.at.empty() ? "" : ", ") + d.units[v].name;
                    f.at.push_back(v);
                    told.insert(v);
                }
            d.faults.push_back(std::move(f));
        }
    }

    // Several defaults for one type could be used, and nothing says which. The type with the most rivals comes first: three starters that quarrel
    // about Store are one fault, also when two of them bring the same class.
    void rival_defaults(std::set<std::size_t>& told) {
        std::vector<std::pair<detail::type_id, std::vector<std::size_t>>> quarrels;
        for (std::size_t u = 0; u < d.units.size(); ++u)
            for (auto type : d.units[u].gives) {
                std::vector<std::size_t> rivals;
                std::ranges::copy_if(givers[type], std::back_inserter(rivals), [&](std::size_t g) {
                    return d.answers[g] == Answer::open && steps_aside(g, type) && only_waits_for_rivals(g);
                });
                if (rivals.size() > 1 && rivals.front() == u) quarrels.emplace_back(type, rivals);
            }
        std::ranges::stable_sort(quarrels, std::greater{}, [](const auto& q) { return q.second.size(); });
        for (const auto& [type, rivals] : quarrels) {
            if (std::ranges::all_of(rivals, [&](auto r) { return told.contains(r); })) continue;
            const auto home = [&](std::size_t r) { return d.units[r].starter; };
            std::vector<std::size_t> at;
            std::string pairs, own;
            std::size_t count = 0, own_count = 0;
            for (auto r : rivals)
                for (auto other : rivals) {
                    if (other <= r || yields.contains({home(r), home(other)}) || yields.contains({home(other), home(r)})) continue;
                    auto& text = home(r) == home(other) ? own : pairs;
                    text += ((home(r) == home(other) ? own_count : count)++ == 0 ? "" : ", ") + label_of(d, r) + " or " + label_of(d, other);
                    for (auto x : {r, other})
                        if (!std::ranges::contains(at, x)) at.push_back(x);
                }
            if (at.empty()) continue;  // This quarrel is settled. They are still open because of another quarrel or a ring, and that has its own fault.
            told.insert(at.begin(), at.end());
            std::ranges::sort(at);
            const std::string name = name_of(type);
            Fault f{"rivals", "", at, "Add your own " + name + ", take a starter out of the list in main, or let "};
            for (auto r : at) f.what += (f.what.empty() ? "" : r == at.back() ? " and " : ", ") + label_of(d, r);
            f.what += " can each be the default " + name + ", and nothing says which";
            f.fix += count == 1 && own_count == 0 ? "one starter say yields_to(\"" + d.units[home(at[0])].name + "\")" : "yields_to() say who goes first in each of these pairs: " + pairs;
            if (count == 0) f.fix = "Give each of them a condition, so that only one of them can hold";
            else if (own_count > 0) f.fix += ". A starter cannot yield to itself, so also give each of these a condition: " + own;
            d.faults.push_back(std::move(f));
        }
    }
    bool only_waits_for_rivals(std::size_t u) const {
        if (d.units[u].starter == nobody || d.answers[d.units[u].starter] != Answer::yes) return false;
        return std::ranges::all_of(d.units[u].conditions, [&](const Asked& a) {
            return ask(u, a) == Answer::yes || (a.asks == Asks::missing && std::ranges::all_of(witnesses(u, a), [&](std::size_t w) {
                return d.answers[w] == Answer::no || steps_aside(w, a.type);
            }));
        });
    }
    // The shortest way from u back to u, for each u that no fault has named yet.
    void circles(std::set<std::size_t>& told) {
        for (std::size_t u = 0; u < d.units.size(); ++u) {
            if (d.answers[u] != Answer::open || told.contains(u)) continue;
            std::vector<std::size_t> from(d.units.size(), nobody);
            std::deque<std::size_t> next{u};
            while (!next.empty() && from[u] == nobody) {
                const auto now = next.front();
                next.pop_front();
                for (auto w : waits_for(now))
                    if (from[w] == nobody) from[w] = now, next.push_back(w);
            }
            if (from[u] == nobody) continue;  // It only waits for a circle, and that has its own fault.
            Fault f{"circle", "", {}, "Take one of these conditions out, or let it ask for a property"};
            for (auto v = from[u]; v != u; v = from[v]) f.at.push_back(v);
            f.at.push_back(u);
            std::ranges::reverse(f.at);
            for (auto v : f.at) f.what += label_of(d, v) + " waits for ";
            f.what += label_of(d, u);
            told.insert(f.at.begin(), f.at.end());
            d.faults.push_back(std::move(f));
        }
    }
    std::vector<std::size_t> waits_for(std::size_t u) const {
        std::vector<std::size_t> open;
        const auto look = [&](std::size_t w) { if (d.answers[w] == Answer::open) open.push_back(w); };
        if (d.units[u].starter != nobody) look(d.units[u].starter);
        for (const Asked& a : d.units[u].conditions)
            for (auto w : witnesses(u, a))
                if (!need_not_wait(u, a, w)) look(w);
        return open;
    }

    // A used component needs a type that nothing gives. If a starter could have given it, say why it did not.
    void missing_needs() {
        for (std::size_t u = 0; u < d.units.size(); ++u) {
            if (d.answers[u] != Answer::yes) continue;
            for (auto need : d.units[u].needs) {
                const auto& all = givers[need];
                if (std::ranges::any_of(all, [&](std::size_t g) { return d.answers[g] != Answer::no; })) continue;
                Fault f{"missing", label_of(d, u) + " needs " + name_of(need) + ", and nothing gives it", {u}, "Add " + name_of(need) + ", or a starter that gives it"};
                for (auto g : all) {
                    f.what += ". " + label_of(d, g) + " could, but " + why_not(g);
                    f.at.push_back(g);
                    f.fix = "Change that, or add your own " + name_of(need);
                }
                d.faults.push_back(std::move(f));
            }
        }
    }
    std::string why_not(std::size_t u) const {
        for (auto v : {d.units[u].starter, u})
            for (const Reason& r : d.reasons[v])
                if (r.holds == Answer::no) return r.because;
        return "its starter is not active";
    }

    // --- Reasons, checked against the final answers ---

    Reason reason(std::size_t u, const Asked& a) const {
        const auto holds = ask(u, a, true);
        if (a.asks == Asks::property) {  // Never the value: it can be a secret.
            const auto it = d.properties.find(a.text);
            if (it == d.properties.end()) return {holds, a.text + " is not set"};
            if (a.any_value) return {holds, a.text + (holds == Answer::yes ? " is set" : " is false")};
            return {holds, a.text + (holds == Answer::yes ? " is " : " is set, but not to ") + a.value};
        }
        if (a.asks == Asks::starter) {
            if (find_starter(a.text) == nobody) return {holds, "the starter " + a.text + " is not in the list in main"};
            return {holds, "the starter " + a.text + (holds == Answer::yes ? " is active" : holds == Answer::no ? " is not active" : " is not decided")};
        }
        std::string who;
        for (auto w : witnesses(u, a))
            if (d.answers[w] == Answer::yes) who += (who.empty() ? "" : " and ") + label_of(d, w);
        if (!who.empty()) return {holds, who + " gives " + name_of(a.type)};
        return {holds, holds == Answer::open ? "not decided" : (d.units[u].is_starter ? "nothing outside this starter gives " : "nothing else gives ") + name_of(a.type)};
    }
};

std::string sort_key(const detail::List& list, const Unit& u) {
    std::string key = u.is_starter ? "0" : u.starter == nobody ? "2" : "1" + list.units[u.starter].name;
    key += '\n' + u.name + '\n' + place_of(u) + ':' + std::to_string(u.at.column());
    for (auto t : u.gives) key += '\n' + name_of(t);
    for (auto t : u.needs) key += "\nneeds " + name_of(t);
    return key;
}

}  // namespace

Decision decide(detail::List list, Properties properties) {
    std::vector<std::pair<std::string, std::size_t>> sorted;
    for (std::size_t i = 0; i < list.units.size(); ++i) sorted.emplace_back(sort_key(list, list.units[i]), i);
    std::ranges::stable_sort(sorted, {}, &std::pair<std::string, std::size_t>::first);
    std::vector<std::size_t> now_at(list.units.size());
    for (std::size_t i = 0; i < sorted.size(); ++i) now_at[sorted[i].second] = i;

    Decider it;
    for (const auto& [key, old] : sorted) {
        it.d.units.push_back(std::move(list.units[old]));
        if (auto& s = it.d.units.back().starter; s != nobody) s = now_at[s];
    }
    it.d.orders = std::move(list.orders);
    std::ranges::sort(it.d.orders, {}, [](const Order& o) { return std::pair(o.first, o.second); });
    it.d.properties = std::move(properties);
    for (std::size_t u = 0; u < it.d.units.size(); ++u)
        for (auto t : it.d.units[u].gives) it.givers[t].push_back(u);

    it.same_name_twice();
    it.order_of_starters();
    it.settle();
    for (std::size_t u = 0; u < it.d.units.size(); ++u) {
        auto& reasons = it.d.reasons.emplace_back();
        for (const Asked& a : it.d.units[u].conditions) reasons.push_back(it.reason(u, a));
    }
    if (it.d.faults.empty() || it.d.faults[0].kind != std::string_view("twice")) {  // A starter that is there twice is its own rival.
        std::set<std::size_t> told;
        it.rival_defaults(told);
        it.circles(told);
    }
    it.missing_needs();
    return std::move(it.d);
}

}  // namespace jumper
