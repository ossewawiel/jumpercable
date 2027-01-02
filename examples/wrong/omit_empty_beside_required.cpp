// expect: jumper: a field is required or omit_empty, and never both
#include <jumper/base/base.hpp>

#include <string>

struct Fruit {
    std::string name;
};
constexpr auto describe(jumper::type<Fruit>) {
    return jumper::fields(jumper::field<&Fruit::name>(jumper::required, jumper::omit_empty)); // wrong
}
