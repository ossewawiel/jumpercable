// expect: jumper: a scope starts a task, not a function that makes one
#include <jumper/async/async.hpp>

jumper::Task<> run();

void start(jumper::TaskScope& work) {
    work.start([] { return run(); }); // wrong
}
