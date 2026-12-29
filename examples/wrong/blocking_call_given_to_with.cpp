// expect: jumper: jumper::blocking is awaited where it is written
#include <jumper/async/async.hpp>

#include <chrono>
#include <string>

jumper::Task<int> length(std::string text) {
    co_return co_await jumper::with(jumper::Context{}.with_name("length"), jumper::blocking([&text] { return static_cast<int>(text.size()); })); // wrong
}
