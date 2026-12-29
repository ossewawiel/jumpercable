// expect: jumper: use the span in the line that gets it
#include <jumper/telemetry/telemetry.hpp>

jumper::Task<int> reserve(int order);

jumper::Task<int> handle(int order) {
    auto here = jumper::Span::current();
    const int pieces = co_await reserve(order);
    here.set("shop.pieces", pieces); // wrong
    co_return pieces;
}
