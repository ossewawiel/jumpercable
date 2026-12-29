// expect: jumper: every wait of a jumper::Completion gets the value
#include <jumper/async/async.hpp>

#include <memory>

jumper::Completion<std::unique_ptr<int>> completion; // wrong
