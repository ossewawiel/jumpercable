// expect: jumper: the name of a span is a text in quotes
#include <jumper/telemetry/telemetry.hpp>

#include <string>

void ship(long long order);

void handle(jumper::Telemetry& telemetry, long long order) {
    telemetry.span("ship order " + std::to_string(order), [order] { ship(order); }); // wrong
}
