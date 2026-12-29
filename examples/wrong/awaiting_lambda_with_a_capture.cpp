// expect: jumper: an awaiting lambda captures nothing
#include <jumper/async/async.hpp>

jumper::Task<> ship(int order);

jumper::Task<> handle(int order) {
    auto later = [order]() -> jumper::Task<> { co_await ship(order); }; // wrong
    co_await later();
}
