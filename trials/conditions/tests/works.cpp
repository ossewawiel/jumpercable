// The cases that need odd starters: circles, rivals, orders between starters, and each kind of condition. The user's side, so C++20.
#include <algorithm>
#include <iostream>
#include <jumper/application.hpp>
#include "parts.hpp"
#if (defined(_MSVC_LANG) ? _MSVC_LANG : __cplusplus) != 202002L
#error "the user's side must build as C++20"
#endif

using jumper::Application, jumper::Listed, jumper::missing, jumper::Parts, jumper::present, jumper::Properties, jumper::property, jumper::Registry, jumper::Starter;
using std::source_location;

namespace {

int failures = 0;
void check(bool good, const std::string& want, const std::string& in, source_location at) {
    if (good) return;
    ++failures;
    std::cerr << "works.cpp:" << at.line() << "\n  want " << want << "\n  in   " << in << "\n";
}
void has(const std::string& text, std::initializer_list<std::string> parts, source_location at = source_location::current()) {
    for (const auto& part : parts) check(text.find(part) != text.npos, part, text, at);
}
void same(const std::string& got, const std::string& want, source_location at = source_location::current()) { check(got == want, want, got, at); }

// Tries every order of the list. All must agree. Gives the used components and the faults.
struct Result { std::string used, faults, json; };
Result all_orders(std::vector<Listed> list, const Properties& properties = {}, source_location at = source_location::current()) {
    std::vector<std::size_t> order(list.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    Result first;
    do {
        std::vector<Listed> now;
        for (auto i : order) now.push_back(list[i]);
        const Application app(now, properties);
        if (first.json.empty()) first = {"", app.faults(), app.conditions()};
        check(app.conditions() == first.json, first.json, app.conditions(), at);
        check(app.faults() == first.faults, first.faults, app.faults(), at);
    } while (std::ranges::next_permutation(order).found);
    if (first.faults.empty()) check(first.json.find("null") == first.json.npos, "no part that is open without a fault", first.json, at);
    const std::string mark = "{\"type\":\"", yes = "\"used\":true";
    for (auto from = first.json.find(mark); from != first.json.npos; from = first.json.find(mark, from + 1)) {
        const auto start = from + mark.size(), end = first.json.find('"', start);
        if (first.json.compare(end + 2, yes.size(), yes) == 0) first.used += (first.used.empty() ? "" : ", ") + first.json.substr(start, end - start);
    }
    return first;
}

struct A {}; struct B {}; struct C {}; struct D {};
void user_store(Registry& app) { app.add<MemoryStore>().as<Store>(); }
void user_sql(Registry& app) { app.add<Pool>(); app.add<SqlStore>(jumper::deps<Pool>{}); }  // Says nothing about Store
void user_a(Registry& app) { app.add<A>(); }

constexpr Starter disk{"disk", [](Parts& it) { it.add_default<Store, FileStore>(); }};
constexpr Starter memory{"memory", [](Parts& it) { it.add_default<Store, MemoryStore>(); }};
constexpr Starter sql{"sql", [](Parts& it) { it.add<Pool>(); it.add_default<Store, SqlStore>(jumper::deps<Pool>{}); }};

void rivals() {  // Two defaults for one type
    const auto two = all_orders({disk, memory});
    same(two.used, "");
    has(two.faults, {"1 fault in", "rivals: FileStore (from disk) and MemoryStore (from memory) can each be the default Store, and nothing says which",
                     "Add your own Store, take a starter out of the list in main, or let one starter say yields_to(\"disk\")"});
    has(all_orders({disk, memory, sql}).faults, {"1 fault in", "FileStore (from disk), MemoryStore (from memory) and SqlStore (from sql) can each"});
    // Two of the three bring the same class. It is still one quarrel, about Store.
    constexpr Starter disk2{"disk2", [](Parts& it) { it.add_default<Store, FileStore>(); }};
    has(all_orders({disk, disk2, memory}).faults, {"1 fault in", "FileStore (from disk), FileStore (from disk2) and MemoryStore (from memory) can each be the default Store"});
    // One pair has settled it. The report asks only for the pairs that are left.
    constexpr Starter disk3{"disk3", [](Parts& it) { it.yields_to("disk"); it.add_default<Store, FileStore>(); }};
    const auto left = all_orders({disk, disk3, memory}).faults;
    has(left, {"1 fault in", "in each of these pairs: FileStore (from disk) or MemoryStore (from memory), FileStore (from disk3) or MemoryStore (from memory)."});
    // Each quarrel about an interface is settled. The class behind both interfaces is not, and that must not pass in silence. The names put the
    // settled ones first in the report.
    struct Both : A, B {}; struct OnlyA : A {}; struct OnlyB : B {};
    constexpr Starter only_a{"a1", [](Parts& it) { it.yields_to("b1"); it.add_default<A, OnlyA>(); }};
    constexpr Starter only_b{"a2", [](Parts& it) { it.yields_to("b2"); it.add_default<B, OnlyB>(); }};
    constexpr Starter both_a{"b1", [](Parts& it) { it.add_default<A, Both>(); }};
    constexpr Starter both_b{"b2", [](Parts& it) { it.add_default<B, Both>(); }};
    has(all_orders({only_a, only_b, both_a, both_b}).faults, {"1 fault in", "Both (from b1) and ", "Both (from b2) can each be the default "});
    // One starter with two of the rivals cannot yield to itself.
    constexpr Starter loose{"loose", [](Parts& it) { it.add_default<Store, FileStore>(); it.add_default<Store, MemoryStore>(); }};
    has(all_orders({loose, sql}).faults, {"1 fault in", "in each of these pairs: FileStore (from loose) or SqlStore (from sql), MemoryStore (from loose) or SqlStore (from sql). A starter cannot",
                                         "give each of these a condition: FileStore (from loose) or MemoryStore (from loose)"});
    // The two that are left yield to loose already, so the advice must name them and not loose.
    constexpr Starter one{"one", [](Parts& it) { it.yields_to("loose"); it.add_default<Store, NetStore>(); }};
    constexpr Starter two_{"two", [](Parts& it) { it.yields_to("loose"); it.add_default<Store, FileStore>(); }};
    has(all_orders({loose, one, two_}).faults, {"1 fault in", "in each of these pairs: NetStore (from one) or FileStore (from two). A starter cannot"});
    // What the report asks for repairs it.
    constexpr Starter last{"memory", [](Parts& it) { it.yields_to("disk"); it.yields_to("disk3"); it.add_default<Store, MemoryStore>(); }};
    same(all_orders({disk, disk3, last}).faults, "");
    same(all_orders({disk, disk3, last}).used, "FileStore");
    const auto mine = all_orders({disk, memory, sql, user_store});  // The user's store ends the quarrel.
    same(mine.faults, "");
    same(mine.used, "Pool, MemoryStore");
    has(mine.json, {R"("because":"MemoryStore (yours) gives Store")"});
    // The same class, but the user did not say that it is a Store. The default still steps aside, as in trial 2.
    has(all_orders({sql, user_sql}).json, {R"("asks":"missing SqlStore","holds":false,"because":"SqlStore (yours) gives SqlStore")"});
}

void order_between_starters() {
    constexpr Starter polite{"polite", [](Parts& it) { it.yields_to("disk"); it.add_default<Store, MemoryStore>(); }};
    constexpr Starter pushy{"pushy", [](Parts& it) { it.wins_over("disk"); it.add_default<Store, MemoryStore>(); }};
    same(all_orders({disk, polite}).used, "FileStore");
    same(all_orders({disk, pushy}).used, "MemoryStore");
    same(all_orders({polite}).used, "MemoryStore");  // disk is not in the program. That is no fault.
    same(all_orders({disk, polite, pushy}).used, "MemoryStore");  // polite yields to disk, and disk to pushy, so polite yields to pushy.
    same(all_orders({disk, polite, pushy}).faults, "");
    // The one that goes first is off, so the next one is used.
    constexpr Starter off{"disk", [](Parts& it) { it.add_default<Store, FileStore>().when(property("disk")); }};
    same(all_orders({off, polite}).used, "MemoryStore");
    same(all_orders({off, polite}, {{"disk", "yes"}}).used, "FileStore");
    // disk did not wait for polite. Its report must still say what is true at the end.
    has(all_orders({off, polite}).json, {R"("asks":"missing Store","holds":false,"because":"MemoryStore (from polite) gives Store")"});
    // asker only asks. It gives no Store itself, so nothing steps aside for it, and it must wait.
    constexpr Starter asker{"disk", [](Parts& it) { it.add<A>().when(missing<Store>()); }};
    same(all_orders({asker, polite}).used, "MemoryStore");
    same(all_orders({asker, polite}).faults, "");
    // Yielding is about defaults only. A starter that always adds its store does not disappear, and then the other default steps aside.
    constexpr Starter always{"always", [](Parts& it) { it.yields_to("disk"); it.add<MemoryStore>().as<Store>(); }};
    same(all_orders({disk, always}).used, "MemoryStore");

    constexpr Starter x{"x", [](Parts& it) { it.yields_to("y"); it.add_default<Store, FileStore>(); }};
    constexpr Starter y{"y", [](Parts& it) { it.yields_to("z"); it.add_default<Store, MemoryStore>(); }};
    constexpr Starter z{"z", [](Parts& it) { it.yields_to("x"); it.add<A>(); }};
    has(all_orders({x, y, z}).faults, {"1 fault in", "circle: these starters all yield to each other: x, y, z", "Remove one yields_to() or wins_over()"});
}

void circles() {
    constexpr Starter a{"a", [](Parts& it) { it.add<A>().when(present<B>()); }};
    constexpr Starter b{"b", [](Parts& it) { it.add<B>().when(present<C>()); }};
    constexpr Starter c{"c", [](Parts& it) { it.add<C>().when(present<A>()); }};
    constexpr Starter waits{"waits", [](Parts& it) { it.add<D>().when(present<A>()); }};
    const auto ring = all_orders({a, b, c, waits});
    has(ring.faults, {"1 fault in", "::A (from a) waits for ", "::B (from b) waits for ", "::C (from c) waits for ", "works.cpp:"});
    has(ring.json, {"\"used\":null", "\"because\":\"not decided\""});
    same(all_orders({a, b, c, waits, user_a}).faults, "");  // The user's own A opens the ring.

    constexpr Starter odd{"odd", [](Parts& it) { it.add<A>().when(missing<B>()); }};
    constexpr Starter even{"even", [](Parts& it) { it.add<B>().when(present<A>()); }};
    has(all_orders({odd, even}).faults, {"1 fault in", "circle: "});
    // A property settles one side, so there is no circle for this configuration.
    constexpr Starter calm{"even", [](Parts& it) { it.add<B>().when(present<A>(), property("b")); }};
    same(all_orders({odd, calm}).faults, "");
    has(all_orders({odd, calm}, {{"b", ""}}).faults, {"1 fault in", "circle: "});

    constexpr Starter on{"on", [](Parts& it) { it.when(jumper::starter("off")).add<A>(); }};
    constexpr Starter off{"off", [](Parts& it) { it.when(jumper::starter("on")).add<B>(); }};
    has(all_orders({on, off}).faults, {"1 fault in", "circle: the starter off waits for the starter on waits for the starter off"});
    // Two circles, one report. A circle and rivals in one report too.
    has(all_orders({on, off, odd, even, disk, memory}).faults, {"3 faults in", "rivals: ", "the starter off waits", "::A (from odd)"});
    // Both starters step aside as a whole. Yielding is for components, so this stays a circle, and it must not be silent.
    constexpr Starter whole1{"whole1", [](Parts& it) { it.when(missing<Store>()); it.add<FileStore>().as<Store>(); it.yields_to("whole2"); }};
    constexpr Starter whole2{"whole2", [](Parts& it) { it.when(missing<Store>()); it.add<MemoryStore>().as<Store>(); }};
    has(all_orders({whole1, whole2}).faults, {"1 fault in", "circle: "});
    same(all_orders({whole1}).used, "FileStore");  // A starter does not count its own components.
}

void properties() {
    constexpr Starter s{"s", [](Parts& it) {
        it.add<A>().when(property("a"));
        it.add<B>().when(property("b").is("Redis"));
        it.add<C>().when(property("c").or_unset());
        it.add<D>().when(property("d").is("on").or_unset());
    }};
    const auto used = [&](const Properties& p) {
        auto text = all_orders({s}, p).used;
        std::erase_if(text, [](char x) { return x < 'A' || x > 'D'; });
        return text;
    };
    same(used({}), "CD");
    same(used({{"a", ""}, {"b", "redis"}, {"c", "false"}, {"d", "off"}}), "AB");  // As in Spring: empty counts as set, and case does not count.
    same(used({{"a", "False"}, {"b", ""}, {"c", "x"}, {"d", "ON"}}), "CD");
}

void starters_ask_about_starters() {
    constexpr Starter one{"one", [](Parts& it) { it.when(property("one")); it.add<A>(); }};
    constexpr Starter two{"two", [](Parts& it) { it.when(jumper::starter("one")); it.add<B>(); }};
    has(all_orders({two}).json, {"the starter one is not in the list in main"});
    has(all_orders({two, one}).json, {"the starter one is not active"});
    has(all_orders({two, one}, {{"one", "1"}}).json, {"the starter one is active"});
    has(all_orders({one, one}).faults, {"1 fault in", "twice: the starter one is in the list twice"});
    constexpr Starter other{"one", [](Parts& it) { it.add<C>(); }};
    has(all_orders({one, other}).faults, {"twice: two starters are called one"});
}

template <class T, class I> void one_line(Registry& app) { app.add<T>().template as<I>(); }
struct Both : A, B {};
struct Taker { template <class X> explicit Taker(X&) {} };
template <class X> void one_need(Registry& app) { app.add<Taker>(jumper::deps<X>{}); }

void rows_from_one_line() {  // Name and place are equal, so only what they give or need tells them apart.
    all_orders({one_line<Both, A>, one_line<Both, B>});
    all_orders({one_need<A>, one_need<B>});
}

void rivals_in_one_starter() {
    constexpr Starter both{"both", [](Parts& it) {
        it.add_default<Store, FileStore>().when(property("store").is("file"));
        it.add_default<Store, MemoryStore>().when(property("store").is("memory").or_unset());
    }};
    same(all_orders({both}).used, "MemoryStore");
    same(all_orders({both}, {{"store", "file"}}).used, "FileStore");
    constexpr Starter loose{"loose", [](Parts& it) { it.add_default<Store, FileStore>(); it.add_default<Store, MemoryStore>(); }};
    has(all_orders({loose}).faults, {"1 fault in", "rivals: ", "Give each of them a condition, so that only one of them can hold"});
}

}  // namespace

int main() {
    rivals();
    order_between_starters();
    circles();
    properties();
    starters_ask_about_starters();
    rivals_in_one_starter();
    rows_from_one_line();
    if (failures == 0) std::cout << "works: passed\n";
    return failures == 0 ? 0 : 1;
}
