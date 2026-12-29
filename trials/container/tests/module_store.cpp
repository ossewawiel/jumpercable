#include "modules.hpp"
#include "shop.hpp"

void clock(jumper::Registry& app) { app.add<shop::Clock>(); }
void store(jumper::Registry& app) { app.add_default<shop::Store, shop::SqlStore>(jumper::deps<shop::Clock>{}).as<shop::Named>(); }

std::string locals;
namespace {
struct Local { int value = 1; };
struct Reader { explicit Reader(Local& l) { locals += std::to_string(l.value); } };
}
void local_one(jumper::Registry& app) {
    app.add<Local>();
    app.add<Reader>(jumper::deps<Local>{});
}

static void setup(jumper::Registry& app) {
    struct Local { int value = 1; };
    app.add<Local>();
}
void in_function_one(jumper::Registry& app) { setup(app); }
