// a retry cannot take part in a transaction
#include <jumper/decorators.hpp>
using namespace std::chrono_literals;
extern jumper::Database& db;
extern jumper::RetryPolicy const policy;
auto const stock = jumper::retry(policy, jumper::transaction(db, [](jumper::Transaction& tx, int) { tx.run("insert"); }));
auto place = jumper::transaction(db, [](jumper::Transaction& tx, int n) { stock(tx, n); });
