// a user.s own component is always there
#include <jumper/application.hpp>
struct Store {}; struct Orders {};
void orders(jumper::Registry& app) { app.add<Orders>().when(jumper::property("orders")); }
