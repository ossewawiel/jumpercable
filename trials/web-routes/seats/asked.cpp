// Trial: the start asks each object for its class, and so finds a middleware that is in no chain (JUMPER-WEB-0003, D-61).
// The headers are the real ones, <jumper/app/app.hpp> and <jumper/web/web.hpp>. Behind them stands the smallest
// application that can run the check: no order of needs, no settings and no router. `seats.cpp` is the way before this one.
#include <jumper/app/app.hpp>
#include <jumper/web/web.hpp>

#include <cstdio>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "untyped.hpp"

// ---- The stand-in for the library.

namespace jumper {
namespace detail {
struct rows {
    struct item {
        component_row row;
        std::vector<std::pair<type_id, void* (*)(void*) noexcept>> gives;
        void* object = nullptr;
        bool left_out = false;
    };
    std::vector<item> items;
};
std::size_t writer::component(const component_row& row) {
    list_->items.push_back({row, {}});
    return list_->items.size() - 1;
}
void writer::gives(std::size_t row, type_id type, void* (*cast)(void*) noexcept) { list_->items[row].gives.emplace_back(type, cast); }

struct application_state {
    rows list;
    std::vector<given_row> given;
};
} // namespace detail

Middleware::~Middleware() = default;
Config::Config(const Config&) noexcept {}
Config::Config(Config&&) noexcept {}
Config::~Config() = default;

Application::Application(Config, std::vector<detail::listed> list) : state_(std::make_unique<detail::application_state>()) {
    Registry registry{state_->list};
    for (const detail::listed& one : list) one.module(registry);
}
Application::~Application() {
    for (auto item = state_->list.items.rbegin(); item != state_->list.items.rend(); ++item)
        if (item->object != nullptr) item->row.destroy(item->object);
}
void Application::give(const detail::given_row& row) {
    if (row.replaces)
        for (detail::rows::item& item : state_->list.items)
            for (const auto& gives : item.gives) item.left_out = item.left_out || gives.first == row.type;
    state_->given.push_back(row);
}

// What the start of the library does before the port opens. It throws the names that JUMPER-WEB-0003 gives.
void Application::start() {
    std::vector<std::pair<std::string, const detail::jumper_collected*>> found;
    std::set<const detail::jumper_collected*> chain; // `jumper::All<jumper::Middleware>`.
    const detail::type_id wanted = &detail::identity<Middleware>;
    const auto look = [&](detail::type_id type, detail::collected_finder finder, void* object) {
#if defined(NOBODY_ASKS) // Shows that the cases below can fail.
        finder = nullptr;
#endif
        if (const detail::jumper_collected* one = finder != nullptr ? finder(object) : nullptr) found.emplace_back(type->name, one);
    };
    for (detail::rows::item& item : state_->list.items) {
        if (item.left_out) continue;
        item.object = item.row.make(nullptr);
        look(item.row.self, item.row.collected_in, item.object);
        for (const auto& [type, cast] : item.gives)
            if (type == wanted) chain.insert(static_cast<Middleware*>(cast(item.object)));
    }
    for (const detail::given_row& given : state_->given) {
        look(given.type, given.collected_in, given.object);
        if (given.type == wanted) chain.insert(static_cast<Middleware*>(given.object));
    }
    std::string forgotten;
    for (const auto& [name, one] : found)
        if (!chain.contains(one)) forgotten += (forgotten.empty() ? "" : ",") + name;
    if (!forgotten.empty()) throw std::runtime_error("refused: " + forgotten);
}
} // namespace jumper

// ---- What a user writes.

