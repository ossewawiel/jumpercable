// requires_new never takes part in a transaction
#include <jumper/decorators.hpp>
using namespace std::chrono_literals;
extern jumper::Database& db;
extern jumper::RetryPolicy const policy;
auto const audit = jumper::requires_new(db, [](jumper::Transaction& tx) { tx.run("audit"); });
auto place = jumper::transaction(db, [](jumper::Transaction& tx) { audit(tx); });
