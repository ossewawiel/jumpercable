// a retry inside a transaction repeats work
#include <jumper/decorators.hpp>
using namespace std::chrono_literals;
extern jumper::Database& db;
extern jumper::RetryPolicy const policy;
auto place = jumper::transaction(db, jumper::retry(policy, [](jumper::Transaction& tx, int) { tx.run("insert"); }));
