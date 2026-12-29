// expect: jumper: write add()
#include <jumper/telemetry/telemetry.hpp>

void count(jumper::Counter& placed) {
    placed.increment(); // wrong
}
