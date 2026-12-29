// expect: jumper: a log value is a number, a bool, a text, a std::chrono duration or an exception
#include "shop/shop.hpp"

#include <jumper/log/log.hpp>

void placed(jumper::Logger& log, const shop::Order& order) {
    log.info("placed order {}", order); // wrong
}
