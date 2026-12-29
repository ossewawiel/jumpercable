// the function inside a transaction takes jumper::Transaction& as its first parameter
#include <jumper/decorators.hpp>
using namespace std::chrono_literals;
extern jumper::Database& db;
extern jumper::RetryPolicy const policy;
auto place = jumper::transaction(db, [](int n) { return n; });
