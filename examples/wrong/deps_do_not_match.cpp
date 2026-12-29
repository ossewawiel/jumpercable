// expect: jumper: the listed dependencies do not match a constructor of this component
// Orders takes a Store and its settings. The list names only the Store.
#include "shop/shop_fields.hpp"

#include <jumper/container/container.hpp>

void orders(jumper::Registry& app) {
    app.add<shop::Orders>(jumper::deps<shop::Store>{}); // wrong
}
