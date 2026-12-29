// expect: jumper: this type has no field list
#include <jumper/config/config.hpp>

struct Address {
    int number = 0;
};
struct Customer {
    Address home;
};
constexpr auto describe(jumper::type<Customer>) { return jumper::fields(jumper::field<&Customer::home>()); }

Customer read(const jumper::Config& config) {
    return config.bind<Customer>("customer"); // wrong
}
