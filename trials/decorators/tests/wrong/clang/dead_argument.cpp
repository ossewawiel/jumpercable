// returning reference to local temporary|returning address of local temporary
#include <jumper/decorators.hpp>
extern jumper::RetryPolicy const policy;
jumper::Task<int> size(std::string const& text);
JUMPER_CORO_WRAPPER jumper::Task<int> dead_argument() { return jumper::retry(policy, &size)(std::string("gone")); }
