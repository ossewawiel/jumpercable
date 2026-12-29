// a retry inside a transaction repeats work
#include <jumper/decorators.hpp>
using namespace std::chrono_literals;
extern jumper::Database& db;
extern jumper::RetryPolicy const policy;
extern jumper::Cache<int, int> prices;
auto place = jumper::transaction(db, jumper::cached(prices, jumper::retry(policy, [](int n) { return n; })));
