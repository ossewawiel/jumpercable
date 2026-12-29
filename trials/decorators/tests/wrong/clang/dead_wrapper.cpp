// address of stack memory associated with local variable 'place'
#include <jumper/decorators.hpp>
extern jumper::RetryPolicy const policy;
jumper::Task<int> load(int n);
JUMPER_CORO_WRAPPER jumper::Task<int> dead_wrapper() {
    auto const place = jumper::retry(policy, &load);
    return place(7);
}
