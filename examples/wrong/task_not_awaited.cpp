// expect: jumper: a Task does nothing until it is awaited
#include <jumper/async/async.hpp>

jumper::Task<> ship(int order);

jumper::Task<> handle(int order) {
    ship(order); // wrong
    co_return;
}
