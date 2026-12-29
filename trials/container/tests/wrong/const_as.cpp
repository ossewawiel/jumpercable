// write the plain type in .as<...>\(\)
#include <jumper/registry.hpp>
struct Store {}; struct SqlStore : Store {};
void orders(jumper::Registry& app) { app.add<SqlStore>().as<const Store>(); }
