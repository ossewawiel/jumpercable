// expect: jumper: say what the object replaces
// Without the type, the fake would be known as a MemoryStore, and the test would run against the real Store.
#include "shop/shop.hpp"

#include <jumper/app/app.hpp>

void test(jumper::Application& app, shop::MemoryStore& fake) {
    app.replace(fake); // wrong
}
