// expect: jumper: this lambda only returns jumper::blocking
#include <jumper/telemetry/telemetry.hpp>

void write_invoice(long long order);

jumper::Task<> handle(jumper::Telemetry& telemetry, long long order) {
    co_await telemetry.span("write invoice", [order] { return jumper::blocking([order] { write_invoice(order); }); }); // wrong
}
