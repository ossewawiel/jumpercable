// Trial: how the start finds a middleware that is in no chain (JUMPER-WEB-0003), and reads no object but its own.
// A stand-in for the container and the router, with what the check needs and nothing else. The container holds a
// component as it does in <jumper/container/container.hpp>: a `void*` from `new C`, and the address that `provide` got.
// It has no type of the object. With -DWALK it does what round 2 of the review tried: it asks every living middleware
// of the process for its whole object. A thread sanitizer reports that one, and is quiet about the other.
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace lib {

class Middleware;
struct seat {
    Middleware* at;
};

// Where the middlewares of the process live. Only addresses are compared in here. No object is read.
class seats {
public:
    static seats& all() {
        static seats one;
        return one;
    }
    void add(const std::shared_ptr<seat>& taken) {
        const std::scoped_lock lock{guard_};
        by_address_[taken->at] = taken;
    }
    void remove(const Middleware* at) {
        const std::scoped_lock lock{guard_};
        by_address_.erase(at);
    }
    // The middleware that lives exactly at this address, or nothing.
    std::shared_ptr<seat> at(const void* address) {
        const std::scoped_lock lock{guard_};
        const auto found = by_address_.find(address);
        return found == by_address_.end() ? nullptr : found->second;
    }
    std::vector<Middleware*> everything() { // Only for -DWALK.
        const std::scoped_lock lock{guard_};
        std::vector<Middleware*> out;
        for (const auto& [address, taken] : by_address_) out.push_back(taken->at);
        return out;
    }

private:
    std::mutex guard_;
    std::map<const void*, std::shared_ptr<seat>> by_address_;
};

// What the container opens around one call of `make`. Only its own thread writes to it.
struct make_scope {
    std::vector<std::shared_ptr<seat>> built;
    make_scope* outer;
    make_scope() noexcept;
    ~make_scope();
};
inline thread_local make_scope* open_scope = nullptr;
inline make_scope::make_scope() noexcept : outer(open_scope) { open_scope = this; }
inline make_scope::~make_scope() { open_scope = outer; }

class Middleware {
public:
    virtual ~Middleware() { seats::all().remove(this); }
    virtual const char* handle() = 0;
    Middleware(const Middleware&) = delete;
    Middleware& operator=(const Middleware&) = delete;

protected:
    Middleware() : seat_(std::make_shared<seat>(seat{this})) {
        seats::all().add(seat_);
        if (open_scope != nullptr) open_scope->built.push_back(seat_);
    }

private:
    std::shared_ptr<seat> seat_;
};

template <class T> inline char identity{}; // As `jumper::detail::identity`: the address names the type.

// One application: its rows, the objects it was given, and the check of its start.
class Application {
public:
    // `C` is the class in `add<...>`. The function builds it, or a class derived from it.
    template <class C, class F> auto add(const char* name, F) {
        rows_.push_back({name, [](void*) -> void* { return static_cast<C*>(F{}().release()); }, [](void* object) noexcept { delete static_cast<C*>(object); }, {}});
        return as_of<C>{*this, rows_.size() - 1};
    }
    template <class C> auto add(const char* name) {
        return add<C>(name, [] { return std::make_unique<C>(); });
    }
    template <class I> void provide(const char* name, I& object) { given_.push_back({name, &identity<I>, &object}); }
    template <class I> void replace(const char* name, I& object) {
        for (row& each : rows_)
            for (const interface& one : each.gives) each.left_out = each.left_out || one.type == &identity<I>;
        provide<I>(name, object);
    }

    // What JUMPER-WEB-0003 names. Empty: the application starts.
    std::vector<std::string> start() {
        std::vector<std::pair<std::string, Middleware*>> found; // The components that are a middleware.
        std::set<const Middleware*> chain;                      // `jumper::All<jumper::Middleware>`.
        for (row& each : rows_) {
            if (each.left_out) continue;
            make_scope scope;
            each.object = each.make(nullptr);
            // `make` has returned, so the object is whole, and no other thread has it. Which seat is its own?
            Middleware* own = nullptr;
            for (const std::shared_ptr<seat>& one : scope.built) {
                if (seats::all().at(one->at) != one) continue; // It is gone already: something that `make` built on its way.
                if (static_cast<void*>(one->at) == each.object || dynamic_cast<void*>(one->at) == each.object) own = one->at;
            }
            if (own == nullptr)
                if (const std::shared_ptr<seat> here = seats::all().at(each.object)) own = here->at; // Built on another thread.
            if (own != nullptr) found.emplace_back(each.name, own);
            for (const interface& one : each.gives)
                if (one.type == &identity<Middleware>) chain.insert(static_cast<Middleware*>(one.cast(each.object)));
        }
        for (const given& each : given_) {
            if (each.type == &identity<Middleware>) chain.insert(static_cast<Middleware*>(each.object));
            if (const std::shared_ptr<seat> here = seats::all().at(each.object)) found.emplace_back(each.name, here->at);
        }
#ifdef WALK
        // The other way: every living middleware of the process, and the whole object of each.
        std::set<void*> ours;
        for (const row& each : rows_) ours.insert(each.object);
        for (const given& each : given_) ours.insert(each.object);
        found.clear();
        for (Middleware* each : seats::all().everything())
            if (ours.contains(dynamic_cast<void*>(each))) found.emplace_back("?", each);
#endif
        std::vector<std::string> forgotten;
        for (const auto& [name, middleware] : found)
            if (!chain.contains(middleware)) forgotten.push_back(name);
        return forgotten;
    }
    ~Application() {
        for (auto row = rows_.rbegin(); row != rows_.rend(); ++row)
            if (row->object != nullptr) row->destroy(row->object);
    }

private:
    struct interface {
        const void* type;
        void* (*cast)(void* object) noexcept;
    };
    struct row {
        const char* name;
        void* (*make)(void*);
        void (*destroy)(void* object) noexcept;
        std::vector<interface> gives;
        void* object = nullptr;
        bool left_out = false;
    };
    struct given {
        const char* name;
        const void* type;
        void* object;
    };
    template <class C> class as_of {
    public:
        as_of(Application& to, std::size_t row) noexcept : to_(&to), row_(row) {}
        template <class I> as_of& as() {
            to_->rows_[row_].gives.push_back({&identity<I>, [](void* object) noexcept -> void* { return static_cast<I*>(static_cast<C*>(object)); }});
            return *this;
        }

    private:
        Application* to_;
        std::size_t row_;
    };
    std::vector<row> rows_;
    std::vector<given> given_;
};

} // namespace lib

