// expect: jumper: use the span in the line that gets it
#include <jumper/telemetry/telemetry.hpp>

void mark(bool sold_out) {
    const auto here = jumper::Span::current();
    if (sold_out) here.fail("out_of_stock"); // wrong
}
