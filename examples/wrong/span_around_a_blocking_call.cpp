// expect: jumper: jumper::blocking is awaited where it is written
#include <jumper/telemetry/telemetry.hpp>

void save(long long order);

jumper::Task<> handle(jumper::Telemetry& telemetry, long long order) {
    co_await telemetry.span("save order", jumper::blocking([order] { save(order); })); // wrong
}
