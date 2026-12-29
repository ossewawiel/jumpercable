// On'
#include <jumper/decorators.hpp>
using namespace std::chrono_literals;
extern jumper::Database& db;
extern jumper::RetryPolicy const policy;
jumper::RetryPolicy mine{.attempts = 3, .delay = 50ms, .jitter = 0ms};
