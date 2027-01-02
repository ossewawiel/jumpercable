// expect: jumper: omit_empty is for a field that can be empty
#include <jumper/base/base.hpp>

#include <string>

struct Price {
    std::string store;
    long long cents = 0;
};
constexpr auto describe(jumper::type<Price>) {
    return jumper::fields(jumper::field<&Price::store>(), jumper::field<&Price::cents>(jumper::omit_empty)); // wrong
}