struct collected { // A user's own name, which no base class may hide.
    int number = 0;
};
struct Guard : jumper::Middleware {
    collected own;
    jumper::Task<jumper::Response> handle(jumper::Request, jumper::Next) override;
};
struct Other {
    virtual ~Other() = default;
    long weight = 0;
};
struct Login : Guard {};
struct FakeLogin final : Login {};
struct Second final : Other, Guard {}; // The middleware is a later base.
struct Api : Other, Guard {};
struct Padding {
    virtual ~Padding() = default;
    long first = 0;
};
struct ApiBehind final : Padding, Api {}; // Neither the Api nor the middleware is at the start.
struct Shared : Other, virtual Guard {};  // The middleware is a virtual base.
struct Tokens {                           // Says nothing about a middleware.
    virtual ~Tokens() = default;
    long count = 0;
};
struct LoginTokens final : Tokens, Guard {};
struct Holder final : Guard { // A middleware that holds another one.
    std::unique_ptr<Login> inner = std::make_unique<Login>();
    Login member;
};
struct Gate { // No middleware. Its first member is one.
    Login login;
};
struct Once final : Other, Guard {}; // Made by value.
struct Root {
    virtual ~Root() = default;
    long number = 0;
};
struct Ticket : virtual Root {}; // Its own table comes from a virtual base.
struct LoginTicket final : Ticket, Guard {};
struct GuardA : Guard {};
struct GuardB : Guard {};
struct Twice final : Tokens, GuardA, GuardB {};
struct Private final : Tokens, private Guard {};
struct Protected final : Tokens, protected Guard {};
struct Two final : Login, GuardB {};
struct Inside final : private Tokens, Guard {
    void give_to(jumper::Application& app) { app.provide<Tokens>(*this); }
};
struct Plain { // No virtual function.
    long count = 0;
};
struct PlainLogin final : Plain, Guard {};
jumper::Task<jumper::Response> Guard::handle(jumper::Request, jumper::Next) { throw std::logic_error("no request arrives here"); }

// ---- The cases.

static int failures = 0;
template <class Give> static void expect(const char* what, const char* wanted, jumper::Module module, Give give, bool elsewhere = false) {
    alignas(jumper::Config) unsigned char room[sizeof(jumper::Config)]{}; // The stand-in reads no setting.
    jumper::Application app{std::move(*reinterpret_cast<jumper::Config*>(room)), module};
    give(app);
    std::string said = "starts";
    const auto start = [&] {
        try {
            app.start();
        } catch (const std::runtime_error& refused) {
            said = refused.what();
        }
    };
    if (elsewhere) std::thread{start}.join();
    else start();
    const bool same = said == wanted;
    if (!same) ++failures;
    std::printf("%-4s %-66s %s\n", same ? "ok" : "FAIL", what, said.c_str());
}
static void nothing(jumper::Application&) {}
template <class C, class Made> static std::unique_ptr<C> built_elsewhere() {
    std::unique_ptr<C> made;
    std::thread{[&] { made = std::make_unique<Made>(); }}.join();
    return made;
}

