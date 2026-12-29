// expect: jumper: jumper::blocking is awaited where it is written
#include <jumper/async/async.hpp>

void start(jumper::TaskScope& work, int& saved) {
    work.start(jumper::blocking([&saved] { ++saved; })); // wrong
}
