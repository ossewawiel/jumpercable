// Task: test a module with one component replaced (TST-03, CFG-01, P-03).
//
// A test builds the application from the same modules as main, with settings of its own and no file, no environment and
// no command line. It replaces a component with an object that it owns, and it looks at that object afterwards.
// Two applications in one process share nothing, so tests can run side by side.
#include "shop/shop_fields.hpp"

#include <jumper/jumper.hpp>

#include <cstdio>

void orders(jumper::Registry& app) {
    app.settings<shop::OrderSettings>("orders");
    app.add<shop::SystemClock>().as<shop::Clock>();
    app.add<shop::SqlStore>(jumper::deps<shop::Clock>{}).as<shop::Store>();
    app.add<shop::Orders>(jumper::deps<shop::Store, shop::OrderSettings>{});
}

bool an_order_is_saved() {
    shop::MemoryStore fake; // before the application, so it lives longer
    jumper::Application app{jumper::Config::of({{"orders.api-key", "test"}}), orders};
    app.replace<shop::Store>(fake); // SqlStore is not built at all
    app.start();

    app.component<shop::Orders>().place("a test", {{"sku-1", 1}});

    return fake.saved.size() == 1 && fake.saved.front().customer == "a test";
}

bool a_start_without_the_key_names_the_key() {
    jumper::Application app{jumper::Config::of({}), orders};
    try {
        app.start();
        return false;
    } catch (const jumper::StartupFailed& failed) {
        for (const jumper::Fault& fault : failed.faults()) {
            const jumper::Fault::Detail* key = fault.detail("key"); // a fault is data: no text is taken apart
            if (fault.code == jumper::codes::missing_value && key && key->value == "orders.api-key") return true;
        }
        return false;
    }
}

bool the_wiring_has_no_fault() {
    const jumper::Application app{jumper::Config::of({{"orders.api-key", "test"}}), orders};
    return app.check().empty(); // builds nothing and opens nothing
}

int main() {
    int failed = 0;
    if (!an_order_is_saved()) ++failed, std::puts("an order is not saved");
    if (!a_start_without_the_key_names_the_key()) ++failed, std::puts("a start without the key does not name the key");
    if (!the_wiring_has_no_fault()) ++failed, std::puts("the wiring has a fault");
    return failed;
}
