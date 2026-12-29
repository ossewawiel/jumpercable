// expect: jumper: write with(name, value)
#include <jumper/ops/ops.hpp>

jumper::Health ask(int pending) {
    return jumper::Health::up().with_detail("pending", pending); // wrong
}
