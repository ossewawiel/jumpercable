// expect: jumper: omit_empty leaves an empty text or list out, and not_empty or not_blank refuses it
#include <jumper/base/base.hpp>

#include <string>

struct Fruit {
    std::string name;
};
constexpr auto describe(jumper::type<Fruit>) {
    return jumper::fields(jumper::field<&Fruit::name>(jumper::omit_empty, jumper::not_empty)); // wrong
}
