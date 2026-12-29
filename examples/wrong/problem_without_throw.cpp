// expect: jumper: a Problem does nothing by itself
#include <jumper/web/web.hpp>

void must_be_open(bool closed) {
    if (closed) jumper::Problem{409, "the order is closed"}; // wrong
}
