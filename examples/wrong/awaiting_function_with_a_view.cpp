// expect: jumper: an awaiting function takes its parameters by value
#include <jumper/async/async.hpp>

#include <string>
#include <string_view>

jumper::Task<> ship(std::string buyer);

jumper::Task<> handle(std::string_view buyer) { co_await ship(std::string{buyer}); } // wrong
