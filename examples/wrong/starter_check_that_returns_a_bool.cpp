// expect: jumper: the function of a check takes each listed settings struct as const T&
#include "shop/shop_fields.hpp"

#include <jumper/container/container.hpp>

void order_parts(jumper::StarterRegistry& starter) {
    starter.check(jumper::deps<shop::OrderSettings>{}, [](const shop::OrderSettings& orders) { return orders.max_lines > 0; }); // wrong
}
