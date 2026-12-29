// or a pointer to a member has no single signature
#include <jumper/decorators.hpp>
extern jumper::RetryPolicy const policy;
struct Orders { int place(int n) const; };
auto place = jumper::retry(policy, &Orders::place);
