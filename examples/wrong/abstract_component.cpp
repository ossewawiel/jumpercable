// expect: jumper: an abstract class cannot be built
#include "shop/shop.hpp"

#include <jumper/container/container.hpp>

void orders(jumper::Registry& app) {
    app.add<shop::Store>(); // wrong
}