// ---- What a user writes.

using lib::Application;
using lib::Middleware;

struct Other {
    virtual ~Other() = default;
    long weight = 0;
};
struct Login : Middleware {
    const char* handle() override { return "login"; }
};
struct FakeLogin final : Login {};
template <class Inner> struct OnlyUnder final : Middleware { // A middleware that holds another one.
    Inner inner;
    const char* handle() override { return inner.handle(); }
};
struct HeldByPointer final : Middleware {
    std::unique_ptr<Login> inner = std::make_unique<Login>();
    const char* handle() override { return inner->handle(); }
};
struct Second final : Other, Middleware { // The middleware is the second base.
    const char* handle() override { return "second"; }
};
struct Api : Other, Middleware {
    const char* handle() override { return "api"; }
};
struct Padding {
    virtual ~Padding() = default; // With a virtual function, so that every compiler puts it first.
    long first = 0;
};
struct ApiBehind final : Padding, Api {};
struct Gate { // No middleware. Its first member is one.
    Login login;
};

static int failures = 0;
static std::string joined(const std::vector<std::string>& names) {
    std::string out;
    for (const std::string& name : names) out += (out.empty() ? "" : ",") + name;
    return out.empty() ? "starts" : "refused: " + out;
}
static void expect(const char* what, const std::vector<std::string>& got, const char* wanted, const char* note = "") {
    const std::string said = joined(got);
    const bool same = said == wanted;
    if (!same) ++failures;
    std::printf("%-4s %-62s %s%s\n", same ? "ok" : "FAIL", what, said.c_str(), note);
}

