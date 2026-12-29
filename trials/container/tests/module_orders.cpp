#include "modules.hpp"
#include "shop.hpp"

void orders(jumper::Registry& app) { app.add<shop::Orders>(jumper::deps<shop::Store, shop::Clock>{}); }
void letters(jumper::Registry& app) { app.add<Letters>(jumper::deps<Mailer>{}); }  // Mailer is only declared in this file

namespace {
struct Local { int value = 2; };
struct Reader { explicit Reader(Local& l) { locals += std::to_string(l.value); } };
}
void local_two_without_its_class(jumper::Registry& app) { app.add<Reader>(jumper::deps<Local>{}); }
void local_two(jumper::Registry& app) {
    app.add<Local>();
    app.add<Reader>(jumper::deps<Local>{});
}

static void setup(jumper::Registry& app) {
    struct Local { int value = 2; int more[8] = {}; };
    struct Reader { explicit Reader(Local& l) { locals += std::to_string(l.more[7]); } };
    app.add<Reader>(jumper::deps<Local>{});
}
void in_function_two(jumper::Registry& app) { setup(app); }
