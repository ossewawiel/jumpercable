// will be destroyed at the end of the full-expression
#include <jumper/task.hpp>
jumper::Task<int> length(const std::string& s) { co_return static_cast<int>(s.size()); }
jumper::Task<int> make() { auto task = length(std::string(100, 'x')); co_return co_await std::move(task); }
