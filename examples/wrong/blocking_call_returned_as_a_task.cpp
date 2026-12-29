// expect: jumper: jumper::blocking is awaited where it is written
#include <jumper/async/async.hpp>

#include <string>

jumper::Task<int> length(const std::string& text) {
    return jumper::blocking([&text] { return static_cast<int>(text.size()); }); // wrong
}
