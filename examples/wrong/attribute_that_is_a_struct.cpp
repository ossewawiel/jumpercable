// expect: jumper: the value of an attribute is a number, a bool or a text
#include <jumper/telemetry/telemetry.hpp>

#include <string>

struct Basket {
    std::string customer;
    int lines = 0;
};

void price(const Basket& basket) {
    jumper::Span::current().set("shop.basket", basket); // wrong
}
