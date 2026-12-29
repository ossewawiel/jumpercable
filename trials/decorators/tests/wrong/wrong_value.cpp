// does not return the type of value
#include <jumper/decorators.hpp>
using namespace std::chrono_literals;
extern jumper::Database& db;
extern jumper::RetryPolicy const policy;
extern jumper::Cache<int, std::string> names;
auto place = jumper::cached(names, [](int n) { return n; });
