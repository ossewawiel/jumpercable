// Task: run inside a program that has its own main, and handle a start that fails (D-31, P-11, CTR-05, CTR-07, APP-03, APP-04).
//
// The host builds an Application object. It takes no signal, keeps no global state and never ends the process.
// A failed start throws jumper::StartupFailed after it has taken down whatever it built, and the host goes on.
// A stop throws jumper::Error when a stop function did not return in time. Then the host keeps what it gave alive.
#include "shop/shop_fields.hpp"

#include <jumper/jumper.hpp>

#include <cstdlib>
#include <iostream>
#include <memory>

// What the host already has. The application uses it and never destroys it.
class LegacyStore : public shop::Store {
public:
    void save(const shop::Order& order) override;
    std::optional<shop::Order> find(long long id) override;
};

void orders(jumper::Registry& app) {
    app.settings<shop::OrderSettings>("orders");
    app.add<shop::Orders>(jumper::deps<shop::Store, shop::OrderSettings>{}); // the Store comes from the host
}

// True when a stop function did not return in time, in a stop or in the stop inside a failed start. Its thread still
// runs, and it may still use what the host gave to the application.
bool left_a_thread_behind(const jumper::Error& error) {
    for (const jumper::Fault& fault : error.faults())
        if (fault.code == jumper::codes::stop_incomplete) return true;
    return false;
}

int main(int argc, char** argv) {
    auto legacy = std::make_unique<LegacyStore>(); // declared before the application, so it lives longer

    jumper::Application app{jumper::Config::load(argc, argv), orders};
    app.provide<shop::Store>(*legacy);

    try {
        app.start();
    } catch (const jumper::StartupFailed& failed) {
        // Every fault in the wiring and in the settings is in here together. Without orders.api-key the report says:
        //
        //     JUMPER-CFG-0004  orders.api-key has no value, and OrderSettings requires one. Set orders.api-key or ORDERS_API_KEY.
        std::cerr << failed.report();
        if (left_a_thread_behind(failed)) {
            static_cast<void>(legacy.release()); // as after the stop below
            std::_Exit(1);
        }
        for (const jumper::Fault& fault : failed.faults()) {
            if (fault.code == jumper::codes::missing_value) std::cerr << "the host runs without orders\n";
        }
        return 0; // The host decides. Nothing of the application is left.
    }

    app.component<shop::Orders>().place("the host", {{"sku-1", 2}}); // the host reaches in; business code never does

    try {
        app.stop();
    } catch (const jumper::Error& incomplete) {
        // A stop function did not return in time. The report names its component and every component that was kept alive
        // for it. The stuck thread may still call the store, so the host lets go of the store and never destroys it.
        // The host may go on with its own work, and may still use the store with the care that it took before.
        std::cerr << incomplete.report();
        static_cast<void>(legacy.release());

        // The stuck thread may also use static objects, and a return from main would destroy those. So the host ends with
        // std::_Exit, which runs no destructor, as jumper::run does.
        std::_Exit(1);
    }
    return 0;
}
