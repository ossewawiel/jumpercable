// expect: jumper: component<...>() returns one component
#include "shop/shop.hpp"

#include <jumper/app/app.hpp>

void test(jumper::Application& app) {
    auto& stores = app.component<jumper::All<shop::Store>>(); // wrong
    static_cast<void>(stores);
}