[[maybe_unused]] static void one_by_one() {
    {
        Application app;
        app.add<OnlyUnder<Login>>("OnlyUnder<Login>").as<Middleware>();
        app.add<HeldByPointer>("HeldByPointer").as<Middleware>();
        expect("a middleware that holds one, as a member and by pointer", app.start(), "starts");
    }
    {
        Application app;
        app.add<Login>("Login");
        expect("the forgotten .as<Middleware>()", app.start(), "refused: Login");
    }
    {
        Application app;
        app.add<Second>("Second");
        expect("forgotten, and the middleware is the second base", app.start(), "refused: Second");
    }
    {
        FakeLogin fake;
        Application app;
        app.add<Login>("Login").as<Login>().as<Middleware>();
        app.replace<Login>("replace<Login>", fake);
        expect("replace<Login>(fake) alone", app.start(), "refused: replace<Login>");
    }
    {
        FakeLogin fake;
        Application app;
        app.add<Login>("Login").as<Login>().as<Middleware>();
        app.replace<Login>("replace<Login>", fake);
        app.provide<Middleware>("provide<Middleware>", fake);
        expect("replace<Login>(fake) and provide<Middleware>(fake)", app.start(), "starts");
    }
    {
        Login login; // Built here, and a worker thread starts the application.
        Application app;
        app.provide<Login>("provide<Login>", login);
        std::vector<std::string> got;
        std::thread{[&] { got = app.start(); }}.join();
        expect("provide<Login>(login), started on another thread", got, "refused: provide<Login>");
    }
    {
        Login unused; // A fixture holds it, and gives it to nobody.
        Login by_hand;
        Application first, second;
        first.add<Login>("Login").as<Middleware>();
        second.provide<Middleware>("provide<Middleware>", by_hand);
        expect("an object that was given to nobody", first.start(), "starts");
        expect("an object of the second application, first started first", second.start(), "starts");
    }
    {
        Application app;
        app.add<Login>("Login", [] { // The making function builds on another thread.
            std::unique_ptr<Login> made;
            std::thread{[&] { made = std::make_unique<Login>(); }}.join();
            return made;
        });
        expect("forgotten, and built on another thread", app.start(), "refused: Login");
    }
    // What the header says is not found, and the one that is taken for a middleware.
    {
        Second second;
        Application app;
        app.provide<Second>("provide<Second>", second);
        expect("given, and the middleware is the second base", app.start(), "starts", "   <- not found, as the header says");
    }
    {
        Application app;
        app.add<Api>("Api", [] { return std::make_unique<ApiBehind>(); });
        expect("made as a derived class, second base, not at its start", app.start(), "starts", "   <- not found, as the header says");
    }
    {
        Application app;
        app.add<Gate>("Gate");
        expect("no middleware, and its first member is one", app.start(), "refused: Gate", "   <- a false alarm, as the header says");
    }
}

// Two applications on two threads, and a third thread that builds and destroys middlewares that belong to nobody.
static void side_by_side() {
    bool stop = false;
    std::mutex guard;
    std::thread stranger{[&] {
        for (;;) {
            {
                const std::scoped_lock lock{guard};
                if (stop) return;
            }
            OnlyUnder<Login> passing;
            Second also;
        }
    }};
    std::vector<std::string> wrong[2];
    const auto run = [&](int index) {
        for (int round = 0; round < 2000; ++round) {
            Login given;
            Application app;
            app.add<OnlyUnder<Login>>("OnlyUnder<Login>").as<Middleware>();
            app.add<Second>("Second");
            app.provide<Login>("provide<Login>", given);
            const std::vector<std::string> got = app.start();
            if (joined(got) != "refused: Second,provide<Login>") wrong[index] = got.empty() ? std::vector<std::string>{"nothing"} : got;
        }
    };
    std::thread one{run, 0}, two{run, 1};
    one.join();
    two.join();
    {
        const std::scoped_lock lock{guard};
        stop = true;
    }
    stranger.join();
    expect("two applications on two threads, 2000 starts each: the first", wrong[0], "starts");
    expect("two applications on two threads, 2000 starts each: the second", wrong[1], "starts");
}

int main() {
#ifndef WALK
    one_by_one();
#endif
    side_by_side();
    std::printf("%d failed\n", failures);
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