int main() {
    using jumper::Middleware;
    using jumper::Registry;
    const auto empty = [](Registry&) {};

    std::puts("the two forms that slipped through");
    Second second;
    expect("provide: the middleware is a later base", "refused: Second", empty, [&](auto& app) { app.template provide<Second>(second); });
    expect("replace: the middleware is a later base", "refused: Second", [](Registry& app) { app.add<Second>().as<Second>().as<Middleware>(); },
           [&](auto& app) { app.template replace<Second>(second); });
    expect("made on another thread: the middleware is a later base", "refused: Second",
           [](Registry& app) { app.add<Second>(jumper::deps<>{}, [] { return built_elsewhere<Second, Second>(); }); }, nothing);
    expect("made as a derived class, and not at its start", "refused: Api",
           [](Registry& app) { app.add<Api>(jumper::deps<>{}, [] { return std::make_unique<ApiBehind>(); }); }, nothing);
    expect("both: a derived class, on another thread", "refused: Api",
           [](Registry& app) { app.add<Api>(jumper::deps<>{}, [] { return built_elsewhere<Api, ApiBehind>(); }); }, nothing);

    std::puts("the class in the brackets says nothing about a middleware");
    LoginTokens tokens;
    expect("made as a Tokens", "refused: Tokens", [](Registry& app) { app.add<Tokens>(jumper::deps<>{}, [] { return built_elsewhere<Tokens, LoginTokens>(); }); }, nothing);
    expect("given as a Tokens", "refused: Tokens", empty, [&](auto& app) { app.template provide<Tokens>(tokens); });
    expect("given as a Tokens and as a middleware", "starts", empty, [&](auto& app) { app.template provide<Tokens>(tokens).template provide<Middleware>(tokens); });
    LoginTicket ticket;
    expect("given as a Ticket, which has a virtual base", "refused: Ticket", empty, [&](auto& app) { app.template provide<Ticket>(ticket); });
    Tokens no_login;
    expect("given as a Tokens, and it is no middleware", "starts", empty, [&](auto& app) { app.template provide<Tokens>(no_login); });

    std::puts("the forms that were found before");
    expect("the forgotten .as<Middleware>()", "refused: Login", [](Registry& app) { app.add<Login>(); }, nothing);
    expect("forgotten, and a later base", "refused: Second", [](Registry& app) { app.add<Second>(); }, nothing);
    expect("forgotten, and a virtual base", "refused: Shared", [](Registry& app) { app.add<Shared>(); }, nothing);
    expect("forgotten, and made by value", "refused: Once", [](Registry& app) { app.add<Once>(jumper::deps<>{}, [] { return Once{}; }); }, nothing);
    FakeLogin fake;
    const auto listed = [](Registry& app) { app.add<Login>().as<Login>().as<Middleware>(); };
    expect("replace<Login>(fake) alone", "refused: Login", listed, [&](auto& app) { app.template replace<Login>(fake); });
    expect("replace<Login>(fake) and provide<Middleware>(fake)", "starts", listed, [&](auto& app) { app.template replace<Login>(fake).template provide<Middleware>(fake); });
    expect("provide<Login>(fake), started on another thread", "refused: Login", empty, [&](auto& app) { app.template provide<Login>(fake); }, true);

    std::puts("what starts, and must start");
    expect("each with .as<Middleware>()", "starts",
           [](Registry& app) {
               app.add<Login>().as<Middleware>();
               app.add<Second>().as<Middleware>();
               app.add<Shared>().as<Middleware>();
               app.add<Holder>().as<Middleware>();
               app.add<Api>(jumper::deps<>{}, [] { return built_elsewhere<Api, ApiBehind>(); }).as<Middleware>();
           },
           nothing);
    expect("no middleware, and its first member is one", "starts", [](Registry& app) { app.add<Gate>(); }, nothing);
    PlainLogin hidden;
    expect("given as a class without a virtual function: not found", "starts", empty, [&](auto& app) { app.template provide<Plain>(hidden); });

    std::puts("what the header names as not found");
    Twice twice;
    expect("given as a Tokens, and a middleware twice", "starts", empty, [&](auto& app) { app.template provide<Tokens>(twice); });
    expect("made as a Tokens, and a middleware twice", "starts", [](Registry& app) { app.add<Tokens>(jumper::deps<>{}, [] { return std::make_unique<Twice>(); }); }, nothing);
    Private secret;
    expect("given as a Tokens, and a middleware privately", "starts", empty, [&](auto& app) { app.template provide<Tokens>(secret); });
    Protected closed;
    expect("given as a Tokens, and a middleware behind protected", "starts", empty, [&](auto& app) { app.template provide<Tokens>(closed); });
    expect("a second middleware in an object that is in the chain", "starts",
           [](Registry& app) { app.add<Login>(jumper::deps<>{}, [] { return std::make_unique<Two>(); }).as<Middleware>(); }, nothing);
    Inside inside;
    expect("given as its private base class", "starts", empty, [&](auto& app) { inside.give_to(app); });

    std::puts("an object from a library without run-time type information");
    expect("given: it cannot be asked, and nothing crashes", "starts", empty, [&](auto& app) { app.template provide<Untyped>(untyped()); });

    std::printf("%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
