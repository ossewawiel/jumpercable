// expect: jumper: a timer is a histogram in seconds
#include <jumper/telemetry/telemetry.hpp>

void measure(jumper::Telemetry& telemetry) {
    telemetry.timer("shop.pricing"); // wrong
}
