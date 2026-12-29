// The contracts CTR-01 to CTR-08 and CTR-10. The user's side, so C++20.
#include <algorithm>
#include <iostream>
#include <jumper/application.hpp>
#include <source_location>
#include "modules.hpp"
#include "shop.hpp"
#if (defined(_MSVC_LANG) ? _MSVC_LANG : __cplusplus) != 202002L
#error "the user's side must build as C++20"
#endif

using jumper::Application, jumper::deps, jumper::Registry, jumper::tagged;
using std::source_location;

namespace {

int failures = 0;
void same(const std::string& got, const std::string& want, source_location at = source_location::current()) {
    if (got == want) return;
    ++failures;
    std::cerr << "works.cpp:" << at.line() << "\n  got  " << got << "\n  want " << want << "\n";
}
void has(const std::string& text, std::initializer_list<std::string> parts, source_location at = source_location::current()) {
    for (const auto& part : parts) {
        if (text.find(part) != text.npos) continue;
        ++failures;
        std::cerr << "works.cpp:" << at.line() << "\n  want " << part << "\n  in   " << text << "\n";
    }
}
void lacks(const std::string& text, const std::string& part, source_location at = source_location::current()) {
    if (text.find(part) == text.npos) return;
    ++failures;
    std::cerr << "works.cpp:" << at.line() << "\n  must not hold " << part << "\n  in   " << text << "\n";
}
std::string here(unsigned line, const char* name) { return "works.cpp:" + std::to_string(line) + "  " + name + "\n"; }
std::string events() {
    std::string all;
    for (const auto& e : shop::events) all += (all.empty() ? "" : ", ") + e;
    shop::events.clear();
    return all;
}
std::string life(std::initializer_list<jumper::Module> modules) {
    {
        Application app(modules);
        app.start();
        shop::events.push_back("running");
    }
    return events();
}

struct A; struct B; struct C;
struct A { explicit A(B&) {} };
struct B { explicit B(C&) {} };
struct C { explicit C(A&) {} };
struct Self { explicit Self(Self&) {} };
struct Archive {};
struct Live {};
struct Tool {};
struct Number { explicit Number(shop::Clock&) { throw 7; } };
struct Wants { explicit Wants(shop::Store&) {} };
struct Badge : shop::Named {};
struct Gadget : shop::Named {};
struct GadgetUser { explicit GadgetUser(Gadget&) {} };
struct Greeter { explicit Greeter(shop::Named&) {} };
struct Any { template <class T> explicit Any(T&) {} };

constexpr unsigned base = __LINE__;
void memory(Registry& app) { app.add<shop::MemoryStore>().as<shop::Store>(); }
void second_sql(Registry& app) { app.add<shop::SqlStore>(deps<shop::Clock>{}).as<shop::Store>(); }
void memory_alone(Registry& app) { app.add<shop::SqlStore>(deps<shop::Clock>{}); }
void circle(Registry& app) { app.add<A>(deps<B>{}); app.add<C>(deps<A>{}); app.add<B>(deps<C>{}); }
void broken(Registry& app) { app.add<shop::Broken>(deps<shop::Orders>{}); }
void throws_a_number(Registry& app) { app.add<Number>(deps<shop::Clock>{}); }
void archive_default(Registry& app) { app.add_default<shop::Store, shop::MemoryStore>().tag<Archive>(); }
void needs_archive(Registry& app) { app.add<Wants>(deps<tagged<Archive, shop::Store>>{}); }
void other_named(Registry& app) { app.add<Badge>().as<shop::Named>().as<shop::Named>(); }
const auto one_place = source_location::current();
void own_here(Registry& app) { app.add<Tool>({}, one_place); }
void default_here(Registry& app) { app.add_default<Tool>({}, one_place); }
void gadget_default(Registry& app) { app.add_default<Gadget>().as<shop::Named>(); }
void needs_gadget(Registry& app) { app.add<GadgetUser>(deps<Gadget>{}); }
void needs_named(Registry& app) { app.add<Greeter>(deps<shop::Named>{}); }
template <class D> void one_line(Registry& app) { app.add<Any>(deps<D>{}); }
template <class T> void one_tag(Registry& app) { app.add<Tool>().tag<T>(); }
void tool_default(Registry& app) { app.add_default<Tool>(); }
void tool(Registry& app) { app.add<Tool>(); }
void archive(Registry& app) { app.add<shop::MemoryStore>().as<shop::Store>().tag<Archive>(); }
void copier(Registry& app) { app.add<shop::Copier>(deps<tagged<Archive, shop::Store>, tagged<Live, shop::Store>>{}); }
void live(Registry& app) { app.add<shop::SqlStore>(deps<shop::Clock>{}).as<shop::Store>().tag<Live>(); }

void order_of_registration_does_not_matter() {  // CTR-01
    std::vector<jumper::Module> modules{clock, store, orders, mail, letters};
    std::ranges::sort(modules, std::less<>{});
    std::string graph, lived;
    int tried = 0;
    do {
        Application app({modules[0], modules[1], modules[2], modules[3], modules[4]});
        const auto now = app.graph();
        app.start();
        app.stop();
        const auto then = events();
        if (tried++ == 0) graph = now, lived = then;
        same(now, graph);
        same(then, lived);
    } while (std::ranges::next_permutation(modules, std::less<>{}).found);
    same(std::to_string(tried), "120");
    // One line in a template registers both, so only the needs tell them apart.
    same(Application({one_line<A>, one_line<B>, circle}).graph(), Application({circle, one_line<B>, one_line<A>}).graph());
    same(Application({own_here, default_here}).graph(), Application({default_here, own_here}).graph());
    same(Application({one_tag<Live>, one_tag<Archive>}).graph(), Application({one_tag<Archive>, one_tag<Live>}).graph());
    same(Application({circle, orders, broken}).graph(), Application({broken, orders, circle}).graph());  // Also with faults
}

void missing() {  // CTR-02
    const auto known = Application({letters}).faults();
    has(known, {"1 fault in", "missing: Letters needs Mailer, and no component provides it", "module_orders.cpp:5  Letters", "The starter starters::mail provides it"});
    const auto unknown = Application({clock, orders}).faults();
    has(unknown, {"missing: shop::Orders needs shop::Store, and no component provides it", "module_orders.cpp:4  shop::Orders", "add .as<shop::Store>() to the component"});
    // The user replaced the default, but forgot to say that the new one is a Store.
    const auto forgot = Application({clock, store, orders, memory_alone}).faults();
    has(forgot, {"1 fault in", "shop::Orders needs shop::Store", "module_store.cpp:5  shop::SqlStore", here(base + 3, "shop::SqlStore"), "If shop::SqlStore is a shop::Store too, add .as<shop::Store>() to it"});
    const auto untagged = Application({memory, clock, live, copier}).faults();
    has(untagged, {"shop::Copier needs tagged<(anonymous namespace)::Archive, shop::Store>", "Add .tag<(anonymous namespace)::Archive>()"});
    // The replaced default had the tag, and the component that replaced it has not.
    const auto lost = Application({clock, live, archive_default, needs_archive}).faults();
    has(lost, {"1 fault in", "needs tagged<(anonymous namespace)::Archive, shop::Store>", "Add .tag<(anonymous namespace)::Archive>()"});
}

void ambiguous() {  // CTR-03
    const auto text = Application({clock, orders, memory, second_sql}).faults();
    has(text, {"1 fault in", "ambiguous: shop::Orders needs shop::Store, and 2 components provide it", "module_orders.cpp:4  shop::Orders",
               here(base + 1, "shop::MemoryStore"), here(base + 2, "shop::SqlStore")});
    same(Application({clock, memory, second_sql}).faults(), "");  // Nobody asks, so nothing is ambiguous.
}

void cycle() {  // CTR-04
    const auto text = Application({circle}).faults();
    has(text, {"1 fault in", "::A -> ", "::B -> ", "::C -> ", here(base + 4, "(anonymous namespace)::A"), here(base + 4, "(anonymous namespace)::C")});
    const auto path = text.substr(text.find("cycle: "));
    same(path.substr(0, path.find('\n')), "cycle: (anonymous namespace)::A -> (anonymous namespace)::B -> (anonymous namespace)::C -> (anonymous namespace)::A");
    has(Application({[](Registry& app) { app.add<Self>(deps<Self>{}); }}).faults(), {"::Self -> (anonymous namespace)::Self\n"});
}

void every_fault_in_one_run() {  // CTR-05
    Application app({circle, letters, orders, memory, second_sql});  // No clock, no mail, two stores, one circle
    const auto text = app.faults();
    has(text, {"5 faults in", "cycle: ", "Letters needs Mailer", "shop::Orders needs shop::Clock", "shop::SqlStore needs shop::Clock", "2 components provide it"});
    std::string thrown;
    try { app.start(); } catch (const jumper::StartError& e) { thrown = e.what(); }
    same(thrown, text);
    same(events(), "");  // Nothing was built.
}

void life_and_death() {  // CTR-06, CTR-07
    same(life({orders, store, clock}), "+Clock, +SqlStore, +Orders, Orders uses sql, running, -Orders, -SqlStore, -Clock");
    Application app({broken, orders, store, clock});
    for (int twice = 0; twice < 2; ++twice) {  // A host may try again (P-11).
        std::string thrown;
        try { app.start(); } catch (const jumper::StartError& e) { thrown = e.what(); }
        has(thrown, {"shop::Broken did not start: the disk is full", "works.cpp:" + std::to_string(base + 5)});
        same(events(), "+Clock, +SqlStore, +Orders, Orders uses sql, -Orders, -SqlStore, -Clock");
    }
    Application odd({throws_a_number, clock});
    std::string number;
    try { odd.start(); } catch (const jumper::StartError& e) { number = e.what(); }
    has(number, {"::Number did not start: it threw something that is not a std::exception"});
    same(events(), "+Clock, -Clock");
    Application again({orders, store, clock});
    for (int twice = 0; twice < 2; ++twice) {
        again.start();
        std::string refused;
        try { again.start(); } catch (const jumper::StartError& e) { refused = e.what(); }
        same(refused, "the application is already running");
        again.stop();
        same(events(), "+Clock, +SqlStore, +Orders, Orders uses sql, -Orders, -SqlStore, -Clock");
    }
}

void a_user_component_replaces_a_default() {  // CTR-08
    same(life({orders, store, memory, clock}), "+Clock, +MemoryStore, +Orders, Orders uses memory, running, -Orders, -MemoryStore, -Clock");
    same(Application({store, memory}).faults(), "");  // The default that stepped aside needs a clock. That is no fault.
    has(Application({store, memory}).graph(), {"\"type\":\"shop::MemoryStore\"", "\"default_for\":\"shop::Store\",\"replaced_by\":0,"});
    has(Application({tool_default, tool}).graph(), {"\"default_for\":\"(anonymous namespace)::Tool\",\"replaced_by\":1,"});
    lacks(Application({store, clock}).graph(), "\"replaced_by\":0");
    // SqlStore is also a Named, but it stands in for Store. Another Named leaves it alone.
    same(Application({clock, store, orders, other_named}).faults(), "");
    same(Application({gadget_default, needs_gadget, other_named}).faults(), "");
    same(Application({needs_named, other_named}).faults(), "");  // .as<Named>() twice counts once.
    // As in Spring: a tag does not keep a user component from replacing a default, and who asks without a tag may get a tagged one.
    same(life({orders, store, archive, clock}), "+Clock, +MemoryStore, +Orders, Orders uses memory, running, -Orders, -MemoryStore, -Clock");
}

void tags() {
    same(life({clock, archive, live, copier}), "+Clock, +MemoryStore, +SqlStore, copy memory to sql, running, -SqlStore, -MemoryStore, -Clock");
}

#line 5 "a \"strange\" \\ path.cpp"
void strange(Registry& app) { app.add<Tool>(); }
#line 1000 "tests/works.cpp"
void the_graph_builds_nothing() {  // CTR-10. program.py reads the JSON.
    Application app({orders, store, clock, broken});
    has(app.graph(), {"\"type\":\"shop::Broken\""});
    has(Application({archive}).graph(), {R"("tag":"(anonymous namespace)::Archive")"});
    has(Application({strange}).graph(), {R"("file":"a \"strange\" \\ path.cpp")"});
    same(events(), "");
}

void two_local_classes_with_one_name() {
    Application app({local_one, local_two});
    same(app.faults(), "");
    app.start();
    std::ranges::sort(locals);
    same(locals, "12");
    // The Local of the other file is another class. It must not be handed over.
    has(Application({local_one, local_two_without_its_class}).faults(), {"1 fault in", "missing: (anonymous namespace)::Reader needs (anonymous namespace)::Local"});
    // The same for a class inside a static function, where names and type_info are equal on some compilers.
    has(Application({in_function_one, in_function_two}).faults(), {"1 fault in", "missing: ", "::Reader needs ", "module_orders.cpp:"});
}

}  // namespace

int main() {
    order_of_registration_does_not_matter();
    missing();
    ambiguous();
    cycle();
    every_fault_in_one_run();
    life_and_death();
    a_user_component_replaces_a_default();
    tags();
    the_graph_builds_nothing();
    two_local_classes_with_one_name();
    return failures == 0 ? 0 : 1;
}
