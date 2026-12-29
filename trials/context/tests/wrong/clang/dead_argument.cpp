// neither a coroutine nor a coroutine wrapper
#include <jumper/task.hpp>
jumper::Task<int> length(const std::string& s) { co_return static_cast<int>(s.size()); }
jumper::Task<int> make() { return length(std::string(100, 'x')); }
