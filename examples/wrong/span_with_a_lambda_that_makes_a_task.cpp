// expect: jumper: this lambda only makes the task, and the span would end before the task runs
#include <jumper/telemetry/telemetry.hpp>

jumper::Task<> ship(long long order);

jumper::Task<> handle(jumper::Telemetry& telemetry, long long order) {
    co_await telemetry.span("ship order", [order] { return ship(order); }); // wrong
}
