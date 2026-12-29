// expect: jumper: a counter counts whole things
#include <jumper/telemetry/telemetry.hpp>

void count(jumper::Counter& weight) {
    weight.add(2.5); // wrong
}
