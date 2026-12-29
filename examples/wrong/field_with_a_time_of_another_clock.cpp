// expect: jumper: this time is no moment that a field can hold
#include <jumper/base/base.hpp>

#include <chrono>

struct Job {
    long long id = 0;
    std::chrono::steady_clock::time_point started_at;
};
constexpr auto describe(jumper::type<Job>) {
    return jumper::fields(jumper::field<&Job::id>(), jumper::field<&Job::started_at>()); // wrong
}
