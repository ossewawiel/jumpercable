// this component is not an I
#include <jumper/registry.hpp>
struct Store {}; struct Orders {};
void orders(jumper::Registry& app) { app.add<Orders>().as<Store>(); }
