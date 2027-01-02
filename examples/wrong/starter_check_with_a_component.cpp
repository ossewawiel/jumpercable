// expect: jumper: a check of a starter reads settings, and nothing else
#include "shop/shop.hpp"

#include <jumper/container/container.hpp>

#include <vector>

void mail_parts(jumper::StarterRegistry& starter) {
    starter.check(jumper::deps<shop::Store>{}, [](const shop::Store&) { return std::vector<jumper::Fault>{}; }); // wrong
}
