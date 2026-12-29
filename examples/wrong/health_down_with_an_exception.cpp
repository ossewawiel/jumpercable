// expect: jumper: Health::down() takes nothing. The text of a fault stays in the process
#include <jumper/ops/ops.hpp>

#include <exception>

void ping();

jumper::Health ask() {
    try {
        ping();
        return jumper::Health::up();
    } catch (const std::exception& failure) {
        return jumper::Health::down(failure); // wrong
    }
}
