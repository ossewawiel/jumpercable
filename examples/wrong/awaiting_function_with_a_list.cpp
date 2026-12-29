// expect: jumper: an awaiting function takes its parameters by value
#include <jumper/async/async.hpp>

#include <initializer_list>

jumper::Task<int> sum(std::initializer_list<int> numbers) { co_return static_cast<int>(numbers.size()); } // wrong
