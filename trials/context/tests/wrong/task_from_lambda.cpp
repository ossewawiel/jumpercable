// Pass the task itself
#include <jumper/task.hpp>
jumper::Task<> handler() { co_await jumper::with(jumper::current().with_identity({"ann"}), [] { return jumper::pause(std::chrono::seconds(1)); }); }
