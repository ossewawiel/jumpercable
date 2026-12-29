// expect: jumper: the application keeps a reference to this object
#include "shop/shop.hpp"

#include <jumper/app/app.hpp>

void test(jumper::Application& app) {
    app.replace<shop::Store>(shop::MemoryStore{}); // wrong
}
