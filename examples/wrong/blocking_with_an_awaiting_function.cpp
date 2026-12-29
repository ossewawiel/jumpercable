// expect: jumper: jumper::blocking takes plain code
#include <jumper/async/async.hpp>

jumper::Task<> ship(int order);

jumper::Task<> handle(int order) {
    co_await jumper::blocking([order] { return ship(order); }); // wrong
}
