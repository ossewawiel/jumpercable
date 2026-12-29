// expect: jumper: the name of an attribute is a text in quotes
#include <jumper/telemetry/telemetry.hpp>

#include <string>

void count(jumper::Counter& placed, const std::string& name, const std::string& value) {
    placed.add(1, {{name, value}}); // wrong
}
