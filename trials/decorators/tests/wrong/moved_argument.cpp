// a retry calls the function again
#include <jumper/decorators.hpp>
using namespace std::chrono_literals;
extern jumper::Database& db;
extern jumper::RetryPolicy const policy;
auto place = jumper::retry(policy, [](std::unique_ptr<int> n) { return *n; });
