// expect: jumper: this component is not an I
#include "shop/shop.hpp"

#include <jumper/container/container.hpp>

void orders(jumper::Registry& app) {
    app.add<shop::MemoryStore>().as<shop::Clock>(); // wrong
}
