// neither a coroutine nor a coroutine wrapper
#include <jumper/task.hpp>
jumper::Task<int> make() { std::string s; auto f = [s]() -> jumper::Task<int> { co_return static_cast<int>(s.size()); }; return f(); }
