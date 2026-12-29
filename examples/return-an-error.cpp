// Task: return an error, or throw one (ERR-01, D-06).
//
// Throw jumper::Error for a fault. Return jumper::Result when the caller must decide what the outcome means.
#include "shop/shop.hpp"

#include <jumper/base/base.hpp>

#include <iostream>
#include <string>

// A code is a constant with a stable text. It is written once, and tests and callers compare against the constant.
inline constexpr jumper::Code order_missing{"SHOP-ORD-0001"};
inline constexpr jumper::Code order_empty{"SHOP-ORD-0002"};

// "There is no such order" is an outcome that the caller handles, so it is a Result.
jumper::Result<shop::Order> find_order(shop::Store& store, long long id) {
    if (auto order = store.find(id)) return *order;
    return jumper::Error{order_missing, "there is no order " + std::to_string(id)};
}

// An order without lines is a fault of the caller, so it is thrown.
void check(const shop::Order& order) {
    if (order.lines.empty()) throw jumper::Error{order_empty, "order " + std::to_string(order.id) + " has no lines"};
}

int main() {
    shop::MemoryStore store;

    const jumper::Result<shop::Order> found = find_order(store, 7);
    if (!found) {
        std::cout << found.error().code().text() << ": " << found.error().reason() << '\n'; // SHOP-ORD-0001: there is no order 7
    }

    try {
        const shop::Order order = find_order(store, 7).value(); // value() throws the error that the result holds
        check(order);
    } catch (const jumper::Error& error) {
        std::cerr << error.report(); // one line for each fault, with the code first
        return 1;
    }
    return 0;
}
