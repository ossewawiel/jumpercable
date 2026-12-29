// a retry inside a transaction repeats work
#include <jumper/decorators.hpp>
using namespace std::chrono_literals;
extern jumper::Database& db;
extern jumper::RetryPolicy const policy;
int insert(int, jumper::Transaction* tx);
auto place = jumper::retry(policy, &insert);
