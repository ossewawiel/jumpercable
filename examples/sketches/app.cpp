// Sketches for jumper-app (AG-01).
#include "clinic.hpp"
#include "shop/shop_fields.hpp"

#include <jumper/app/app.hpp>

#include <iostream>
#include <memory>
#include <string>

namespace app_sketches { // Each sketch has a namespace of its own, so that one file holds them all.

namespace modules {
void orders(jumper::Registry& app);
void owners(jumper::Registry& app);
void vets(jumper::Registry& app);
void visits(jumper::Registry& app);
void storage_parts(jumper::StarterRegistry& starter);
inline constexpr jumper::Starter storage{"storage", storage_parts};
} // namespace modules

// 1. The whole of main. It reads the settings, checks the wiring, starts, waits for the stop request and stops in order.
namespace s01 {
int main(int argc, char** argv) { return jumper::run(argc, argv, modules::storage, modules::orders); }
} // namespace s01

// 2. PetClinic: one module for each part of the application. The order in the list changes nothing (CTR-01, APP-05).
namespace s02 {
int main(int argc, char** argv) { return jumper::run(argc, argv, modules::storage, modules::owners, modules::vets, modules::visits); }
} // namespace s02

// 3. A startup task. It runs after every component is built, and the application is ready only after it ends (APP-01).
namespace s03 {
class Catalogue {
public:
    explicit Catalogue(shop::Store& store);
    void load();
};
void catalogue(jumper::Registry& app) { app.add<Catalogue>(jumper::deps<shop::Store>{}).on_start(&Catalogue::load); }
} // namespace s03

// 4. A component with work of its own. It starts when the application serves, and it stops first.
namespace s04 {
class Poller {
public:
    explicit Poller(shop::Store& store);
    void start();
    void stop();
};
void polling(jumper::Registry& app) {
    app.add<Poller>(jumper::deps<shop::Store>{}).phase(jumper::Phase::serving).on_start(&Poller::start).on_stop(&Poller::stop, std::chrono::seconds{2});
}
} // namespace s04

// 5. Hear that the application became ready, or stopped being ready.
namespace s05 {
class Journal {
public:
    void readiness(const jumper::ReadinessChanged& change) {
        std::cout << (change.state == jumper::Readiness::accepting_traffic ? "ready" : "not ready") << std::endl;
    }
};
void journal(jumper::Registry& app) { app.add<Journal>().listens<jumper::ReadinessChanged>(&Journal::readiness); }
} // namespace s05

// 6. An event of your own. The listeners run before publish() returns, on the caller's thread.
namespace s06 {
struct OrderPlaced {
    long long id = 0;
};
class Checkout {
public:
    explicit Checkout(jumper::Events& events) : events_(events) {}
    void place(long long id) { events_.publish(OrderPlaced{id}); }

private:
    jumper::Events& events_;
};
class Receipts {
public:
    void print(const OrderPlaced& placed);
};
void checkout(jumper::Registry& app) {
    app.add<Checkout>(jumper::deps<jumper::Events>{});
    app.add<Receipts>().listens<OrderPlaced>(&Receipts::print);
}
} // namespace s06

// 7. Inside a program that has its own main (D-31). A failed start throws after it has taken down what it built, and the
// host goes on.
namespace s07 {
bool start_inside(jumper::Application& app) {
    try {
        app.start();
        return true;
    } catch (const jumper::StartupFailed& failed) {
        std::cerr << failed.report();
        return false;
    }
}
} // namespace s07

// 8. The host hands over an object that it already has. The application uses it and never destroys it. When a stop
// function did not return in time, its thread may still use the object, so the host lets go of it for good.
namespace s08 {
class LegacyStore : public shop::Store {
public:
    void save(const shop::Order& order) override;
    std::optional<shop::Order> find(long long id) override;
};
bool run_with(std::unique_ptr<LegacyStore> legacy, int argc, char** argv) {
    jumper::Application app{jumper::Config::load(argc, argv), modules::orders};
    app.provide<shop::Store>(*legacy);
    try {
        app.start();
        app.component<shop::Orders>().place("the host", {{"sku-1", 2}});
        app.stop();
        return true;
    } catch (const jumper::Error& error) {
        std::cerr << error.report();
        for (const jumper::Fault& fault : error.faults())
            if (fault.code == jumper::codes::stop_incomplete) static_cast<void>(legacy.release()); // never destroyed now
        return false;
    }
}
} // namespace s08

// 9. A test replaces a component with an object of its own, and looks at that object afterwards (TST-01 without a port).
namespace s09 {
bool saves_the_order() {
    shop::MemoryStore fake;
    jumper::Application app{jumper::Config::of({{"orders.api-key", "test"}}), modules::storage, modules::orders};
    app.replace<shop::Store>(fake);
    app.start();
    app.component<shop::Orders>().place("a test", {{"sku-1", 1}});
    return fake.saved.size() == 1;
}
} // namespace s09

// 10. Find the faults without starting anything: no component is built and no port opens (CLI-02, CTR-10).
namespace s10 {
bool wiring_is_good() {
    const jumper::Application app{jumper::Config::of({}), modules::orders};
    std::cout << app.graph() << '\n';
    return app.check().empty();
}
} // namespace s10

// 11. Why is a starter on or off? The answer is JSON, one entry for each starter and component (APP-06).
namespace s11 {
void explain(const jumper::Application& app) { std::cout << app.conditions() << '\n'; }
} // namespace s11

// 12. Every setting that the program knows, with type, default, description and rule (CFG-10).
namespace s12 {
void schema(const jumper::Application& app) { std::cout << app.schema() << '\n'; }
void values(const jumper::Application& app) { std::cout << app.config() << '\n'; } // with the source of each value
} // namespace s12

// 13. A component asks whether the application is ready, for example to answer a probe.
namespace s13 {
class Probe {
public:
    explicit Probe(jumper::Availability& availability) : availability_(availability) {}
    bool ready() const { return availability_.readiness() == jumper::Readiness::accepting_traffic; }

private:
    jumper::Availability& availability_;
};
void probe(jumper::Registry& app) { app.add<Probe>(jumper::deps<jumper::Availability>{}); }
} // namespace s13

// 14. A host starts and stops the application more than once (P-11).
namespace s14 {
void twice(jumper::Application& app) {
    app.start();
    app.stop();
    app.start();
    app.stop();
}
} // namespace s14

// 15. A component reports that its own work has died and cannot be repaired. Liveness turns to broken, and the platform restarts the program.
namespace s15 {
class Consumer {
public:
    explicit Consumer(jumper::Availability& availability) : availability_(availability) {}
    void lost_the_queue() { availability_.broken("the queue thread ended"); }

private:
    jumper::Availability& availability_;
};
void consuming(jumper::Registry& app) { app.add<Consumer>(jumper::deps<jumper::Availability>{}); }
} // namespace s15

// 16. A test replaces one of two stores: the one with the tag.
namespace s16 {
struct Archive;
void two_stores(jumper::Registry& app) {
    app.add<shop::SystemClock>().as<shop::Clock>();
    app.add<shop::SqlStore>(jumper::deps<shop::Clock>{}).as<shop::Store>();
    app.add<shop::SqlStore>(jumper::deps<shop::Clock>{}).as<shop::Store>().tag<Archive>();
}
bool the_archive_is_the_fake() {
    shop::MemoryStore fake;
    jumper::Application app{jumper::Config::of({}), two_stores};
    app.replace<jumper::tagged<Archive, shop::Store>>(fake);
    app.start();
    return &app.component<jumper::tagged<Archive, shop::Store>>() == &fake;
}
} // namespace s16

// 17. A test reads a wiring fault as data: who wanted what, and where (CTR-02).
namespace s17 {
bool names_the_wanted_type(const jumper::Application& app) {
    for (const jumper::Fault& fault : app.check()) {
        const jumper::Fault::Detail* wanted = fault.detail("wanted");
        const jumper::Fault::Detail* by = fault.detail("wanted_by");
        if (fault.code == jumper::codes::missing_component && wanted && wanted->value == "shop::Store" && by && !by->where.empty()) return true;
    }
    return false;
}
} // namespace s17

} // namespace app_sketches
