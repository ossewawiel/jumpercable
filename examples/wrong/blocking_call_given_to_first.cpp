// expect: jumper: jumper::blocking is awaited where it is written
#include <jumper/async/async.hpp>

#include <chrono>
#include <string>

jumper::Task<int> length(std::string text) {
    co_await jumper::first(jumper::sleep_for(std::chrono::seconds{1}), jumper::blocking([&text] { return static_cast<int>(text.size()); })); // wrong
    co_return 0;
}
