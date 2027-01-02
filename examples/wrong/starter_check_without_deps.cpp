// expect: jumper: name the settings that the check reads, before the function
#include "shop/shop_fields.hpp"

#include <jumper/container/container.hpp>

#include <vector>

std::vector<jumper::Fault> order_faults(const shop::OrderSettings& orders);

void order_parts(jumper::StarterRegistry& starter) {
    starter.check([](const shop::OrderSettings& orders) { return order_faults(orders); }); // wrong
}
