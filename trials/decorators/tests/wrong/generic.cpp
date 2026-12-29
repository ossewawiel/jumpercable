// write the types of the parameters
#include <jumper/decorators.hpp>
using namespace std::chrono_literals;
extern jumper::Database& db;
extern jumper::RetryPolicy const policy;
auto place = jumper::retry(policy, [](auto n) { return n; });
