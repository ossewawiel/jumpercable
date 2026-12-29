// components are not looked up by type
#include <jumper/registry.hpp>
struct Store {};
void orders(jumper::Registry& app) { app.get<Store>(); }
