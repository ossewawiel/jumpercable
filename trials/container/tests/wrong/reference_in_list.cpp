// write the plain type here, without &, \* or const
#include <jumper/registry.hpp>
struct Store {};
struct Orders { explicit Orders(Store&) {} };
void orders(jumper::Registry& app) { app.add<Orders>(jumper::deps<Store&>{}); }
