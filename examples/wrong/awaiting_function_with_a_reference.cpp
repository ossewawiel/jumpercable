// expect: jumper: an awaiting function takes its parameters by value
#include <jumper/async/async.hpp>

#include <string>

jumper::Task<> ship(std::string buyer);

jumper::Task<> handle(const std::string& buyer) { co_await ship(buyer); } // wrong
