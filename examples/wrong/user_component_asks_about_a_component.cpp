// expect: jumper: a user's own component may ask about settings only
#include "shop/shop.hpp"

#include <jumper/container/container.hpp>

void orders(jumper::Registry& app) {
    app.add<shop::MemoryStore>().as<shop::Store>().when(jumper::missing<shop::Store>()); // wrong
}
