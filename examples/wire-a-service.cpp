// Task: wire a service. The common case (CTR-01, CTR-11, APP-01, APP-02, D-05, D-15).
//
// A module is a function that lists components. Each line names the class and, in jumper::deps, what its constructor
// takes, in the same order. The compiler compares the two. The order of the lines changes nothing.
#include "shop/shop_fields.hpp"

#include <jumper/jumper.hpp>

void orders(jumper::Registry& app) {
    app.settings<shop::OrderSettings>("orders");                            // orders.max-lines, orders.api-key, ...
    app.add<shop::SystemClock>().as<shop::Clock>();                         // whoever needs a Clock gets this one
    app.add<shop::SqlStore>(jumper::deps<shop::Clock>{}).as<shop::Store>(); // SqlStore(Clock&)
    app.add<shop::Orders>(jumper::deps<shop::Store, shop::OrderSettings>{}); // Orders(Store&, const OrderSettings&)
}

// run() reads the settings, checks the whole wiring before anything is built, starts, waits for the stop request and
// stops in reverse order. A fault prints one line with its code, its cause and its fix, and main returns 1.
//
//     shop                 runs the service
//     shop --jumper-check  prints every wiring and settings fault as JSON, and starts nothing
//     shop --jumper-graph  prints the components and what each one needs
int main(int argc, char** argv) { return jumper::run(argc, argv, orders); }
