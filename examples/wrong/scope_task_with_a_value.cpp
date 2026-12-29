// expect: jumper: a scope starts tasks that give nothing
#include <jumper/async/async.hpp>

jumper::Task<int> count();

void start(jumper::TaskScope& work) {
    work.start(count()); // wrong
}
