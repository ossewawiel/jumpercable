// an abstract class cannot be built
#include <jumper/registry.hpp>
struct Store { virtual ~Store() = default; virtual int size() = 0; };
void orders(jumper::Registry& app) { app.add<Store>(); }
