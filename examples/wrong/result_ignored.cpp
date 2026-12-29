// expect: jumper: a Result says whether the call worked
#include <jumper/base/base.hpp>

jumper::Result<int> count();

void use() {
    count(); // wrong
}
