// the listed dependencies do not match a constructor of this component
#include <jumper/registry.hpp>
struct Clock {}; struct Store {};
struct Orders { Orders(Store&, Clock&) {} };
void orders(jumper::Registry& app) { app.add<Orders>(jumper::deps<Clock, Store>{}); }
