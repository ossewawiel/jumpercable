// must be callable when const
#include <jumper/decorators.hpp>
using namespace std::chrono_literals;
extern jumper::Database& db;
extern jumper::RetryPolicy const policy;
auto place = jumper::retry(policy, [n = 0]() mutable { return ++n; });
