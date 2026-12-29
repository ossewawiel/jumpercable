// expect: jumper: an attribute is a pair in braces
#include <jumper/telemetry/telemetry.hpp>

#include <string>

void count(jumper::Counter& placed, const std::string& channel) {
    placed.add(1, "shop.channel", channel); // wrong
}
