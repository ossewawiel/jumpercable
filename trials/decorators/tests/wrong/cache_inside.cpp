// a cache inside a transaction keeps a value
#include <jumper/decorators.hpp>
using namespace std::chrono_literals;
extern jumper::Database& db;
extern jumper::RetryPolicy const policy;
extern jumper::Cache<int, int> prices;
auto place = jumper::transaction(db, jumper::cached(prices, [](int n) { return n; }, [](jumper::Transaction& tx, int n) { tx.run("select"); return n; }));
