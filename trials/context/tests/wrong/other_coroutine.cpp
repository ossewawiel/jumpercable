// can only be awaited inside a jumper::Task
#include <jumper/task.hpp>
struct Other { struct promise_type { Other get_return_object() { return {}; } std::suspend_never initial_suspend() { return {}; } std::suspend_never final_suspend() noexcept { return {}; } void return_void() {} void unhandled_exception() {} }; };
Other handler() { co_await jumper::pause(std::chrono::seconds(1)); }
