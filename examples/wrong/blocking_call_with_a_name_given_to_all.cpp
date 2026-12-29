// expect: jumper: jumper::blocking is awaited where it is written
#include <jumper/async/async.hpp>

#include <chrono>
#include <string>

jumper::Task<int> length(std::string text) {
    auto call = jumper::blocking([&text] { return static_cast<int>(text.size()); });
    co_await jumper::all(jumper::sleep_for(std::chrono::seconds{1}), call); // wrong
    co_return 0;
}
