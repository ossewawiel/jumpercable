// expect: jumper: work that nobody owns does not exist here
#include <jumper/async/async.hpp>

void ship();

void start(jumper::EventLoops& loops) {
    loops.execute([] { ship(); }); // wrong
}
