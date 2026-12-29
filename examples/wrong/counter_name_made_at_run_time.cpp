// expect: jumper: the name of a counter is a text in quotes
#include <jumper/telemetry/telemetry.hpp>

#include <string>

void count(jumper::Telemetry& telemetry, const std::string& channel) {
    telemetry.counter("shop.orders." + channel).add(); // wrong
}
