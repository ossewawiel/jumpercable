// expect: jumper: components are not looked up by type
// What a user of a service locator, or of Spring's getBean, writes first.
#include "shop/shop.hpp"

#include <jumper/container/container.hpp>

void orders(jumper::Registry& app) {
    shop::Store& store = app.get<shop::Store>(); // wrong
    store.find(1);
}
