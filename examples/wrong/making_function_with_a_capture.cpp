// expect: jumper: the function that makes a component is a lambda that captures nothing
#include "shop/shop.hpp"

#include <jumper/container/container.hpp>

#include <memory>

void orders(jumper::Registry& app) {
    shop::SystemClock clock;
    app.add<shop::Store>(jumper::deps<>{}, [&clock]() -> std::unique_ptr<shop::Store> { return std::make_unique<shop::SqlStore>(clock); }); // wrong
}
