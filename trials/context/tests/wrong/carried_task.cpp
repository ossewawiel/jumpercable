// a task takes its context from whoever awaits it
#include <jumper/task.hpp>
void handler() { (void)jumper::carry([] { return jumper::pause(std::chrono::seconds(1)); }); }
