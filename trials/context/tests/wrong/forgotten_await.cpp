// nodiscard
#include <jumper/task.hpp>
jumper::Task<> handler() { jumper::pause(std::chrono::seconds(1)); co_return; }
