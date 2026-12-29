// expect: jumper: a date without a time is no field in 0.1
#include <jumper/base/base.hpp>

#include <chrono>
#include <optional>

struct Visit {
    long long id = 0;
    std::optional<std::chrono::sys_days> day;
};
constexpr auto describe(jumper::type<Visit>) {
    return jumper::fields(jumper::field<&Visit::id>(), jumper::field<&Visit::day>()); // wrong
}
