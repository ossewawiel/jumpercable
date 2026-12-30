#pragma once

#include <string>
#include <vector>

namespace fruits {
// The arguments for jumper::run: those of the program, and the names that bench/README.md gives the environment as
// settings of Jumpercable. It throws std::runtime_error for a name that is not set.
std::vector<std::string> arguments_of(int argc, char** argv);
} // namespace fruits
