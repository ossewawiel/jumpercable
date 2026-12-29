// expect: jumper: an awaiting function takes its parameters by value
#include <jumper/async/async.hpp>

#include <string_view>
#include <vector>

jumper::Task<int> count(std::vector<std::string_view> names) { co_return static_cast<int>(names.size()); } // wrong
