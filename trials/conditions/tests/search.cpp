// Random programs, judged by a second solver that shares no code with src/decide.cpp. It tries every on/off mix and keeps the mixes in which
// each part is on exactly when all its conditions hold. The decision must be one of those, and the only one when no starter yields.
#include <algorithm>
#include <iostream>
#include <random>
#include <string>
#include "../src/decide.hpp"

using jumper::Answer, jumper::Parts, jumper::Registry;

namespace {

template <int> struct T {};
template <int> struct Row : T<0>, T<1>, T<2> {};  // Row<0> is the class that several starters can bring.
constexpr int types = 3, starters = 3, per_starter = 2, parts = starters * (per_starter + 1);  // Bits: a starter, then its rows

struct Ask { int kind = 0, what = 0; };  // 0 property, 1 present, 2 missing, 3 starter
struct Piece { bool here = false; int gives = 0; bool is_default = false, shared = false; std::vector<Ask> asks; };
struct Model {
    Piece pieces[parts];
    bool yields[starters][starters] = {};
    int user_gives = -1;
    bool property[2] = {};
} model;

const char* const names[] = {"s0", "s1", "s2"};
const char* const keys[] = {"p0", "p1"};

jumper::Condition condition(Ask a) {
    if (a.kind == 0) return jumper::property(keys[a.what % 2]);
    if (a.kind == 3) return jumper::starter(names[a.what]);
    const jumper::Condition present[] = {jumper::present<T<0>>(), jumper::present<T<1>>(), jumper::present<T<2>>()};
    const jumper::Condition missing[] = {jumper::missing<T<0>>(), jumper::missing<T<1>>(), jumper::missing<T<2>>()};
    return a.kind == 1 ? present[a.what] : missing[a.what];
}
template <int I, class Class> void row_of(Parts& it) {
    const Piece& p = model.pieces[I];
    auto part = [&] {
        if (!p.is_default) return it.add<Class>();
        if (p.gives == 0) return it.add_default<T<0>, Class>();
        if (p.gives == 1) return it.add_default<T<1>, Class>();
        return it.add_default<T<2>, Class>();
    }();
    if (p.gives == 0) part.template as<T<0>>();
    if (p.gives == 1) part.template as<T<1>>();
    if (p.gives == 2) part.template as<T<2>>();
    for (Ask a : p.asks) part.when(condition(a));
}
template <int I> void row(Parts& it) {
    if (!model.pieces[I].here) return;
    if (model.pieces[I].shared) row_of<I, Row<0>>(it);
    else row_of<I, Row<I>>(it);
}
template <int S> void describe(Parts& it) {
    for (Ask a : model.pieces[S * 3].asks) it.when(condition(a));
    for (int to = 0; to < S; ++to) if (model.yields[S][to]) it.yields_to(names[to]);
    row<S * 3 + 1>(it);
    row<S * 3 + 2>(it);
}
void user(Registry& app) {
    if (model.user_gives == 0) app.add<T<0>>();
    if (model.user_gives == 1) app.add<T<1>>();
    if (model.user_gives == 2) app.add<T<2>>();
}

// --- The second solver ---
bool given(unsigned on, int type, int asker) {
    if (model.user_gives == type) return true;
    for (int p = 0; p < parts; ++p) {
        if (p % 3 == 0 || p == asker || !(on >> p & 1) || model.pieces[p].gives != type) continue;
        if (asker % 3 == 0 && p / 3 == asker / 3) continue;  // A starter does not count its own.
        return true;
    }
    return false;
}
bool class_given(unsigned on, int asker) {
    if (!model.pieces[asker].shared) return false;
    for (int p = 0; p < parts; ++p) if (p != asker && (on >> p & 1) && model.pieces[p].shared) return true;
    return false;
}
bool wants(unsigned on, int p) {
    const Piece& piece = model.pieces[p];
    if (!piece.here || (p % 3 != 0 && !(on >> (p / 3 * 3) & 1))) return false;
    if (piece.is_default && (given(on, piece.gives, p) || class_given(on, p))) return false;
    for (Ask a : piece.asks) {
        const bool holds = a.kind == 0 ? model.property[a.what % 2] : a.kind == 3 ? (on >> (a.what * 3) & 1) != 0 : given(on, a.what, p) == (a.kind == 1);
        if (!holds) return false;
    }
    return true;
}
bool stable(unsigned on) {
    for (int p = 0; p < parts; ++p)
        if (wants(on, p) != ((on >> p & 1) != 0)) return false;
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    const unsigned rounds = argc > 1 ? static_cast<unsigned>(std::stoul(argv[1])) : 2000;
    const unsigned seed = argc > 2 ? static_cast<unsigned>(std::stoul(argv[2])) : 1;
    std::mt19937 random(seed);
    const auto pick = [&](int n) { return static_cast<int>(random() % static_cast<unsigned>(n)); };
    unsigned decided = 0, undecided = 0, by_yielding = 0;
    for (unsigned round = 0; round < rounds; ++round) {
        model = {};
        for (int p = 0; p < parts; ++p) {
            Piece& piece = model.pieces[p];
            piece.here = p % 3 == 0 || pick(4) != 0;
            piece.gives = pick(types);
            piece.is_default = p % 3 != 0 && pick(2) == 0;
            piece.shared = p % 3 == 1 && pick(2) == 0;
            for (int n = p % 3 == 0 ? pick(5) / 3 : pick(3); n > 0; --n) piece.asks.push_back({pick(4), pick(3)});
        }
        const bool yielding = pick(2) == 0;
        if (yielding) for (int s = 0; s < starters; ++s) for (int to = 0; to < s; ++to) model.yields[s][to] = pick(2) == 0;
        if (pick(3) == 0) model.user_gives = pick(types);
        for (bool& p : model.property) p = pick(2) == 0;

        jumper::Properties properties;
        for (int k = 0; k < 2; ++k) if (model.property[k]) properties[keys[k]] = "x";
        std::vector<jumper::Listed> list{jumper::Starter{names[0], describe<0>}, jumper::Starter{names[1], describe<1>}, jumper::Starter{names[2], describe<2>}, user};
        const jumper::Application app(list, properties);
        const auto fail = [&](const char* why) {
            std::cerr << "seed " << seed << ", round " << round << ": " << why << "\n" << app.conditions() << app.faults();
            return 1;
        };
        for (int swap = 0; swap < 3; ++swap) {
            std::shuffle(list.begin(), list.end(), random);
            if (jumper::Application(list, properties).conditions() != app.conditions()) return fail("another order gives another result");
        }

        const jumper::Decision& d = app.decision();
        unsigned on = 0;
        bool open = false;
        for (std::size_t u = 0; u < d.units.size(); ++u) {
            const auto& unit = d.units[u];
            if (!unit.is_starter && unit.starter == jumper::nobody) continue;
            const int first = ((unit.is_starter ? unit : d.units[unit.starter]).name[1] - '0') * 3;
            const int bit = unit.is_starter ? first : first + std::max(1, (unit.name[unit.name.find("Row<") + 4] - '0') % 3);  // Row<0> is always a first row.
            if (d.answers[u] == Answer::open) open = true;
            if (d.answers[u] == Answer::yes) on |= 1u << bit;
            // What the report says must be true at the end: used exactly when every reason holds.
            bool all = unit.starter == jumper::nobody || d.answers[unit.starter] == Answer::yes;
            for (const auto& r : d.reasons[u]) all = all && r.holds == Answer::yes;
            if (d.answers[u] == Answer::yes && !all) return fail("a used part has a reason that does not hold");
            if (d.answers[u] == Answer::no && all) return fail("an unused part has only reasons that hold");
        }
        const bool circle = std::ranges::any_of(d.faults, [](const auto& f) { return std::string_view(f.kind) == "circle" || std::string_view(f.kind) == "rivals"; });
        if (open != circle) return fail("something is open without a fault, or the other way round");
        if (open) { ++undecided; continue; }
        ++decided;
        if (!stable(on)) return fail("the second solver does not accept this result");
        int others = 0;
        for (unsigned mix = 0; mix < 1u << parts; ++mix) others += mix != on && stable(mix);
        if (others > 0 && !yielding) return fail("there is another result, and nothing chose between them");
        by_yielding += others > 0;
    }
    std::cout << "search " << seed << ": passed. " << decided << " decided, " << by_yielding << " of them only by yielding, " << undecided << " circles\n";
    return decided > rounds / 10 && undecided > rounds / 100 && by_yielding > rounds / 1000 ? 0 : 1;  // Else the search proves nothing.
}
