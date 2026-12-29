// expect: jumper: name what the constructor takes in jumper::deps
#include "shop/shop.hpp"

#include <jumper/container/container.hpp>

void stores(jumper::Registry& app) {
    app.add<shop::SqlStore, shop::Clock>(); // wrong
}
