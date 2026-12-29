// the key must have exactly the key type
#include <jumper/decorators.hpp>
using namespace std::chrono_literals;
extern jumper::Database& db;
extern jumper::RetryPolicy const policy;
extern jumper::Cache<int, int> prices;
auto place = jumper::cached(prices, [](int n, int m) { return n + m; });
