// with the types that the constructor takes by reference
#include <jumper/registry.hpp>
struct Store {}; struct Orders { explicit Orders(Store*) {} };
void orders(jumper::Registry& app) { app.add<Orders>(jumper::deps<Store>{}); }
