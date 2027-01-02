// expect: jumper: the function of a check is a lambda that captures nothing
#include "shop/shop_fields.hpp"

#include <jumper/container/container.hpp>

#include <vector>

std::vector<jumper::Fault> order_faults(const shop::OrderSettings& orders, int most);

void order_parts(jumper::StarterRegistry& starter) {
    const int most = 100;
    starter.check(jumper::deps<shop::OrderSettings>{}, [&most](const shop::OrderSettings& orders) { return order_faults(orders, most); }); // wrong
}
