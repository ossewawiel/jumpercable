// expect: jumper: a date without a time is no field in 0.1
#include <jumper/base/base.hpp>

#include <chrono>
#include <string>

struct Pet {
    std::string name;
    std::chrono::year_month_day birth_date;
};
constexpr auto describe(jumper::type<Pet>) {
    return jumper::fields(jumper::field<&Pet::name>(), jumper::field<&Pet::birth_date>()); // wrong
}
