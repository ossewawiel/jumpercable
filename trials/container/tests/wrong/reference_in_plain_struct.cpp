// the listed dependencies do not match a constructor of this component
#include <jumper/registry.hpp>
struct Store {};
struct Orders { Store& store; };
void orders(jumper::Registry& app) { app.add<Orders>(); }
